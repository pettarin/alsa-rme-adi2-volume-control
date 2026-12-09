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

#include <alsa/asoundlib.h>                 /* for snd_ctl*, snd_rawmidi_t */

#include "alsa-helpers.h"                   /* ALSA card and control element helpers */
#include "constants.h"                      /* UDCE_NAME_MAX_LENGTH */
#include "device-state.h"                   /* DeviceOutputState */
#include "error-helpers.h"                  /* error codes */
#include "log-helpers.h"                    /* log helpers */
#include "midi-helpers.h"                   /* MIDI helpers */
#include "output-control.h"                 /* output controls */
#include "rme-adi2.h"                       /* RME ADI-2 specific constants */
#include "string-helpers.h"                 /* string helpers */
#include "type-helpers.h"                   /* boolean values */


/* *************************************************************************
 * Static functions
 * ************************************************************************* */

/* Return true if a volume read from the device must be sent back to it,
 * and false otherwise.
 *
 * It is never sent back if the device already is where the volume
 * value iVolume, which represents the read dValueDB in the control,
 * would put it: sending nothing when the device is already there
 * is what keeps reading and resending from looping.
 *
 * Otherwise, it is sent back:
 * - if dValueDB is outside [dVolumeMinDB, dVolumeMaxDB],
 *   only if the device volume must be bounded
 *   (bBoundDeviceVolume is true, see --bound-device-volume);
 * - if dValueDB is inside [dVolumeMinDB, dVolumeMaxDB],
 *   but off the grid of the volume values, only if the exact
 *   ALSA volume must be enforced
 *   (bEnforceALSAVolume is true, see --enforce-alsa-volume).
 *
 * The two options are independent: neither implies the other. */
static int is_volume_resend_needed(
    int iVolume,
    double dValueDB,
    double dVolumeMinDB,
    double dVolumeMaxDB,
    int bBoundDeviceVolume,
    int bEnforceALSAVolume
) {
    if (BOOL_IS_TRUE(is_volume_control_value_at_db(
        iVolume,
        dValueDB,
        dVolumeMinDB,
        dVolumeMaxDB
    ))) {
        return BOOL_FALSE;
    }
    if ((dValueDB < dVolumeMinDB) || (dValueDB > dVolumeMaxDB)) {
        return bBoundDeviceVolume;
    }
    return bEnforceALSAVolume;
}

/* Log the volume and/or the mute state of the given output control
 * that were just taken from the device. dValueDB is the volume
 * reported by the device, represented by the volume value of the control. */
static void log_state_from_device(
    const OutputControl *pOutputControl,
    int bLogVolume,
    double dValueDB,
    int bLogSwitch
) {
    const char *szOutputName = get_output_name(pOutputControl->chRMEOutput);

    if (BOOL_IS_TRUE(bLogVolume)) {
        log_info(
            "GET volume %d == %.1f dB on %s",
            pOutputControl->iVolume,
            dValueDB,
            szOutputName
        );
    }
    if (BOOL_IS_TRUE(bLogSwitch)) {
        log_info(
            "GET mute %s on %s",
            BOOL_IS_TRUE(pOutputControl->bSwitch) ? "off" : "on",
            szOutputName
        );
    }
}

/* Keep track of whether the volume of the device is outside
 * the dB range of the given output control, given the volume dValueDB
 * that the device just reported, and log it when it leaves the range:
 * from then on, the control can only show VOL_MIN or VOL_MAX.
 *
 * NOTE: it is logged once, not for each volume reported
 *       while the device stays outside the range. */
