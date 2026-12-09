/*
 * alsa-rme-adi2-volume-control - Service exposing ALSA mute/volume controls on an RME ADI-2 device via MIDI
 *   Copyright (C) 2026  Alberto Pettarin
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <alsa/asoundlib.h>                 /* for snd_rawmidi* */
#include <errno.h>                          /* for EAGAIN, EINTR, ENODEV */
#include <poll.h>                           /* for struct pollfd */
#include <string.h>                         /* for memset() */
#include <time.h>                           /* for clock_gettime() */

#include "device-state.h"                   /* device state reader */
#include "error-helpers.h"                  /* error codes */
#include "log-helpers.h"                    /* log helpers */
#include "midi-helpers.h"                   /* MIDI helpers */
#include "rme-adi2.h"                       /* RME ADI-2 specific constants */
#include "signal-helpers.h"                 /* termination signals and event wait */
#include "type-helpers.h"                   /* boolean values */


/* *************************************************************************
 * Static functions
 * ************************************************************************* */

/* Return the current value of the monotonic clock, in milliseconds. */
static long long get_monotonic_time_ms(void) {
    struct timespec stNow;
    clock_gettime(CLOCK_MONOTONIC, &stNow);
    return ((long long)stNow.tv_sec * 1000LL) + (stNow.tv_nsec / 1000000L);
}

/* Parse the complete MIDI SysEx message held by the reader,
 * storing the volume and the mute state of the outputs that it carries.
 *
 * Only the messages carrying parameters, sent by the device
 * with the ID of the reader, are considered; any other message
 * (e.g., the status message sent every second) is ignored.
 *
 * NOTE: this function and parse_device_midi_byte() only touch
 *       the reader: they use neither the MIDI device nor the ALSA card. */
