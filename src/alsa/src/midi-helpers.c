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

#include <stdio.h>                                          /* for fprintf(), snprintf(), stdout */
#include <stdlib.h>                                         /* for free() */
#include <string.h>                                         /* for strncmp() */
#include <math.h>                                           /* for lround() */
#include <alsa/asoundlib.h>                                 /* for snd* */

#include "rme-adi2.h"                                       /* RME ADI-2 specific constants */
#include "type-helpers.h"                                   /* boolean values */
#include "error-helpers.h"                                  /* error codes */
#include "alsa-rme-adi2-volume-control.h"                   /* service constants and macros */
#include "log-helpers.h"                                    /* log helpers */
#include "string-helpers.h"                                 /* string helpers */
#include "midi-helpers.h"                                   /* MIDI helpers */


/* *************************************************************************
 * MIDI helpers
 * ************************************************************************* */

/* Check if the given szMIDIDevice can be opened:
 * if so, return true; otherwise return false. */
static int is_valid_midi_device(const char *szMIDIDevice) {
    int iRet = ERR_OK;
    snd_rawmidi_t *midi = NULL;

    log_verbose("Check if MIDI device '%s' is valid", szMIDIDevice);
    /* NOTE: the flag SND_RAWMIDI_NONBLOCK prevents interfering
     *       with other processes that might be using the MIDI device
     *       being probed. */
    iRet = snd_rawmidi_open(NULL, &midi, szMIDIDevice, SND_RAWMIDI_NONBLOCK);
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_verbose("MIDI device '%s' is NOT valid", szMIDIDevice);
        return BOOL_FALSE;
    }

    snd_rawmidi_close(midi);
    log_verbose("MIDI device '%s' is valid", szMIDIDevice);
    return BOOL_TRUE;
}

/* Enumerate the MIDI output ports of the given iCardNumber X,
 * as reported by ALSA, in the form hw:X,device,subdevice.
 *
 * Return true if at least one MIDI output port is found, and false otherwise.
 *
 * If bFirstOnly is true, copy the first port found into szFoundMIDIDevice
 * (of size cbFoundMIDIDevice bytes) and return;
 * if false, print (MIDI Device, Card Name) for all the ports found;
 * szFoundMIDIDevice is not used and can be NULL. */
static int probe_midi_devices_for_card(
    int iCardNumber,
    const char *szCardName,
    int bFirstOnly,
    char *szFoundMIDIDevice,
    size_t cbFoundMIDIDevice
) {
    char szCardHw[CARD_HW_MAX_LENGTH];
    char szMIDIDevice[MIDI_DEVICE_MAX_LENGTH];
    snd_ctl_t *ctl = NULL;
    snd_rawmidi_info_t *info = NULL;
    int iDevice = -1;
    int bFound = BOOL_FALSE;

    snprintf(szCardHw, sizeof(szCardHw), "hw:%d", iCardNumber);
    if (ERR_ALSA_CODE_IS_ERROR(snd_ctl_open(&ctl, szCardHw, 0))) {
        log_verbose(
            "Cannot open ALSA card '%s' to enumerate its MIDI devices",
            szCardHw
        );
        return BOOL_FALSE;
    }

    snd_rawmidi_info_alloca(&info);
    while (
        (! ERR_ALSA_CODE_IS_ERROR(
            snd_ctl_rawmidi_next_device(ctl, &iDevice))
        ) &&
        (iDevice >= 0)
    ) {
        /* this program always writes to the MIDI device, and it reads
         * from it only if requested: look at output ports */
        snd_rawmidi_info_set_device(info, (unsigned int)iDevice);
        snd_rawmidi_info_set_subdevice(info, 0);
        snd_rawmidi_info_set_stream(info, SND_RAWMIDI_STREAM_OUTPUT);
        if (ERR_ALSA_CODE_IS_ERROR(snd_ctl_rawmidi_info(ctl, info))) {
            /* this device has no output ports */
            continue;
        }

        unsigned int cSubdevices = snd_rawmidi_info_get_subdevices_count(info);
        for (unsigned int j = 0; j < cSubdevices; j++) {
            snprintf(
                szMIDIDevice,
                sizeof(szMIDIDevice),
                "hw:%d,%d,%u",
                iCardNumber,
                iDevice,
                j
            );
            bFound = BOOL_TRUE;
            if (BOOL_IS_TRUE(bFirstOnly)) {
                safe_strncpy(szFoundMIDIDevice, szMIDIDevice, cbFoundMIDIDevice);
                goto cleanup;
            }
            fprintf(stdout, "%s\t%s\n", szMIDIDevice, szCardName);
        }
    }

cleanup:
    snd_ctl_close(ctl);
    return bFound;
}