static void track_device_volume_range(
    OutputControl *pOutputControl,
    double dValueDB
) {
    int bOutOfRange = (
        (dValueDB < pOutputControl->dVolumeMinDB) ||
        (dValueDB > pOutputControl->dVolumeMaxDB)
    ) ? BOOL_TRUE : BOOL_FALSE;

    if (
        BOOL_IS_TRUE(bOutOfRange) &&
        BOOL_IS_FALSE(pOutputControl->bDeviceVolumeOutOfRange)
    ) {
        log_info(
            "The volume %.1f dB of %s on the device is outside "
            "[%.1f, %.1f] dB: the ALSA control shows %d",
            dValueDB,
            get_output_name(pOutputControl->chRMEOutput),
            pOutputControl->dVolumeMinDB,
            pOutputControl->dVolumeMaxDB,
            pOutputControl->iVolume
        );
    }
    pOutputControl->bDeviceVolumeOutOfRange = bOutOfRange;
}


/* *************************************************************************
 * Non-static functions
 * ************************************************************************* */

void apply_pending_state(
    snd_rawmidi_t *midi,
    OutputControl *pOutputControl
) {
    int iRet = ERR_OK;

    if (
        (pOutputControl == NULL) ||
        (BOOL_IS_FALSE(pOutputControl->bInitialized))
    ) {
        /* output control is not initialized, exit immediately */
        return;
    }

    if (BOOL_IS_TRUE(pOutputControl->bSwitchPending)) {
        /* UDCE enabled means mute off, UDCE disabled means mute on */
        iRet = send_mute(
            midi,
            pOutputControl->chRMEDeviceID,
            pOutputControl->chRMEOutput,
            BOOL_IS_TRUE(pOutputControl->bSwitch) ? RME_VALUE_MUTE_OFF : RME_VALUE_MUTE_ON
        );
        if (ERR_CODE_IS_OK(iRet)) {
            pOutputControl->bSwitchPending = BOOL_FALSE;
        }
    }

    if (
        BOOL_IS_TRUE(pOutputControl->bVolumePending) &&
        BOOL_IS_TRUE(pOutputControl->bSwitch)
    ) {
        iRet = send_volume(
            midi,
            pOutputControl->chRMEDeviceID,
            pOutputControl->chRMEOutput,
            pOutputControl->iVolume,
            pOutputControl->dVolumeMinDB,
            pOutputControl->dVolumeMaxDB
        );
        if (ERR_CODE_IS_OK(iRet)) {
            pOutputControl->bVolumePending = BOOL_FALSE;
            /* the device is now on a volume of the control */
            pOutputControl->bDeviceVolumeOutOfRange = BOOL_FALSE;
        }
    }
}

void apply_state(
    snd_rawmidi_t *midi,
    OutputControl *pOutputControl
) {
    if (
        (pOutputControl == NULL) ||
        (BOOL_IS_FALSE(pOutputControl->bInitialized))
    ) {
        /* output control is not initialized, exit immediately */
        return;
    }

    pOutputControl->bSwitchPending = BOOL_TRUE;
    if (
        BOOL_IS_TRUE(pOutputControl->bSwitch) ||
        (pOutputControl->iVolume != pOutputControl->iVolumeLast)
    ) {
        pOutputControl->bVolumePending = BOOL_TRUE;
    }
    apply_pending_state(midi, pOutputControl);
}

int control_has_new_state(OutputControl *pOutputControl) {
    return (
        (pOutputControl->iVolume != pOutputControl->iVolumeLast) ||
        (pOutputControl->bSwitch != pOutputControl->bSwitchLast)
    ) ? BOOL_TRUE : BOOL_FALSE;
}

void free_output_control(OutputControl *pOutputControl) {
    if (!((pOutputControl) && (BOOL_IS_TRUE(pOutputControl->bInitialized)))) {
        return;
    }

    if (pOutputControl->pVolumeID) {
        snd_ctl_elem_id_free(pOutputControl->pVolumeID);
        pOutputControl->pVolumeID = NULL;
    }
    if (pOutputControl->pSwitchID) {
        snd_ctl_elem_id_free(pOutputControl->pSwitchID);
        pOutputControl->pSwitchID = NULL;
    }
    pOutputControl->bInitialized = BOOL_FALSE;
}