static void parse_device_sysex_message(DeviceStateReader *pReader) {
    /* Example: parameters sent by RME ADI 2/4 PRO SE (excerpt)

       F0 00 20 0D 73 01 ... 1B 1B 73 1B 20 00 1B 40 00 1B 60 00 ... F7
       -- -------- -- --     -------- -------- -------- --------     --
       ^  ^        ^  ^      ^        ^        ^        ^            ^
       |  |        |  |      |        |        |        |            |
       |  |        |  |      |        |        |        |            +- SysEx end (0xF7)
       |  |        |  |      |        |        |        +- line 1/2 (0x1B), mute (0x60), off (0x00)
       |  |        |  |      |        |        +- line 1/2 (0x1B), balance (0x40): ignored
       |  |        |  |      |        +- line 1/2 (0x1B), lock volume (0x20): ignored
       |  |        |  |      +- line 1/2 (0x1B), volume (0x00), -52.5 dB
       |  |        |  +- parameters (0x01)
       |  |        +- ADI 2/4 PRO SE (0x73)
       |  +- RME ID (0x00 0x20 0x0D)
       +- SysEx start (0xF0)

    */
    const unsigned char *pchMessage = pReader->pchMessage;
    size_t cbBody = 0;
    DeviceOutputState *pDeviceOutputState = NULL;
    unsigned char chHigh = 0;
    unsigned char chLow = 0;
    int iValue = 0;

    if (
        (pReader->cbMessage < (RME_SYSEX_HEADER_LENGTH + 1)) ||
        (pchMessage[1] != RME_SYSEX_MANUFACTURER_ID_0) ||
        (pchMessage[2] != RME_SYSEX_MANUFACTURER_ID_1) ||
        (pchMessage[3] != RME_SYSEX_MANUFACTURER_ID_2) ||
        (pchMessage[4] != pReader->chRMEDeviceID) ||
        (pchMessage[5] != RME_SYSEX_COMMAND_PARAMETERS)
    ) {
        /* not a parameters message from our device: ignore it */
        return;
    }

    /* The body, between the header and the SysEx end byte,
     * must be made of whole containers */
    cbBody = pReader->cbMessage - RME_SYSEX_HEADER_LENGTH - 1;
    if ((cbBody % RME_PARAM_CONTAINER_LENGTH) != 0) {
        /* malformed message: ignore it */
        return;
    }

    /* NOTE: the containers must be walked from the start of the body,
     *       without searching for the bytes of the outputs,
     *       which can also occur as value bytes of other parameters. */
    for (
        size_t i = RME_SYSEX_HEADER_LENGTH;
        i < (RME_SYSEX_HEADER_LENGTH + cbBody);
        i += RME_PARAM_CONTAINER_LENGTH
    ) {
        pDeviceOutputState = get_device_output_state(pReader, pchMessage[i]);
        if (pDeviceOutputState == NULL) {
            /* not a parameter of one of the outputs: skip it */
            continue;
        }
        chHigh = pchMessage[i + 1];
        chLow = pchMessage[i + 2];

        if ((chHigh & RME_PARAM_INDEX_MASK) == RME_PARAM_VOLUME) {
            pDeviceOutputState->dVolumeDB = convert_sysex_bytes_to_db(chHigh, chLow);
            pDeviceOutputState->bVolumeKnown = BOOL_TRUE;
            pDeviceOutputState->bVolumeChanged = BOOL_TRUE;
            log_verbose(
                "READ MIDI SysEx: %02X %02X %02X (volume: %.1f dB, output: %s)",
                pchMessage[i],
                chHigh,
                chLow,
                pDeviceOutputState->dVolumeDB,
                get_output_name(pDeviceOutputState->chRMEOutput)
            );
        } else if ((chHigh & RME_PARAM_INDEX_MASK) == RME_PARAM_MUTE) {
            iValue = (
                ((chHigh & RME_PARAM_VALUE_HIGH_MASK) << 7) |
                (chLow & RME_PARAM_VALUE_LOW_MASK)
            );
            if ((iValue != RME_VALUE_MUTE_OFF) && (iValue != RME_VALUE_MUTE_ON)) {
                /* neither off nor on: skip it */
                continue;
            }
            /* the switch is enabled when the mute is off */
            pDeviceOutputState->bSwitch = (
                (iValue == RME_VALUE_MUTE_OFF) ? BOOL_TRUE : BOOL_FALSE
            );
            pDeviceOutputState->bSwitchKnown = BOOL_TRUE;
            pDeviceOutputState->bSwitchChanged = BOOL_TRUE;
            log_verbose(
                "READ MIDI SysEx: %02X %02X %02X (mute: %s, output: %s)",
                pchMessage[i],
                chHigh,
                chLow,
                (iValue == RME_VALUE_MUTE_ON) ? "on" : "off",
                get_output_name(pDeviceOutputState->chRMEOutput)
            );
        }
        /* any other parameter (lock volume, balance): skip it */
    }
}

/* Feed one byte read from the MIDI input to the reader,
 * which assembles the MIDI SysEx messages, possibly received
 * in several chunks, and parses each of them when it is complete. */
static void parse_device_midi_byte(
    DeviceStateReader *pReader,
    unsigned char chByte
) {
    if (chByte >= RME_SYSEX_REALTIME_MIN) {
        /* MIDI real-time byte, which can occur anywhere,
         * even inside a SysEx message: skip it */
        return;
    }

    if (chByte == RME_SYSEX_START) {
        /* start a new message, dropping any incomplete one */
        pReader->pchMessage[0] = chByte;
        pReader->cbMessage = 1;
        pReader->bInMessage = BOOL_TRUE;
        return;
    }

    if (BOOL_IS_FALSE(pReader->bInMessage)) {
        /* not inside a SysEx message: skip the byte */
        return;
    }

    if (chByte == RME_SYSEX_END) {
        /* the message is complete: parse it */
        pReader->pchMessage[pReader->cbMessage] = chByte;
        pReader->cbMessage += 1;
        parse_device_sysex_message(pReader);
        pReader->cbMessage = 0;
        pReader->bInMessage = BOOL_FALSE;
        return;
    }

    if (
        /* any other status byte ends the message without completing it */
        (chByte & RME_SYSEX_STATUS_BIT) ||
        /* the message is too long: no room left for the SysEx end byte */
        (pReader->cbMessage >= (SYSEX_MESSAGE_MAX_LENGTH - 1))
    ) {
        /* drop the message */
        pReader->cbMessage = 0;
        pReader->bInMessage = BOOL_FALSE;
        return;
    }

    pReader->pchMessage[pReader->cbMessage] = chByte;
    pReader->cbMessage += 1;
}

