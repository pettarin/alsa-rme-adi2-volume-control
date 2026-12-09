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

#include <alsa/asoundlib.h>                 /* for snd_ctl*, snd_rawmidi* */
#include <errno.h>                          /* for EAGAIN, EINTR, ENODEV */
#include <poll.h>                           /* for struct pollfd, POLL* */
#include <string.h>                         /* for memset() */

#include "alsa-helpers.h"                   /* ALSA card and control element helpers */
#include "constants.h"                      /* shared constants */
#include "device-state.h"                   /* device state reader */
#include "error-helpers.h"                  /* error codes */
#include "log-helpers.h"                    /* log helpers */
#include "monitor-loop.h"                   /* monitor loop */
#include "output-control.h"                 /* output controls */
#include "signal-helpers.h"                 /* termination signals and event wait */
#include "type-helpers.h"                   /* boolean values */


/* *************************************************************************
 * Static functions
 * ************************************************************************* */

/* Read the messages sent by the device, and reflect the volume
 * and mute state that they carry in the output controls.
 *
 * Return ERR_OK if the messages were processed,
 * or an error otherwise. */
static int process_device_messages(
    snd_ctl_t *ctl,
    snd_rawmidi_t *midi,
    DeviceStateReader *pReader,
    OutputControl *pOutputControls[],
    size_t cOutputControls
) {
    int iRet = ERR_OK;

    iRet = read_device_state(pReader, BOOL_FALSE);
    if (ERR_CODE_IS_ERROR(iRet)) {
        return iRet;
    }

    for (size_t i = 0; i < cOutputControls; i++) {
        if (BOOL_IS_FALSE(pOutputControls[i]->bInitialized)) {
            continue;
        }
        sync_output_control_from_device(
            ctl,
            midi,
            pOutputControls[i],
            get_device_output_state(pReader, pOutputControls[i]->chRMEOutput)
        );
    }

    return ERR_OK;
}

/* Validate the value of a switch UDCE,
 * returning true if OK, and false otherwise */
static int validate_switch_value(int bSwitch) {
    /* Check explicitly != BOOL_TRUE, BOOL_FALSE instead of using
     * BOOL_IS_* macros, to ensure only the canonical values are read */
    if ((bSwitch != BOOL_TRUE) && (bSwitch != BOOL_FALSE)) {
        log_verbose(
            "Invalid value '%d' for the switch, ignoring it",
            bSwitch
        );
        return BOOL_FALSE;
    }
    return BOOL_TRUE;
}

/* Validate the value of a volume UDCE,
 * returning true if OK, and false otherwise */
static int validate_volume_value(int iVolume) {
    /* NOTE: for unknown reasons, sometimes the first time
     *       the volume value is read, it returns an invalid value */
    if ((iVolume < VOL_MIN) || (iVolume > VOL_MAX)) {
        log_verbose(
            "Invalid value '%d' for the volume, ignoring it",
            iVolume
        );
        return BOOL_FALSE;
    }
    return BOOL_TRUE;
}

/* Process one event read from the ALSA card:
 * if it is a change of value of one of the control elements
 * of the output controls, apply the new state to the MIDI device.
 *
 * Return ERR_OK if the event was processed or ignored,
 * or an error otherwise. */