int init_output_control(
    snd_ctl_t *ctl,
    unsigned char chRMEDeviceID,
    OutputParameters *pOutputParameters,
    const DeviceOutputState *pDeviceOutputState,
    int bAddDBMetadata,
    int bBoundDeviceVolume,
    int bEnforceALSAVolume,
    OutputControl *pOutputControl
) {
    int iRet = ERR_OK;

    if (BOOL_IS_FALSE(pOutputParameters->bControl)) {
        /* do not add controls for this output, exit immediately */
        goto cleanup;
    }

    pOutputControl->chRMEDeviceID = chRMEDeviceID;
    pOutputControl->chRMEOutput = pOutputParameters->chRMEOutput;

    /* set the min and max volume DB: they are needed below
     * to convert the volume reported by the device */
    pOutputControl->dVolumeMinDB = pOutputParameters->dMinDB;
    pOutputControl->dVolumeMaxDB = pOutputParameters->dMaxDB;

    /* set what to do with a volume read from the device
     * that the control cannot represent exactly: needed below too */
    pOutputControl->bBoundDeviceVolume = bBoundDeviceVolume;
    pOutputControl->bEnforceALSAVolume = bEnforceALSAVolume;

    /* set the initial values for bSwitch and iVolume to the startup values,
     * which are not on the device yet */
    pOutputControl->iVolume = pOutputParameters->iStartupVolume;
    pOutputControl->bSwitch = pOutputParameters->bStartupSwitch;
    pOutputControl->bVolumePending = BOOL_TRUE;
    pOutputControl->bSwitchPending = BOOL_TRUE;

    /* replace them with the values reported by the device, if any */
    if (pDeviceOutputState != NULL) {
        if (BOOL_IS_TRUE(pDeviceOutputState->bVolumeKnown)) {
            pOutputControl->iVolume = convert_db_to_volume_control_value(
                pDeviceOutputState->dVolumeDB,
                pOutputControl->dVolumeMinDB,
                pOutputControl->dVolumeMaxDB
            );
            pOutputControl->bVolumePending = is_volume_resend_needed(
                pOutputControl->iVolume,
                pDeviceOutputState->dVolumeDB,
                pOutputControl->dVolumeMinDB,
                pOutputControl->dVolumeMaxDB,
                pOutputControl->bBoundDeviceVolume,
                pOutputControl->bEnforceALSAVolume
            );
        } else {
            log_info(
                "The device did not report the volume of %s: "
                "using the startup value %d",
                get_output_name(pOutputControl->chRMEOutput),
                pOutputControl->iVolume
            );
        }
        if (BOOL_IS_TRUE(pDeviceOutputState->bSwitchKnown)) {
            pOutputControl->bSwitch = pDeviceOutputState->bSwitch;
            pOutputControl->bSwitchPending = BOOL_FALSE;
        } else {
            log_info(
                "The device did not report the mute state of %s: "
                "using the startup value %d",
                get_output_name(pOutputControl->chRMEOutput),
                pOutputControl->bSwitch
            );
        }
        log_state_from_device(
            pOutputControl,
            pDeviceOutputState->bVolumeKnown,
            pDeviceOutputState->dVolumeDB,
            BOOL_FALSE
        );
        if (BOOL_IS_TRUE(pDeviceOutputState->bVolumeKnown)) {
            track_device_volume_range(
                pOutputControl,
                pDeviceOutputState->dVolumeDB
            );
        }
        log_state_from_device(
            pOutputControl,
            BOOL_FALSE,
            0.0,
            pDeviceOutputState->bSwitchKnown
        );
    }

    /* set bSwitchLast and iVolumeLast */
    save_volume_switch_values(pOutputControl);

    /* copy the UDCE names, they will be used for logging and querying */
    safe_strncpy(
        pOutputControl->szUDCEVolumeName,
        pOutputParameters->szUDCEVolumeName,
        UDCE_NAME_MAX_LENGTH
    );
    safe_strncpy(
        pOutputControl->szUDCESwitchName,
        pOutputParameters->szUDCESwitchName,
        UDCE_NAME_MAX_LENGTH
    );

    /* Allocate and create volume UDCE */
    iRet = snd_ctl_elem_id_malloc(&(pOutputControl->pVolumeID));
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_error(
            "Cannot allocate volume UDCE '%s'",
            pOutputControl->szUDCEVolumeName
        );
        iRet = ERR_ERROR_GENERIC;
        goto cleanup;
    }
    iRet = install_control_element(
        ctl,
        pOutputControl->pVolumeID,
        pOutputControl->szUDCEVolumeName,
        pOutputControl->iVolume,
        BOOL_FALSE
    );
    if (ERR_CODE_IS_ERROR(iRet)) {
        log_error(
            "Cannot add volume UDCE '%s'",
            pOutputControl->szUDCEVolumeName
        );
        goto cleanup;
    }

    /* Add the dB metadata to the volume UDCE, if requested.
     *
     * NOTE: a failure is logged but it is not fatal,
     *       since the controls work without the dB metadata. */
    if (BOOL_IS_TRUE(bAddDBMetadata)) {
        (void)set_volume_db_range(
            ctl,
            pOutputControl->pVolumeID,
            pOutputControl->szUDCEVolumeName,
            pOutputControl->dVolumeMinDB,
            pOutputControl->dVolumeMaxDB
        );
    }

    /* Allocate and create switch UDCE */
    iRet = snd_ctl_elem_id_malloc(&(pOutputControl->pSwitchID));
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_error(
            "Cannot allocate switch UDCE '%s'",
            pOutputControl->szUDCESwitchName
        );
        iRet = ERR_ERROR_GENERIC;
        goto cleanup;
    }
    iRet = install_control_element(
        ctl,
        pOutputControl->pSwitchID,
        pOutputControl->szUDCESwitchName,
        pOutputControl->bSwitch,
        BOOL_TRUE
    );
    if (ERR_CODE_IS_ERROR(iRet)) {
        log_error(
            "Cannot add switch UDCE '%s'",
            pOutputControl->szUDCESwitchName
        );
        goto cleanup;
    }

    pOutputControl->bInitialized = BOOL_TRUE;

    iRet = ERR_OK;