/* Read all the bytes available on the MIDI input, without waiting.
 *
 * If bParse is true, the bytes are fed to the parser of the reader;
 * otherwise, they are dropped.
 * If pcbRead is not NULL, the number of bytes read is stored in it.
 * bAtStartup tells whether the function is called at startup (true)
 * or from the monitor loop (false).
 *
 * Return ERR_OK if no error occurred,
 * ERR_ERROR_MIDI_DEVICE_DISCONNECTED_AT_STARTUP or
 * ERR_ERROR_MIDI_DEVICE_DISCONNECTED_IN_MONITOR_LOOP (depending on
 * bAtStartup) if the MIDI device is no longer available,
 * or a generic error otherwise. */
static int read_device_midi_bytes(
    DeviceStateReader *pReader,
    int bParse,
    size_t *pcbRead,
    int bAtStartup
) {
    unsigned char pchBuffer[MIDI_READ_BUFFER_LENGTH];
    ssize_t cbRead = 0;
    size_t cbTotal = 0;
    int iRet = ERR_OK;

    for (;;) {
        cbRead = snd_rawmidi_read(pReader->midi, pchBuffer, sizeof(pchBuffer));
        if ((cbRead == 0) || (cbRead == -EAGAIN) || (cbRead == -EINTR)) {
            /* no more bytes available, or interrupted by a signal */
            break;
        }
        if (cbRead == -ENODEV) {
            /* same as the POLLERR | POLLHUP | POLLNVAL case
             * of the MIDI input in the monitor loop */
            if (BOOL_IS_TRUE(bAtStartup)) {
                log_error("The MIDI device was disconnected at startup (MIDI read: ENODEV)");
                iRet = ERR_ERROR_MIDI_DEVICE_DISCONNECTED_AT_STARTUP;
            } else {
                log_error("The MIDI device was disconnected in the monitor loop (MIDI read: ENODEV)");
                iRet = ERR_ERROR_MIDI_DEVICE_DISCONNECTED_IN_MONITOR_LOOP;
            }
            break;
        }
        if (ERR_ALSA_CODE_IS_ERROR(cbRead)) {
            log_error("READ MIDI SysEx failed: %s", snd_strerror(cbRead));
            iRet = ERR_ERROR_GENERIC;
            break;
        }
        cbTotal += (size_t)cbRead;
        if (BOOL_IS_TRUE(bParse)) {
            for (ssize_t i = 0; i < cbRead; i++) {
                parse_device_midi_byte(pReader, pchBuffer[i]);
            }
        }
    }

    if (pcbRead != NULL) {
        *pcbRead = cbTotal;
    }
    return iRet;
}

/* Wait until the device has sent something on the MIDI input,
 * a termination signal arrives, or iTimeoutMs milliseconds have passed.
 *
 * Return ERR_OK in all these cases: the caller must test
 * is_service_running() first, and then read the MIDI input.
 * NOTE: this function is only called at startup: the monitor loop
 *       waits for the MIDI input and for the ALSA card at the same time.
 *
 * Return ERR_ERROR_MIDI_DEVICE_DISCONNECTED_AT_STARTUP if the MIDI device
 * is no longer available, ERR_ERROR_MIDI_EVENT_POLL if the events
 * of the MIDI input cannot be obtained, or ERR_ERROR_EVENT_WAIT
 * if the wait failed. */