/* Ensure that szMIDIDevice holds a valid MIDI device (e.g., "hw:0,0,0")
 * for the card with number iCardNumber.
 *
 * On input, szMIDIDevice is the MIDI device or MIDI_DEVICE_AUTODETECT:
 * in the latter case, it is replaced by the first MIDI device
 * of the card, if any. szMIDIDevice must be a buffer
 * of MIDI_DEVICE_MAX_LENGTH bytes.
 *
 * Return ERR_OK if a valid MIDI device is found, or an error otherwise. */
int ensure_midi_device(char *szMIDIDevice, int iCardNumber) {
    if (
        strncmp(
            szMIDIDevice,
            MIDI_DEVICE_AUTODETECT,
            MIDI_DEVICE_MAX_LENGTH
        ) != 0
    ) {
        log_verbose(
            "Check if MIDI device '%s' for card number '%d' is valid",
            szMIDIDevice,
            iCardNumber
        );

        if (BOOL_IS_TRUE(is_valid_midi_device(szMIDIDevice))) {
            return ERR_OK;
        }

        return ERR_ERROR_GENERIC;
    }

    log_verbose(
        "Autodetect MIDI device for card number '%d'",
        iCardNumber
    );
    if (BOOL_IS_TRUE(probe_midi_devices_for_card(
        iCardNumber,
        NULL,
        BOOL_TRUE,
        szMIDIDevice,
        MIDI_DEVICE_MAX_LENGTH
    ))) {
        return ERR_OK;
    }

    return ERR_ERROR_GENERIC;
}

/* Print the list of MIDI devices as a table
 * with colums (MIDI Device, Card Name). */
void print_midi_devices(void) {
    int iCard = -1;
    char *szCardName;

    fprintf(stdout, "MIDI Device\tCard Name\n");
    while ((! ERR_ALSA_CODE_IS_ERROR(snd_card_next(&iCard))) && (iCard >= 0)) {
        if (ERR_ALSA_CODE_IS_ERROR(snd_card_get_name(iCard, &szCardName))) {
            /* ignore error and continue looping over the available cards */
            continue;
        }
        if (szCardName == NULL) {
            continue;
        }
        probe_midi_devices_for_card(iCard, szCardName, BOOL_FALSE, NULL, 0);
        free(szCardName);
    }
}

/* Return the name of the given RME output, for logging purposes. */
const char *get_output_name(unsigned char chRMEOutput) {
    return (chRMEOutput == RME_PARAM_LINE) ? "line12" : "phones34";
}

/* Convert the given volume value (in [VOL_MIN, VOL_MAX])
 * to a dB value (in [dVolumeMinDB, dVolumeMaxDB]), with a linear mapping. */
static double convert_volume_control_value_to_db(
    int iVolume,
    double dVolumeMinDB,
    double dVolumeMaxDB
) {
    return dVolumeMinDB + ((dVolumeMaxDB - dVolumeMinDB) * iVolume) / VOL_MAX;
}

/* Convert the given dB value to a volume value (in [VOL_MIN, VOL_MAX]),
 * with a linear mapping, rounding to the nearest volume value.
 *
 * This is the inverse of convert_volume_control_value_to_db();
 * dB values below dVolumeMinDB or above dVolumeMaxDB
 * are mapped to VOL_MIN or VOL_MAX, respectively. */
int convert_db_to_volume_control_value(
    double dValueDB,
    double dVolumeMinDB,
    double dVolumeMaxDB
) {
    long lVolume = lround(
        ((dValueDB - dVolumeMinDB) * VOL_MAX) / (dVolumeMaxDB - dVolumeMinDB)
    );

    if (lVolume < VOL_MIN) {
        return VOL_MIN;
    }
    if (lVolume > VOL_MAX) {
        return VOL_MAX;
    }
    return (int)lVolume;
}