static int process_control_event(
    snd_ctl_t *ctl,
    snd_rawmidi_t *midi,
    snd_ctl_event_t *event,
    OutputControl *pOutputControls[],
    size_t cOutputControls
) {
    int iRet = ERR_OK;
    int iVolumeNewValue = 0;
    int bSwitchNewValue = 0;
    unsigned int uEventMask = 0;
    OutputControl *pEventFrom = NULL;

    /* Check if the event is from a control element */
    if (snd_ctl_event_get_type(event) != SND_CTL_EVENT_ELEM) {
        return ERR_OK;
    }

    /* Check if the event belongs to one of the output controls */
    for (size_t i = 0; i < cOutputControls; i++) {
        if (BOOL_IS_TRUE(
            is_event_from_output_control(event, pOutputControls[i])
        )) {
            pEventFrom = pOutputControls[i];
            break;
        }
    }
    if (pEventFrom == NULL) {
        return ERR_OK;
    }

    /* Check the nature of the event.
     *
     * NOTE: SND_CTL_EVENT_MASK_REMOVE is all bits set, so it must be
     *       compared for equality, before testing individual bits. */
    uEventMask = snd_ctl_event_elem_get_mask(event);
    if (uEventMask == SND_CTL_EVENT_MASK_REMOVE) {
        /* One of the control elements was removed,
         * for instance by another instance or by --uninstall:
         * error out so that the service terminates
         * the current execution. */
        log_error(
            "The control element '%s' was removed",
            snd_ctl_event_elem_get_name(event)
        );
        return ERR_ERROR_CONTROL_REMOVED;
    }
    if (!(uEventMask & SND_CTL_EVENT_MASK_VALUE)) {
        /* not a value change (e.g., info or TLV change): skip it */
        log_verbose(
            "Ignoring event with mask '0x%X' on control element '%s'",
            uEventMask,
            snd_ctl_event_elem_get_name(event)
        );
        return ERR_OK;
    }

    /* Read the new values for volume and switch */
    iRet = read_alsa_udce_integer_value(
        ctl,
        pEventFrom->pVolumeID,
        &iVolumeNewValue
    );
    if (ERR_CODE_IS_ERROR(iRet)) {
        log_error("Unable to read the value of the volume");
        return iRet;
    }
    iRet = read_alsa_udce_boolean_value(
        ctl,
        pEventFrom->pSwitchID,
        &bSwitchNewValue
    );
    if (ERR_CODE_IS_ERROR(iRet)) {
        log_error("Unable to read the value of the mute switch");
        return iRet;
    }

    /* Validate the new values and apply them */
    if (BOOL_IS_TRUE(validate_volume_value(iVolumeNewValue))) {
        pEventFrom->iVolume = iVolumeNewValue;
    }
    if (BOOL_IS_TRUE(validate_switch_value(bSwitchNewValue))) {
        pEventFrom->bSwitch = bSwitchNewValue;
    }
    if (BOOL_IS_TRUE(control_has_new_state(pEventFrom))) {
        apply_state(midi, pEventFrom);
        save_volume_switch_values(pEventFrom);
    }

    return ERR_OK;
}

/* Read and process all the pending events of the ALSA card.
 *
 * Return ERR_OK if all the pending events were processed,
 * or an error otherwise. */
static int process_control_events(
    snd_ctl_t *ctl,
    snd_rawmidi_t *midi,
    OutputControl *pOutputControls[],
    size_t cOutputControls
) {
    int iRet = ERR_OK;
    snd_ctl_event_t *event = NULL;

    /* Allocate stack memory for the event */
    snd_ctl_event_alloca(&event);

    while (BOOL_IS_TRUE(is_service_running())) {
        iRet = snd_ctl_read(ctl, event);
        if ((iRet == 0) || (iRet == -EAGAIN) || (iRet == -EINTR)) {
            /* no more pending events, or interrupted by a signal */
            break;
        }
        if (iRet == -ENODEV) {
            /* same as the POLLERR | POLLHUP | POLLNVAL case
             * in the monitor loop */
            log_error(
                "The ALSA card was disconnected in the monitor loop "
                "(control read: ENODEV)"
            );
            return ERR_ERROR_CARD_DISCONNECTED_IN_MONITOR_LOOP;
        }
        if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
            log_error("Cannot read control event: %s", snd_strerror(iRet));
            return ERR_ERROR_GENERIC;
        }

        iRet = process_control_event(
            ctl,
            midi,
            event,
            pOutputControls,
            cOutputControls
        );
        if (ERR_CODE_IS_ERROR(iRet)) {
            return iRet;
        }
    }

    return ERR_OK;
}


/* *************************************************************************
 * Non-static functions
 * ************************************************************************* */