static int wait_for_device_messages(
    DeviceStateReader *pReader,
    int iTimeoutMs
) {
    int iPollDescriptorsCount = 0;
    int iPollDescriptorsReadCount = 0;
    int iRet = ERR_OK;
    unsigned short usRevents = 0;

    iPollDescriptorsCount = snd_rawmidi_poll_descriptors_count(pReader->midi);
    if (iPollDescriptorsCount < 1) {
        log_error(
            "Invalid MIDI poll descriptor count: %d",
            iPollDescriptorsCount
        );
        return ERR_ERROR_GENERIC;
    }
    struct pollfd pPollDescriptors[iPollDescriptorsCount];
    memset(pPollDescriptors, 0, sizeof(pPollDescriptors));
    iPollDescriptorsReadCount = snd_rawmidi_poll_descriptors(
        pReader->midi,
        pPollDescriptors,
        (unsigned int)iPollDescriptorsCount
    );
    if (iPollDescriptorsReadCount != iPollDescriptorsCount) {
        log_error(
            "Not all MIDI poll descriptors were read. Expected '%d' but got '%d'.",
            iPollDescriptorsCount,
            iPollDescriptorsReadCount
        );
        return ERR_ERROR_GENERIC;
    }

    iRet = wait_for_events(
        pPollDescriptors,
        (nfds_t)iPollDescriptorsCount,
        iTimeoutMs
    );
    if (ERR_CODE_IS_ERROR(iRet)) {
        return iRet;
    }

    iRet = snd_rawmidi_poll_descriptors_revents(
        pReader->midi,
        pPollDescriptors,
        (unsigned int)iPollDescriptorsCount,
        &usRevents
    );
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        /* usRevents was not set: error out */
        log_error("Cannot get the MIDI poll events: %s", snd_strerror(iRet));
        return ERR_ERROR_MIDI_EVENT_POLL;
    }
    if (usRevents & (POLLERR | POLLHUP | POLLNVAL)) {
        log_error(
            "The MIDI device was disconnected at startup (MIDI poll events: 0x%04X)",
            usRevents
        );
        return ERR_ERROR_MIDI_DEVICE_DISCONNECTED_AT_STARTUP;
    }
    return ERR_OK;
}


/* *************************************************************************
 * Non-static functions
 * ************************************************************************* */

void close_device_state_reader(DeviceStateReader *pReader) {
    if (pReader->midi == NULL) {
        return;
    }
    snd_rawmidi_close(pReader->midi);
    pReader->midi = NULL;
    log_verbose("Closed raw MIDI input object");
}

int discard_stale_device_messages(DeviceStateReader *pReader) {
    long long llDeadline = 0;
    size_t cbRead = 0;
    size_t cbDiscarded = 0;
    int bWaited = BOOL_FALSE;
    int iRet = ERR_OK;

    llDeadline = get_monotonic_time_ms() + DISCARD_STALE_INPUT_TIMEOUT_MS;
    for (;;) {
        /* NOTE: the kernel starts capturing the MIDI input
         *       at the first read, not when it is opened. */
        iRet = read_device_midi_bytes(pReader, BOOL_FALSE, &cbRead, BOOL_TRUE);
        if (ERR_CODE_IS_ERROR(iRet)) {
            return iRet;
        }
        cbDiscarded += cbRead;
        if (
            /* nothing arrived during the last wait: the input is silent */
            (BOOL_IS_TRUE(bWaited) && (cbRead == 0)) ||
            (get_monotonic_time_ms() >= llDeadline)
        ) {
            break;
        }

        iRet = wait_for_device_messages(pReader, DISCARD_STALE_INPUT_QUIET_MS);
        if (ERR_CODE_IS_ERROR(iRet)) {
            return iRet;
        }
        if (BOOL_IS_FALSE(is_service_running())) {
            break;
        }
        bWaited = BOOL_TRUE;
    }

    if (cbDiscarded > 0) {
        log_verbose(
            "Discarded %zu byte(s) queued by the device on the MIDI input",
            cbDiscarded
        );
    }
    return ERR_OK;
}

DeviceOutputState *get_device_output_state(
    DeviceStateReader *pReader,
    unsigned char chRMEOutput
) {
    if (chRMEOutput == pReader->stLine12.chRMEOutput) {
        return &(pReader->stLine12);
    }
    if (chRMEOutput == pReader->stPhones34.chRMEOutput) {
        return &(pReader->stPhones34);
    }
    return NULL;
}