cleanup:

    if (ERR_CODE_IS_ERROR(iRet)) {
        if (pOutputControl->pVolumeID) {
            snd_ctl_elem_id_free(pOutputControl->pVolumeID);
            pOutputControl->pVolumeID = NULL;
        }
        if (pOutputControl->pSwitchID) {
            snd_ctl_elem_id_free(pOutputControl->pSwitchID);
            pOutputControl->pSwitchID = NULL;
        }
    }

    return iRet;
}

int is_event_from_output_control(
    snd_ctl_event_t *event,
    OutputControl *pOutputControl
) {
    if (
        (pOutputControl == NULL) ||
        (BOOL_IS_FALSE(pOutputControl->bInitialized))
    ) {
        /* output control is not initialized, exit immediately with false */
        return BOOL_FALSE;
    }
    return (
        BOOL_IS_TRUE(is_event_from_udce(event, pOutputControl->pVolumeID)) ||
        BOOL_IS_TRUE(is_event_from_udce(event, pOutputControl->pSwitchID))
    ) ? BOOL_TRUE : BOOL_FALSE;
}

void save_volume_switch_values(OutputControl *pOutputControl) {
    pOutputControl->iVolumeLast = pOutputControl->iVolume;
    pOutputControl->bSwitchLast = pOutputControl->bSwitch;
}