/* Convert the given volume value in dB to the corresponding raw value,
 * in units of 0.1 dB and limited to the range allowed by the device,
 * that is sent to the RME ADI-2 device to set that volume. */
static int convert_db_value_to_raw_volume(double dValueDB) {
    int raw = (
        RME_VALUE_RAW_VOLUME_OFFSET
        + (int)lround(dValueDB * RME_VALUE_RAW_VOLUME_MULTIPLIER)
    );

    /* Ensure the raw value is in the allowed range */
    if (raw < RME_VALUE_RAW_VOLUME_MIN) {
        raw = RME_VALUE_RAW_VOLUME_MIN;
    }
    if (raw > RME_VALUE_RAW_VOLUME_MAX) {
        raw = RME_VALUE_RAW_VOLUME_MAX;
    }
    return raw;
}

/* Convert the given volume value in dB to the corresponding two bytes
 * that can be sent to the RME ADI-2 device via MIDI SysEx
 * to set that volume. */
static void convert_db_value_to_sysex_bytes(
    double dValueDB,
    unsigned char *pchHigh,
    unsigned char *pchLow
) {
    int raw = convert_db_value_to_raw_volume(dValueDB);

    /* Assign to the two byte output arguments.
     *
     * NOTE: the following masks are CORRECT,
     *       in particular the computation of pchHigh:
     *       positive dB values wrap to 00 xx
     *       as the 12-bit encoding requires. */
    *pchHigh = (raw >> 7) & RME_PARAM_VALUE_HIGH_MASK;
    *pchLow = raw & RME_PARAM_VALUE_LOW_MASK;
}

/* Convert the two value bytes of a volume parameter,
 * as sent by the RME ADI-2 device via MIDI SysEx,
 * to the corresponding volume value in dB.
 *
 * This is the inverse of convert_db_value_to_sysex_bytes(),
 * except that the value is not limited to the range allowed
 * when setting the volume. */
double convert_sysex_bytes_to_db(
    unsigned char chHigh,
    unsigned char chLow
) {
    int raw = (
        ((chHigh & RME_PARAM_VALUE_HIGH_MASK) << 7) |
        (chLow & RME_PARAM_VALUE_LOW_MASK)
    );

    /* The value is a 12-bit two's complement integer:
     * the upper half of the 12-bit range holds the negative values */
    if (raw >= (RME_VALUE_RAW_VOLUME_OFFSET / 2)) {
        raw -= RME_VALUE_RAW_VOLUME_OFFSET;
    }
    return (double)raw / RME_VALUE_RAW_VOLUME_MULTIPLIER;
}

/* Return true if sending the given volume value (in [VOL_MIN, VOL_MAX])
 * to the RME ADI-2 device would set exactly the given dB value,
 * at the 0.1 dB resolution of the device, and false otherwise.
 *
 * In other words: return true if a device whose volume is dValueDB
 * already is where the volume value iVolume would put it. */
int is_volume_control_value_at_db(
    int iVolume,
    double dValueDB,
    double dVolumeMinDB,
    double dVolumeMaxDB
) {
    int iRawOfVolume = convert_db_value_to_raw_volume(
        convert_volume_control_value_to_db(iVolume, dVolumeMinDB, dVolumeMaxDB)
    );
    int iRawOfValueDB = (
        RME_VALUE_RAW_VOLUME_OFFSET
        + (int)lround(dValueDB * RME_VALUE_RAW_VOLUME_MULTIPLIER)
    );
    return (iRawOfVolume == iRawOfValueDB) ? BOOL_TRUE : BOOL_FALSE;
}