int get_initial_state_from_device(
    snd_rawmidi_t *midi,
    DeviceStateReader *pReader,
    const unsigned char *pchRMEOutputs,
    size_t cRMEOutputs
) {
    const DeviceOutputState *pDeviceOutputState = NULL;
    long long llNow = 0;
    long long llDeadline = 0;
    int bComplete = BOOL_FALSE;
    int iRet = ERR_OK;

    log_info("Reading the initial state from the device");

    iRet = send_request_all_settings(midi, pReader->chRMEDeviceID);
    if (ERR_CODE_IS_ERROR(iRet)) {
        /* the device cannot answer: do not wait for it */
        return ERR_OK;
    }

    llDeadline = get_monotonic_time_ms() + GET_INITIAL_STATE_TIMEOUT_MS;
    for (;;) {
        /* Check if everything needed has been reported */
        bComplete = BOOL_TRUE;
        for (size_t i = 0; i < cRMEOutputs; i++) {
            pDeviceOutputState = get_device_output_state(
                pReader,
                pchRMEOutputs[i]
            );
            if (
                (pDeviceOutputState == NULL) ||
                BOOL_IS_FALSE(pDeviceOutputState->bVolumeKnown) ||
                BOOL_IS_FALSE(pDeviceOutputState->bSwitchKnown)
            ) {
                bComplete = BOOL_FALSE;
                break;
            }
        }
        if (BOOL_IS_TRUE(bComplete)) {
            break;
        }

        llNow = get_monotonic_time_ms();
        if (llNow >= llDeadline) {
            log_info(
                "The device did not report its whole state within %d ms",
                GET_INITIAL_STATE_TIMEOUT_MS
            );
            break;
        }

        iRet = wait_for_device_messages(pReader, (int)(llDeadline - llNow));
        if (ERR_CODE_IS_ERROR(iRet)) {
            return iRet;
        }
        if (BOOL_IS_FALSE(is_service_running())) {
            return ERR_OK;
        }
        iRet = read_device_state(pReader, BOOL_TRUE);
        if (ERR_CODE_IS_ERROR(iRet)) {
            return iRet;
        }
    }

    /* What was reported is the initial state, not a change to be synced */
    pReader->stLine12.bVolumeChanged = BOOL_FALSE;
    pReader->stLine12.bSwitchChanged = BOOL_FALSE;
    pReader->stPhones34.bVolumeChanged = BOOL_FALSE;
    pReader->stPhones34.bSwitchChanged = BOOL_FALSE;

    return ERR_OK;
}

void init_device_state_reader(
    DeviceStateReader *pReader,
    unsigned char chRMEDeviceID
) {
    memset(pReader, 0, sizeof(*pReader));
    pReader->chRMEDeviceID = chRMEDeviceID;
    pReader->stLine12.chRMEOutput = RME_PARAM_LINE;
    pReader->stPhones34.chRMEOutput = RME_PARAM_PHONES;
}

int open_device_state_reader(
    DeviceStateReader *pReader,
    const char *szMIDIDevice
) {
    int iRet = ERR_OK;

    /* NOTE: the MIDI input can be opened by one process at a time.
     *       With the flag SND_RAWMIDI_NONBLOCK the open fails at once
     *       (-EBUSY) if the MIDI input is in use, instead of sleeping
     *       until it is free, and the reads never wait for data. */
    iRet = snd_rawmidi_open(
        &(pReader->midi),
        NULL,
        szMIDIDevice,
        SND_RAWMIDI_NONBLOCK
    );
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_error(
            "Cannot open MIDI device '%s' for reading: %s",
            szMIDIDevice,
            snd_strerror(iRet)
        );
        pReader->midi = NULL;
        return ERR_ERROR_GENERIC;
    }
    log_verbose("Opened MIDI device '%s' for reading", szMIDIDevice);
    return ERR_OK;
}

int read_device_state(DeviceStateReader *pReader, int bAtStartup) {
    return read_device_midi_bytes(pReader, BOOL_TRUE, NULL, bAtStartup);
}