void sync_output_control_from_device(
    snd_ctl_t *ctl,
    snd_rawmidi_t *midi,
    OutputControl *pOutputControl,
    DeviceOutputState *pDeviceOutputState
) {
    double dValueDB = 0;
    int iVolume = 0;
    int bSwitch = BOOL_FALSE;

    if (
        (pOutputControl == NULL) ||
        (BOOL_IS_FALSE(pOutputControl->bInitialized)) ||
        (pDeviceOutputState == NULL)
    ) {
        /* output control is not initialized, exit immediately */
        return;
    }
    if (
        BOOL_IS_FALSE(pDeviceOutputState->bVolumeChanged) &&
        BOOL_IS_FALSE(pDeviceOutputState->bSwitchChanged)
    ) {
        /* nothing was reported for this output, exit immediately */
        return;
    }

    if (BOOL_IS_TRUE(pDeviceOutputState->bVolumeChanged)) {
        pDeviceOutputState->bVolumeChanged = BOOL_FALSE;
        dValueDB = pDeviceOutputState->dVolumeDB;

        if (BOOL_IS_TRUE(is_volume_control_value_at_db(
            pOutputControl->iVolume,
            dValueDB,
            pOutputControl->dVolumeMinDB,
            pOutputControl->dVolumeMaxDB
        ))) {
            /* the device is where the control would put it:
             * nothing to change, nothing to send */
            pOutputControl->bVolumePending = BOOL_FALSE;
        } else {
            iVolume = convert_db_to_volume_control_value(
                dValueDB,
                pOutputControl->dVolumeMinDB,
                pOutputControl->dVolumeMaxDB
            );
            if (iVolume == pOutputControl->iVolume) {
                /* the control already shows the nearest volume value */
                pOutputControl->bVolumePending = is_volume_resend_needed(
                    iVolume,
                    dValueDB,
                    pOutputControl->dVolumeMinDB,
                    pOutputControl->dVolumeMaxDB,
                    pOutputControl->bBoundDeviceVolume,
                    pOutputControl->bEnforceALSAVolume
                );
            } else if (ERR_CODE_IS_OK(write_alsa_udce_integer_value(
                ctl,
                pOutputControl->pVolumeID,
                iVolume
            ))) {
                pOutputControl->iVolume = iVolume;
                pOutputControl->iVolumeLast = iVolume;
                pOutputControl->bVolumePending = is_volume_resend_needed(
                    iVolume,
                    dValueDB,
                    pOutputControl->dVolumeMinDB,
                    pOutputControl->dVolumeMaxDB,
                    pOutputControl->bBoundDeviceVolume,
                    pOutputControl->bEnforceALSAVolume
                );
                log_state_from_device(
                    pOutputControl,
                    BOOL_TRUE,
                    dValueDB,
                    BOOL_FALSE
                );
            } else {
                log_error(
                    "Unable to set '%s' to the volume read from the device",
                    pOutputControl->szUDCEVolumeName
                );
            }
        }
        track_device_volume_range(pOutputControl, dValueDB);
    }

    if (BOOL_IS_TRUE(pDeviceOutputState->bSwitchChanged)) {
        pDeviceOutputState->bSwitchChanged = BOOL_FALSE;
        bSwitch = pDeviceOutputState->bSwitch;

        if (bSwitch == pOutputControl->bSwitch) {
            /* the device is in the mute state of the control:
             * nothing to change, nothing to send */
            pOutputControl->bSwitchPending = BOOL_FALSE;
        } else if (ERR_CODE_IS_OK(write_alsa_udce_boolean_value(
            ctl,
            pOutputControl->pSwitchID,
            bSwitch
        ))) {
            pOutputControl->bSwitch = bSwitch;
            pOutputControl->bSwitchLast = bSwitch;
            pOutputControl->bSwitchPending = BOOL_FALSE;
            log_state_from_device(
                pOutputControl,
                BOOL_FALSE,
                0.0,
                BOOL_TRUE
            );
        } else {
            log_error(
                "Unable to set '%s' to the mute state read from the device",
                pOutputControl->szUDCESwitchName
            );
        }
    }

    /* Send what is still to be sent, if anything */
    apply_pending_state(midi, pOutputControl);
}