/* Send an absolute dB level to ADI-2 via MIDI SysEx */
static int send_db(
    snd_rawmidi_t *midi,
    unsigned char chRMEDeviceID,
    unsigned char chRMEOutput,
    double dValueDB
) {
    unsigned char chHighByte = 0;
    unsigned char chLowByte = 0;
    convert_db_value_to_sysex_bytes(dValueDB, &chHighByte, &chLowByte);

    /* Example: set -10.0 dB on line 1/2 on RME ADI 2/4 PRO SE

       F0 00 20 0D 73 02 1B 1F 1C F7
       -- -------- -- -- -- ----- --
       ^  ^        ^  ^  ^  ^     ^
       |  |        |  |  |  |     |
       |  |        |  |  |  |     +- SysEx end (0xF7)
       |  |        |  |  |  +- -10 db
       |  |        |  |  +- line 1/2 (0x1B)
       |  |        |  +- set (0x02)
       |  |        +- ADI 2/4 PRO SE (0x73)
       |  +- RME ID (0x00 0x20 0x0D)
       +- SysEx start (0xF0)

    */
    unsigned char pchSysEx[] = {
        RME_SYSEX_START,                /* SysEx start */
        RME_SYSEX_MANUFACTURER_ID_0,    /* RME manufacturer ID */
        RME_SYSEX_MANUFACTURER_ID_1,
        RME_SYSEX_MANUFACTURER_ID_2,
        chRMEDeviceID,                  /* Device ID */
        RME_SYSEX_COMMAND_SET,          /* Command: set value */
        chRMEOutput,                    /* Parameter: output (line12 or phones34) */
        chHighByte,                     /* Value: volume bytes */
        chLowByte,
        RME_SYSEX_END                   /* SysEx end */
    };

    log_verbose(
        "WRITE MIDI SysEx: "
        "%02X %02X %02X %02X %02X %02X %02X %02X %02X %02X"
        " (volume: %.1f dB, output: %s)",
        pchSysEx[0], pchSysEx[1], pchSysEx[2], pchSysEx[3], pchSysEx[4],
        pchSysEx[5], pchSysEx[6], pchSysEx[7], pchSysEx[8], pchSysEx[9],
        dValueDB,
        get_output_name(chRMEOutput)
    );

    ssize_t cbWritten = snd_rawmidi_write(midi, pchSysEx, sizeof(pchSysEx));
    if (ERR_ALSA_CODE_IS_ERROR(cbWritten)) {
        log_error("WRITE MIDI SysEx failed: %s", snd_strerror(cbWritten));
        return ERR_ERROR_GENERIC;
    }
    return ERR_OK;
}

/* Send control value as volume to ADI-2 */
int send_volume(
    snd_rawmidi_t *midi,
    unsigned char chRMEDeviceID,
    unsigned char chRMEOutput,
    int iValue,
    double dVolumeMinDB,
    double dVolumeMaxDB
) {
    double dValueDB = 0;
    int iRet = ERR_OK;

    dValueDB = convert_volume_control_value_to_db(
        iValue,
        dVolumeMinDB,
        dVolumeMaxDB
    );
    iRet = send_db(midi, chRMEDeviceID, chRMEOutput, dValueDB);
    if (ERR_CODE_IS_OK(iRet)) {
        log_info(
            "SET volume %d == %.1f dB on %s",
            iValue,
            dValueDB,
            get_output_name(chRMEOutput)
        );
    } else {
        log_error(
            "SET volume %d == %0.1f dB on %s failed: error %d",
            iValue,
            dValueDB,
            get_output_name(chRMEOutput),
            iRet
        );
    }
    return iRet;
}