int monitor_loop(
    snd_ctl_t *ctl,
    snd_rawmidi_t *midi,
    DeviceStateReader *pReader,
    OutputControl *pOutputControls[],
    size_t cOutputControls,
    int bIgnoreCardErrors,
    int bIgnoreMIDIErrors
) {
    int iPollDescriptorsCount = 0;
    int iPollDescriptorsReadCount = 0;
    int iReaderPollDescriptorsCount = 0;
    int iRet = ERR_OK;
    int iCardError = ERR_OK;
    int iMIDIError = ERR_OK;
    unsigned short usRevents = 0;
    unsigned short usReaderRevents = 0;

    /* Read events in non-blocking mode, so that wait_for_events()
     * is the only place where the monitor loop waits */
    iRet = snd_ctl_nonblock(ctl, 1);
    if (iRet == -ENODEV) {
        /* the monitor loop has not started yet */
        log_error(
            "The ALSA card was disconnected at startup "
            "(control non-blocking mode: ENODEV)"
        );
        return ERR_ERROR_CARD_DISCONNECTED_AT_STARTUP;
    }
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_error("Cannot set non-blocking mode: %s", snd_strerror(iRet));
        return ERR_ERROR_GENERIC;
    }

    /* Subscribe to control events */
    iRet = snd_ctl_subscribe_events(ctl, 1);
    if (iRet == -ENODEV) {
        /* the monitor loop has not started yet */
        log_error(
            "The ALSA card was disconnected at startup "
            "(control subscribe: ENODEV)"
        );
        return ERR_ERROR_CARD_DISCONNECTED_AT_STARTUP;
    }
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_error("Cannot subscribe to events: %s", snd_strerror(iRet));
        return ERR_ERROR_GENERIC;
    }

    /* Get poll descriptors: those of the ALSA card, followed by
     * those of the MIDI input, if the device must be monitored */
    iPollDescriptorsCount = snd_ctl_poll_descriptors_count(ctl);
    if (iPollDescriptorsCount < 1) {
        log_error("Invalid poll descriptor count: %d", iPollDescriptorsCount);
        return ERR_ERROR_GENERIC;
    }
    if (pReader != NULL) {
        iReaderPollDescriptorsCount = (
            snd_rawmidi_poll_descriptors_count(pReader->midi)
        );
        if (iReaderPollDescriptorsCount < 1) {
            log_error(
                "Invalid MIDI poll descriptor count: %d",
                iReaderPollDescriptorsCount
            );
            return ERR_ERROR_GENERIC;
        }
    }
    struct pollfd pPollDescriptors[
        iPollDescriptorsCount + iReaderPollDescriptorsCount
    ];
    memset(pPollDescriptors, 0, sizeof(pPollDescriptors));
    iPollDescriptorsReadCount = snd_ctl_poll_descriptors(
        ctl,
        pPollDescriptors,
        iPollDescriptorsCount
    );
    if (iPollDescriptorsReadCount != iPollDescriptorsCount) {
        log_error(
            "Not all poll descriptors were read. "
            "Expected '%d' but got '%d'.",
            iPollDescriptorsCount,
            iPollDescriptorsReadCount
        );
        return ERR_ERROR_GENERIC;
    }
    if (pReader != NULL) {
        iPollDescriptorsReadCount = snd_rawmidi_poll_descriptors(
            pReader->midi,
            pPollDescriptors + iPollDescriptorsCount,
            (unsigned int)iReaderPollDescriptorsCount
        );
        if (iPollDescriptorsReadCount != iReaderPollDescriptorsCount) {
            log_error(
                "Not all MIDI poll descriptors were read. "
                "Expected '%d' but got '%d'.",
                iReaderPollDescriptorsCount,
                iPollDescriptorsReadCount
            );
            return ERR_ERROR_GENERIC;
        }
    }

    /* Send initial state: what is not on the device yet */
    for (size_t i = 0; i < cOutputControls; i++) {
        apply_pending_state(midi, pOutputControls[i]);
    }
    for (size_t i = 0; i < cOutputControls; i++) {
        if (BOOL_IS_TRUE(pOutputControls[i]->bInitialized)) {
            log_info(
                "Monitoring ALSA user-defined control elements "
                "'%s' and '%s' for changes",
                pOutputControls[i]->szUDCEVolumeName,
                pOutputControls[i]->szUDCESwitchName
            );
        }
    }
    if (pReader != NULL) {
        log_info("Monitoring the device for mute and volume changes");
    }

    for (;;) {

        /* Wait for the next event, device message, or signal */
        iRet = wait_for_events(
            pPollDescriptors,
            (nfds_t)(iPollDescriptorsCount + iReaderPollDescriptorsCount),
            -1
        );
        if (ERR_CODE_IS_ERROR(iRet)) {
            return iRet;
        }
        if (BOOL_IS_FALSE(is_service_running())) {
            /* a termination signal arrived:
             * leave the monitor loop */
            break;
        }

        /* Check poll result */
        iCardError = ERR_OK;
        iMIDIError = ERR_OK;
        iRet = snd_ctl_poll_descriptors_revents(
            ctl,
            pPollDescriptors,
            iPollDescriptorsCount,
            &usRevents
        );
        if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
            /* usRevents was not set: error out */
            log_error(
                "Cannot get the poll events: %s",
                snd_strerror(iRet)
            );
            iCardError = ERR_ERROR_CARD_EVENT_POLL;
        } else if (usRevents & (POLLERR | POLLHUP | POLLNVAL)) {
            /* The ALSA card was disconnected and/or powered off:
             * error out so that the service terminates
             * the current execution.
             * If run by systemd, a new execution can be attempted,
             * in case the ALSA card returns available later. */
            log_error(
                "The ALSA card was disconnected in the monitor loop "
                "(control poll events: 0x%04X)",
                usRevents
            );
            iCardError = ERR_ERROR_CARD_DISCONNECTED_IN_MONITOR_LOOP;
        }
        if (ERR_CODE_IS_ERROR(iCardError)) {
            if (BOOL_IS_FALSE(bIgnoreCardErrors)) {
                return iCardError;
            }
            /* the error is ignored: do not read the events of the card */
            usRevents = 0;
        }

        /* Process the messages sent by the device, if it is monitored.
         *
         * NOTE: they are processed before the ALSA events, which read
         *       the current values of the control elements: if both
         *       sides changed, the value of the device is the one
         *       that both ends agree on. */
        if (pReader != NULL) {
            iRet = snd_rawmidi_poll_descriptors_revents(
                pReader->midi,
                pPollDescriptors + iPollDescriptorsCount,
                (unsigned int)iReaderPollDescriptorsCount,
                &usReaderRevents
            );
            if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
                /* usReaderRevents was not set: error out */
                log_error(
                    "Cannot get the MIDI poll events: %s",
                    snd_strerror(iRet)
                );
                iMIDIError = ERR_ERROR_MIDI_EVENT_POLL;
            } else if (usReaderRevents & (POLLERR | POLLHUP | POLLNVAL)) {
                /* same as above, but reported by the MIDI input */
                log_error(
                    "The MIDI device was disconnected in the monitor loop "
                    "(MIDI poll events: 0x%04X)",
                    usReaderRevents
                );
                iMIDIError = ERR_ERROR_MIDI_DEVICE_DISCONNECTED_IN_MONITOR_LOOP;
            } else if (usReaderRevents & POLLIN) {
                /* NOTE: the only errors returned are those
                 *       of reading the MIDI input. */
                iMIDIError = process_device_messages(
                    ctl,
                    midi,
                    pReader,
                    pOutputControls,
                    cOutputControls
                );
            }
            if (
                ERR_CODE_IS_ERROR(iMIDIError) &&
                BOOL_IS_FALSE(bIgnoreMIDIErrors)
            ) {
                return iMIDIError;
            }
        }

        /* POLLIN is set: there is at least one event to be read,
         * all the pending events are drained */
        if (usRevents & POLLIN) {
            iRet = process_control_events(
                ctl,
                midi,
                pOutputControls,
                cOutputControls
            );
            if (ERR_CODE_IS_ERROR(iRet)) {
                if (
                    /* the service cannot work without its control elements */
                    (iRet == ERR_ERROR_CONTROL_REMOVED) ||
                    BOOL_IS_FALSE(bIgnoreCardErrors)
                ) {
                    return iRet;
                }
                iCardError = iRet;
            }
        }

        /* An error was ignored: wait before trying again, since
         * an error that persists (e.g., the ALSA card is really gone)
         * makes wait_for_events() return at once, forever.
         *
         * NOTE: this wait ends early if a termination signal arrives. */
        if (ERR_CODE_IS_ERROR(iCardError) || ERR_CODE_IS_ERROR(iMIDIError)) {
            if (ERR_CODE_IS_ERROR(iCardError)) {
                log_error(
                    "Ignoring ALSA card error '%d' (--ignore-card-errors %d)",
                    iCardError,
                    BOOL_TRUE
                );
            }
            if (ERR_CODE_IS_ERROR(iMIDIError)) {
                log_error(
                    "Ignoring MIDI error '%d' (--ignore-midi-errors %d)",
                    iMIDIError,
                    BOOL_TRUE
                );
            }
            iRet = wait_for_events(NULL, 0, IGNORED_ERROR_RETRY_DELAY_MS);
            if (ERR_CODE_IS_ERROR(iRet)) {
                return iRet;
            }
        }

    } /* end of for (;;), left when is_service_running() is false */

    return ERR_OK;
}