/* Send mute on/off command to ADI-2 via MIDI SysEx */
int send_mute(
    snd_rawmidi_t *midi,
    unsigned char chRMEDeviceID,
    unsigned char chRMEOutput,
    unsigned char chRMEValueMute
) {
    /* Example: mute line 1/2 on RME ADI 2/4 PRO SE

       F0 00 20 0D 73 02 1B 60 01 F7
       -- -------- -- -- -- -- -- --
       ^  ^        ^  ^  ^  ^  ^  ^
       |  |        |  |  |  |  |  |
       |  |        |  |  |  |  |  +- SysEx end (0xF7)
       |  |        |  |  |  |  +- mute on (0x01)
       |  |        |  |  |  +- mute parameter (0x60)
       |  |        |  |  +- line 1/2 (0x1B)
       |  |        |  +- set (0x02)
       |  |        +- ADI 2/4 PRO SE (0x73)
       |  +- RME ID (0x00 0x20 0x0D)
       +- SysEx start (0xF0)

    */
    unsigned char pchSysEx[] = {
        RME_SYSEX_START,                /* SysEx start */
        RME_SYSEX_MANUFACTURER_ID_0,    /* RME manufacturer ID */
        RME_SYSEX_MANUFACTURER_ID_1,
        RME_SYSEX_MANUFACTURER_ID_2,
        chRMEDeviceID,                  /* Device ID */
        RME_SYSEX_COMMAND_SET,          /* Command: set value */
        chRMEOutput,                    /* Parameter: output (line12 or phones34) */
        RME_PARAM_MUTE,                 /* Parameter: mute */
        chRMEValueMute,                 /* Value: RME_VALUE_MUTE_OFF or RME_VALUE_MUTE_ON */
        RME_SYSEX_END                   /* SysEx end */
    };

    log_verbose(
        "WRITE MIDI SysEx: "
        "%02X %02X %02X %02X %02X %02X %02X %02X %02X %02X"
        " (mute: %s, output: %s)",
        pchSysEx[0], pchSysEx[1], pchSysEx[2], pchSysEx[3], pchSysEx[4],
        pchSysEx[5], pchSysEx[6], pchSysEx[7], pchSysEx[8], pchSysEx[9],
        (chRMEValueMute == RME_VALUE_MUTE_ON ? "on" : "off"),
        get_output_name(chRMEOutput)
    );

    ssize_t cbWritten = snd_rawmidi_write(midi, pchSysEx, sizeof(pchSysEx));
    if (ERR_ALSA_CODE_IS_ERROR(cbWritten)) {
        log_error("WRITE MIDI SysEx failed: %s", snd_strerror(cbWritten));
        return ERR_ERROR_GENERIC;
    } else {
        log_info(
            "SET mute %s on %s",
            (chRMEValueMute == RME_VALUE_MUTE_ON ? "on" : "off"),
            get_output_name(chRMEOutput)
        );
    }
    return ERR_OK;
}

/* Send the "send all settings" request to ADI-2 via MIDI SysEx.
 *
 * The device answers with several MIDI SysEx messages carrying
 * all its parameters, including the volume and the mute state
 * of its outputs, in the same 3-byte containers used to set them. */
int send_request_all_settings(
    snd_rawmidi_t *midi,
    unsigned char chRMEDeviceID
) {
    /* Example: request all settings from RME ADI 2/4 PRO SE

       F0 00 20 0D 73 03 09 F7
       -- -------- -- -- -- --
       ^  ^        ^  ^  ^  ^
       |  |        |  |  |  |
       |  |        |  |  |  +- SysEx end (0xF7)
       |  |        |  |  +- send all settings (0x09)
       |  |        |  +- request (0x03)
       |  |        +- ADI 2/4 PRO SE (0x73)
       |  +- RME ID (0x00 0x20 0x0D)
       +- SysEx start (0xF0)

    */
    unsigned char pchSysEx[] = {
        RME_SYSEX_START,                /* SysEx start */
        RME_SYSEX_MANUFACTURER_ID_0,    /* RME manufacturer ID */
        RME_SYSEX_MANUFACTURER_ID_1,
        RME_SYSEX_MANUFACTURER_ID_2,
        chRMEDeviceID,                  /* Device ID */
        RME_SYSEX_COMMAND_GET,          /* Command: request */
        RME_SYSEX_REQUEST_ALL_SETTINGS, /* Request: send all settings */
        RME_SYSEX_END                   /* SysEx end */
    };

    log_verbose(
        "WRITE MIDI SysEx: "
        "%02X %02X %02X %02X %02X %02X %02X %02X"
        " (request all settings)",
        pchSysEx[0], pchSysEx[1], pchSysEx[2], pchSysEx[3], pchSysEx[4],
        pchSysEx[5], pchSysEx[6], pchSysEx[7]
    );

    ssize_t cbWritten = snd_rawmidi_write(midi, pchSysEx, sizeof(pchSysEx));
    if (ERR_ALSA_CODE_IS_ERROR(cbWritten)) {
        log_error("WRITE MIDI SysEx failed: %s", snd_strerror(cbWritten));
        return ERR_ERROR_GENERIC;
    }
    return ERR_OK;
}
