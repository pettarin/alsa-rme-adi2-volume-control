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

#define _GNU_SOURCE                                         /* for ppoll() */

#include <alsa/asoundlib.h>                                 /* for snd* */
#include <errno.h>                                          /* for errno, EINTR, etc. */
#include <getopt.h>                                         /* for getopt_long(), optarg, optind */
#include <poll.h>                                           /* for ppoll() */
#include <stdio.h>                                          /* for stderr, stdout, etc. */
#include <string.h>                                         /* for str* */

#include "alsa-helpers.h"                                   /* ALSA card helpers */
#include "alsa-rme-adi2-volume-control.h"                   /* service constants and macros */
#include "configuration-file.h"                             /* JSON configuration file helpers */
#include "constants.h"                                      /* shared constants */
#include "device-state.h"                                   /* device state reader */
#include "error-helpers.h"                                  /* error codes */
#include "exit-codes.h"                                     /* exit codes */
#include "log-helpers.h"                                    /* log helpers */
#include "midi-helpers.h"                                   /* MIDI helpers */
#include "output-control.h"                                 /* output controls */
#include "rme-adi2.h"                                       /* RME ADI-2 specific constants */
#include "rme-devices.h"                                    /* RME device family helpers */
#include "signal-helpers.h"                                 /* termination signals and event wait */
#include "string-helpers.h"                                 /* string helpers */
#include "type-helpers.h"                                   /* boolean values */


/* *************************************************************************
 * Local type declarations
 * ************************************************************************* */

/* Configuration of the service, from the command line options
 * and from the autodetection of the ALSA card, RME device, and MIDI device */
typedef struct {
    OutputParameters stLine12;                              /* parameters of line output 1/2 */
    OutputParameters stPhones34;                            /* parameters of phones output 3/4 */
    char szCardHw[CARD_HW_MAX_LENGTH];                      /* ALSA card identifier as "hw:N"; set from iCardNumber */
    char szMIDIDevice[MIDI_DEVICE_MAX_LENGTH];              /* MIDI device (e.g., "hw:N,x,y"), or MIDI_DEVICE_AUTODETECT */
    char szDeviceName[DEVICE_NAME_MAX_LENGTH];          /* RME device name, or DEVICE_NAME_AUTODETECT */
    int iCardNumber;                                        /* ALSA card number, or CARD_NUMBER_NOT_SET */
    int iDeviceID;                                          /* RME device ID, or DEVICE_ID_NOT_SET */
    int bAddDBMetadata;                                     /* true to add dB metadata to the volume control elements */
    int bBoundDeviceVolume;                                 /* true to bound the volume of the device to the min/max dB values */
    int bEnforceALSAVolume;                                 /* true to enforce the exact ALSA volume on the device */
    int bIgnoreCardErrors;                                  /* true to ignore the errors of the ALSA card in the monitor loop */
    int bIgnoreMIDIErrors;                                  /* true to ignore the errors of the MIDI input in the monitor loop */
    int bInitializeStateFromDevice;                         /* true to read the initial state and volume from the device */
    int bListCards;                                         /* true to list the ALSA cards and exit */
    int bListDeviceIDs;                                     /* true to list the supported device IDs and exit */
    int bListDeviceNames;                                   /* true to list the supported device names and exit */
    int bListMIDIDevices;                                   /* true to list the MIDI devices and exit */
    int bLockCard;                                          /* true to lock the ALSA card, allowing one instance per card */
    int bPrintExitCodes;                                    /* true to print the exit codes and exit */
    int bPrintLicense;                                      /* true to print the license and exit */
    int bPrintUsage;                                        /* true to print the usage and exit */
    int bPrintVersion;                                      /* true to print the version and exit */
    int bSynchronizeState;                                  /* true to reflect the changes made on the device in the ALSA controls */
    int bUninstall;                                         /* true to uninstall the control elements and exit */
    int bUninstallOnExit;                                   /* true to uninstall the control elements when the program exits */
} ServiceConfiguration;

/* A command line option with its double value,
 * used by the table-driven validation functions */
typedef struct {
    char szOptionName[64];                                  /* name of the command line option */
    double dValue;                                          /* value of the option */
} StringDoublePair;

/* A command line option with its integer value,
 * used by the table-driven validation functions */
typedef struct {
    char szOptionName[64];                                  /* name of the command line option */
    int iValue;                                             /* value of the option */
} StringIntegerPair;


/* *************************************************************************
 * Global state variables
 * ************************************************************************* */

/* Service configuration */
static ServiceConfiguration gpConfiguration = {
    .stLine12 = {
        .szUDCEVolumeName = UDCE_LINE12_VOLUME_NAME,
        .szUDCESwitchName = UDCE_LINE12_SWITCH_NAME,
        .dMinDB = DEFAULT_LINE12_VOLUME_MIN_DB,
        .dMaxDB = DEFAULT_LINE12_VOLUME_MAX_DB,
        .bControl = DEFAULT_LINE12_CONTROL,
        .iStartupVolume = DEFAULT_LINE12_STARTUP_VOLUME_VALUE,
        .bStartupSwitch = DEFAULT_LINE12_STARTUP_SWITCH_VALUE,
        .chRMEOutput = RME_PARAM_LINE
    },
    .stPhones34 = {
        .szUDCEVolumeName = UDCE_PHONES34_VOLUME_NAME,
        .szUDCESwitchName = UDCE_PHONES34_SWITCH_NAME,
        .dMinDB = DEFAULT_PHONES34_VOLUME_MIN_DB,
        .dMaxDB = DEFAULT_PHONES34_VOLUME_MAX_DB,
        .bControl = DEFAULT_PHONES34_CONTROL,
        .iStartupVolume = DEFAULT_PHONES34_STARTUP_VOLUME_VALUE,
        .bStartupSwitch = DEFAULT_PHONES34_STARTUP_SWITCH_VALUE,
        .chRMEOutput = RME_PARAM_PHONES
    },
    .szCardHw = DEFAULT_CARD_HW,
    .szMIDIDevice = DEFAULT_MIDI_DEVICE,
    .szDeviceName = DEFAULT_DEVICE_NAME,
    .iCardNumber = DEFAULT_CARD_NUMBER,
    .iDeviceID = DEFAULT_DEVICE_ID,
    .bAddDBMetadata = DEFAULT_ADD_DB_METADATA,
    .bBoundDeviceVolume = DEFAULT_BOUND_DEVICE_VOLUME,
    .bEnforceALSAVolume = DEFAULT_ENFORCE_ALSA_VOLUME,
    .bIgnoreCardErrors = DEFAULT_IGNORE_CARD_ERRORS,
    .bIgnoreMIDIErrors = DEFAULT_IGNORE_MIDI_ERRORS,
    .bInitializeStateFromDevice = DEFAULT_INITIALIZE_STATE_FROM_DEVICE,
    .bListCards = DEFAULT_LIST_CARDS,
    .bListDeviceIDs = DEFAULT_LIST_DEVICE_IDS,
    .bListDeviceNames = DEFAULT_LIST_DEVICE_NAMES,
    .bListMIDIDevices = DEFAULT_LIST_MIDI_DEVICES,
    .bLockCard = DEFAULT_LOCK_CARD,
    .bPrintExitCodes = DEFAULT_PRINT_EXIT_CODES,
    .bPrintLicense = DEFAULT_PRINT_LICENSE,
    .bPrintUsage = DEFAULT_PRINT_USAGE,
    .bPrintVersion = DEFAULT_PRINT_VERSION,
    .bSynchronizeState = DEFAULT_SYNCHRONIZE_STATE,
    .bUninstall = DEFAULT_UNINSTALL,
    .bUninstallOnExit = DEFAULT_UNINSTALL_ON_EXIT
};


/* *************************************************************************
 * Monitor Loop
 * ************************************************************************* */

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

/* Monitor loop (main service loop).
 *
 * If pReader is not NULL, the mute and volume changes made on the device
 * are reflected in the output controls; if it is NULL, only the changes
 * of the output controls are sent to the device.
 *
 * An error of the ALSA card or of the MIDI input ends the loop,
 * unless it must be ignored (bIgnoreCardErrors and bIgnoreMIDIErrors
 * being true, respectively): in that case the error is logged, and the loop
 * goes on after waiting for IGNORED_ERROR_RETRY_DELAY_MS, so that
 * an error that persists does not make the loop spin.
 * The following errors are never ignored: those that occur before
 * the loop starts, a failed wait (ERR_ERROR_EVENT_WAIT), and the removal
 * of a control element (ERR_ERROR_CONTROL_REMOVED). */
static int monitor_loop(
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


/* *************************************************************************
 * CLI Helpers
 * ************************************************************************* */

/* Return true if at least one output is selected
 * (that is, at most one of --no-line12 and --no-phones34 was provided),
 * and false otherwise. */
static int validate_no_output_options(void) {
    if (
        BOOL_IS_TRUE(gpConfiguration.stLine12.bControl) ||
        BOOL_IS_TRUE(gpConfiguration.stPhones34.bControl)
    ) {
        return BOOL_TRUE;
    }
    log_error(
        "Options '--no-line12' and '--no-phones34' "
        "cannot be both specified at the same time"
    );
    return BOOL_FALSE;
}

/* Return true if the device ID in the configuration is supported
 * (or was not set), and false otherwise. */
static int validate_device_id(int bDeviceIDWasSet) {
    int iDeviceID = gpConfiguration.iDeviceID;
    if (BOOL_IS_TRUE(
        ((BOOL_IS_FALSE(bDeviceIDWasSet)) && (iDeviceID == DEVICE_ID_NOT_SET)) ||
        (find_device_family_by_id(iDeviceID) != NULL)
    )) {
        return BOOL_TRUE;
    }
    log_error("Invalid device ID: '0x%02X'", iDeviceID);
    return BOOL_FALSE;
}

/* Return true if the device name in the configuration is supported
 * (or it was not set), and false otherwise. */
static int validate_device_name(void) {
    const char *szDeviceName = gpConfiguration.szDeviceName;
    if (
        (BOOL_IS_TRUE(device_name_is_autodetect(szDeviceName))) ||
        (find_device_family_by_name(szDeviceName) != NULL)
    ) {
        return BOOL_TRUE;
    }
    log_error("Invalid device name: '%s'", gpConfiguration.szDeviceName);
    return BOOL_FALSE;
}

/* Return true if the MIDI device in the configuration is supported
 * (or it was not set), and false otherwise. */
static int validate_midi_device(void) {
    /* NOTE: for now only check if the string is not empty;
     *       not checking if szMIDIDevice is in the form "hw:X[,Y[,Z]]"
     *       since the value might be provided by the user and
     *       it is not clear that that form is the only one accepted by ALSA. */
    const char *szMIDIDevice = gpConfiguration.szMIDIDevice;
    size_t cbMIDIDevice = sizeof(gpConfiguration.szMIDIDevice);
    if (BOOL_IS_TRUE(strnlen(szMIDIDevice, cbMIDIDevice) > 0)) {
        return BOOL_TRUE;
    }
    log_error("Invalid midi device: '%s'", gpConfiguration.szMIDIDevice);
    return BOOL_FALSE;
}

/* Return true if the values in the configuration of the options
 * taking a boolean value (0 or 1) are valid, and false otherwise. */
static int validate_boolean_options(void) {
    StringIntegerPair pstPairs[] = {
        {"--add-db-metadata", gpConfiguration.bAddDBMetadata},
        {"--bound-device-volume", gpConfiguration.bBoundDeviceVolume},
        {"--enforce-alsa-volume", gpConfiguration.bEnforceALSAVolume},
        {"--ignore-card-errors", gpConfiguration.bIgnoreCardErrors},
        {"--ignore-midi-errors", gpConfiguration.bIgnoreMIDIErrors},
        {"--initialize-state-from-device", gpConfiguration.bInitializeStateFromDevice},
        {"--synchronize-state", gpConfiguration.bSynchronizeState},
    };
    size_t cCount = sizeof(pstPairs) / sizeof(pstPairs[0]);

    for (size_t i = 0; i < cCount; i++) {
        if (BOOL_IS_FALSE(BOOL_IS_VALID(pstPairs[i].iValue))) {
            log_error(
                "Invalid value for option '%s': '%d'",
                pstPairs[i].szOptionName,
                pstPairs[i].iValue
            );
            return BOOL_FALSE;
        }
    }
    return BOOL_TRUE;
}

/* Return true if the line12/phones34 initial raw volume values
 * in the configuration are supported (or they were not set),
 * and false otherwise. */
static int validate_initial_raw_volume_value(int iVolume, const char *szOption) {
    if ((iVolume >= VOL_MIN) && (iVolume <= VOL_MAX)) {
        return BOOL_TRUE;
    }
    log_error(
        "Invalid initial raw volume value for option '%s': '%d'",
        szOption,
        iVolume
    );
    return BOOL_FALSE;
}
static int validate_initial_raw_volume_values(void) {
    StringIntegerPair pstPairs[] = {
        {"--line12-volume", gpConfiguration.stLine12.iStartupVolume},
        {"--phones34-volume", gpConfiguration.stPhones34.iStartupVolume},
    };
    size_t cCount = sizeof(pstPairs) / sizeof(pstPairs[0]);

    for (size_t i = 0; i < cCount; i++) {
        if (BOOL_IS_FALSE(
            validate_initial_raw_volume_value(
                pstPairs[i].iValue,
                pstPairs[i].szOptionName
            )
        )) {
            return BOOL_FALSE;
        }
    }
    return BOOL_TRUE;
}

/* Return true if the line12/phones34 initial switch values
 * in the configuration are supported (or they were not set),
 * and false otherwise. */
static int validate_initial_switch_value(int iValue, const char *szOption) {
    if (BOOL_IS_VALID(iValue)) {
        return BOOL_TRUE;
    }
    log_error(
        "Invalid initial switch value for option '%s': '%d'",
        szOption,
        iValue
    );
    return BOOL_FALSE;
}
static int validate_initial_switch_values(void) {
    StringIntegerPair pstPairs[] = {
        {"--line12-switch", gpConfiguration.stLine12.bStartupSwitch},
        {"--phones34-switch", gpConfiguration.stPhones34.bStartupSwitch},
    };
    size_t cCount = sizeof(pstPairs) / sizeof(pstPairs[0]);

    for (size_t i = 0; i < cCount; i++) {
        if (BOOL_IS_FALSE(
            validate_initial_switch_value(
                pstPairs[i].iValue,
                pstPairs[i].szOptionName
            )
        )) {
            return BOOL_FALSE;
        }
    }
    return BOOL_TRUE;
}

/* Return true if the line12/phones34 min/max DB values
 * in the configuration are supported (or they were not set),
 * and false otherwise. */
static int validate_min_max_db_values(void) {
    StringDoublePair pstPairs[] = {
        {"--line12-min-db", gpConfiguration.stLine12.dMinDB},
        {"--line12-max-db", gpConfiguration.stLine12.dMaxDB},
        {"--phones34-min-db", gpConfiguration.stPhones34.dMinDB},
        {"--phones34-max-db", gpConfiguration.stPhones34.dMaxDB},
    };
    size_t cCount = sizeof(pstPairs) / sizeof(pstPairs[0]);

    for (size_t i = 0; i < cCount; i++) {
        if (BOOL_IS_TRUE(
            (pstPairs[i].dValue < RME_VALUE_VOLUME_MIN_DB) ||
            (pstPairs[i].dValue > RME_VALUE_VOLUME_MAX_DB)
        )) {
            log_error(
                "Invalid value '%0.1f' for option '%s': "
                "it must be between '%0.1f' dB and '%0.1f' dB",
                pstPairs[i].dValue,
                pstPairs[i].szOptionName,
                RME_VALUE_VOLUME_MIN_DB,
                RME_VALUE_VOLUME_MAX_DB
            );
            return BOOL_FALSE;
        }
    }

    for (size_t i = 0; i < cCount; i += 2) {
        if (BOOL_IS_TRUE(
            (pstPairs[i].dValue >= pstPairs[i + 1].dValue)
        )) {
            log_error(
                "The value of option '%s' must be smaller than "
                "the value of option '%s'. "
                "Got instead: '%0.1f' >= '%0.1f'.",
                pstPairs[i].szOptionName,
                pstPairs[i + 1].szOptionName,
                pstPairs[i].dValue,
                pstPairs[i + 1].dValue
            );
            return BOOL_FALSE;
        }
    }

    return BOOL_TRUE;
}

static void print_device_names(void) {
    fprintf(stdout, "RME Product Family (Device Name)\n");
    fprintf(stdout, "- '%s'\n", DEVICE_NAME_AUTODETECT);
    for (size_t i = 0; i < DEVICE_FAMILIES_COUNT; i++) {
        fprintf(
            stdout,
            "- '%s'\n",
            DEVICE_FAMILIES[i].szDeviceName
        );
    }
}

static void print_device_ids(void) {
    fprintf(stdout, "ID\tRME Product Family\n");
    for (size_t i = 0; i < DEVICE_FAMILIES_COUNT; i++) {
        fprintf(
            stdout,
            "0x%02X\t%s\n",
            DEVICE_FAMILIES[i].chDeviceID,
            DEVICE_FAMILIES[i].szDeviceName
        );
    }
}

static void print_usage(const char *sProgramName, FILE *pStream) {
    fprintf(pStream, "Usage: %s [options]\n", sProgramName);
    fprintf(pStream, "\n");
    fprintf(pStream, "Creates ALSA mute and volume controls for RME ADI-2 devices.\n");
    fprintf(pStream, "\n");
    fprintf(pStream, "Options:\n"); /* keep sorted by short option, then lexicographically */
    fprintf(pStream, "  -a, --add-db-metadata %d|%d               Add dB metadata to the volume controls, so that mixers can display dB values (%d=do not add, %d=add, default: %d)\n", BOOL_FALSE, BOOL_TRUE, BOOL_FALSE, BOOL_TRUE, gpConfiguration.bAddDBMetadata);
    fprintf(pStream, "  -b, --bound-device-volume %d|%d           Bound the device volume to the min/max dB values (%d=do not bound, %d=bound, default: %d)\n", BOOL_FALSE, BOOL_TRUE, BOOL_FALSE, BOOL_TRUE, DEFAULT_BOUND_DEVICE_VOLUME);
    fprintf(pStream, "  -c, --configuration-file-path PATH      Read the options from the configuration file in JSON format located at the given path\n");
    fprintf(pStream, "  -C, --card-number INTEGER               Use the ALSA card with the given number; if specified, overrides the card detected by --device-name; option --list-cards prints the detected ones\n");
    fprintf(pStream, "  -d, --device-name STRING                RME device name (case sensitive, default: '%s'); option --list-device-names prints the supported ones\n", DEFAULT_DEVICE_NAME);
    fprintf(pStream, "  -D, --device-id INTEGER                 RME device ID; if specified, overrides the device ID detected by --device-name; option --list-device-ids prints the supported ones\n");
    fprintf(pStream, "  -e, --enforce-alsa-volume %d|%d           Enforce the exact ALSA volume on the device (%d=do not enforce, %d=enforce; default: %d)\n", BOOL_FALSE, BOOL_TRUE, BOOL_FALSE, BOOL_TRUE, DEFAULT_ENFORCE_ALSA_VOLUME);
    fprintf(pStream, "      --exit-codes                        Print the exit codes\n");
    fprintf(pStream, "  -h, --help                              Print this help\n");
    fprintf(pStream, "  -i, --initialize-state-from-device %d|%d  Read the initial state and volume of each output from the device (%d=do not read, %d=read, default: %d)\n", BOOL_FALSE, BOOL_TRUE, BOOL_FALSE, BOOL_TRUE, DEFAULT_INITIALIZE_STATE_FROM_DEVICE);
    fprintf(pStream, "      --ignore-card-errors %d|%d            Ignore the errors of the ALSA card in the monitor loop (%d=do not ignore, %d=ignore, default: %d)\n", BOOL_FALSE, BOOL_TRUE, BOOL_FALSE, BOOL_TRUE, DEFAULT_IGNORE_CARD_ERRORS);
    fprintf(pStream, "      --ignore-midi-errors %d|%d            Ignore the errors of the MIDI input in the monitor loop (%d=do not ignore, %d=ignore, default: %d)\n", BOOL_FALSE, BOOL_TRUE, BOOL_FALSE, BOOL_TRUE, DEFAULT_IGNORE_MIDI_ERRORS);
    fprintf(pStream, "      --license                           Print the license\n");
    fprintf(pStream, "  -k, --line12-switch %d|%d                 Initial state for line output 1/2 (%d=muted, %d=unmuted, default: %d)\n", BOOL_FALSE, BOOL_TRUE, BOOL_FALSE, BOOL_TRUE, DEFAULT_LINE12_STARTUP_SWITCH_VALUE);
    fprintf(pStream, "  -K, --line12-volume INTEGER             Initial raw volume for line output 1/2 (in [0, 100], default: %d)\n", DEFAULT_LINE12_STARTUP_VOLUME_VALUE);
    fprintf(pStream, "  -l, --line12-min-db DB                  Minimum dB value for line output 1/2, corresponding to 0%% volume (in [%0.1f, %0.1f], default: %.1f dB)\n", RME_VALUE_VOLUME_MIN_DB, RME_VALUE_VOLUME_MAX_DB, DEFAULT_LINE12_VOLUME_MIN_DB);
    fprintf(pStream, "  -L, --line12-max-db DB                  Maximum dB value for line output 1/2, corresponding to 100%% volume (in [%0.1f, %0.1f], default: %.1f dB)\n", RME_VALUE_VOLUME_MIN_DB, RME_VALUE_VOLUME_MAX_DB, DEFAULT_LINE12_VOLUME_MAX_DB);
    fprintf(pStream, "      --list-cards                        List all ALSA cards and exit\n");
    fprintf(pStream, "      --list-device-ids                   List all supported device IDs and exit\n");
    fprintf(pStream, "      --list-device-names                 List all supported device names and exit\n");
    fprintf(pStream, "      --list-midi-devices                 List all MIDI devices and exit\n");
    fprintf(pStream, "  -M, --midi-device STRING                Use the specified MIDI device: 'autodetect' (default) or 'hw:X[,Y[,Z]]'; option --list-midi-devices prints the detected ones\n");
    fprintf(pStream, "      --no-line12                         Do not install controls for line output 1/2\n");
    fprintf(pStream, "      --no-lock-card                      Do not lock the ALSA card, allowing more than one instance to run on it\n");
    fprintf(pStream, "      --no-phones34                       Do not install controls for phones output 3/4\n");
    fprintf(pStream, "      --no-uninstall-on-exit              Do not uninstall ALSA user-defined control elements when the program exits\n");
    fprintf(pStream, "  -o, --phones34-switch %d|%d               Initial state for phones output 3/4 (%d=muted, %d=unmuted, default: %d)\n", BOOL_FALSE, BOOL_TRUE, BOOL_FALSE, BOOL_TRUE, DEFAULT_PHONES34_STARTUP_SWITCH_VALUE);
    fprintf(pStream, "  -O, --phones34-volume INTEGER           Initial raw volume for phones output 3/4 (in [0, 100], default: %d)\n", DEFAULT_PHONES34_STARTUP_VOLUME_VALUE);
    fprintf(pStream, "  -p, --phones34-min-db DB                Minimum dB value for phones output 3/4, corresponding to 0%% volume (in [%0.1f, %0.1f], default: %.1f dB)\n", RME_VALUE_VOLUME_MIN_DB, RME_VALUE_VOLUME_MAX_DB, DEFAULT_PHONES34_VOLUME_MIN_DB);
    fprintf(pStream, "  -P, --phones34-max-db DB                Maximum dB value for phones output 3/4, corresponding to 100%% volume (in [%0.1f, %0.1f], default: %.1f dB)\n", RME_VALUE_VOLUME_MIN_DB, RME_VALUE_VOLUME_MAX_DB, DEFAULT_PHONES34_VOLUME_MAX_DB);
    fprintf(pStream, "  -s, --synchronize-state %d|%d             Reflect the state and volume changes made on the device (knob or IR remote) in the ALSA controls (%d=do not sync, %d=sync, default: %d)\n", BOOL_FALSE, BOOL_TRUE, BOOL_FALSE, BOOL_TRUE, DEFAULT_SYNCHRONIZE_STATE);
    fprintf(pStream, "      --uninstall                         Uninstall ALSA user-defined control elements and exit\n");
    fprintf(pStream, "  -v, --verbose                           Enable verbose output\n");
    fprintf(pStream, "  -V, --version                           Print the name and version of this program and exit\n");
    fprintf(pStream, "\n");
    fprintf(pStream, "Examples:\n");
    fprintf(pStream, "  %s --list-cards\n", sProgramName);
    fprintf(pStream, "  %s --list-midi-devices\n", sProgramName);
    fprintf(pStream, "  %s --uninstall\n", sProgramName);
    fprintf(pStream, "  %s --verbose --device-name \"%s\"\n", sProgramName, DEVICE_NAME_RME_ADI2_DAC);
    fprintf(pStream, "  %s --card-number 1 --device-id 0x%02X --line12-min-db -25.0 --line12-max-db 0.0 --initialize-state-from-device 0 --line12-volume 70 --line12-switch 1 --no-phones34\n", sProgramName, RME_DEVICE_FAMILY_ADI24_PRO);
}

static void print_exit_codes(void) {
    fprintf(stdout, "Code\tDescription\n");
    fprintf(stdout, "%d\t%s\n", EXIT_OK,                                             "Generic success code");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_GENERIC,                                  "Generic failure or unspecified error");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_INVALID_ARGUMENTS,                        "Invalid or excess arguments");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_CANNOT_FIND_CARD,                         "Cannot find ALSA card");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_CANNOT_OPEN_CARD,                         "Cannot open ALSA card");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_CANNOT_FIND_MIDI_DEVICE,                  "Cannot find MIDI device");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_CANNOT_OPEN_MIDI_DEVICE,                  "Cannot open MIDI device");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_CANNOT_ADD_CONTROL,                       "Cannot add controls to ALSA card");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_GENERIC_IN_MONITOR_LOOP,                  "Generic error in monitor loop");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_CONTROL_REMOVED,                          "ALSA control element removed");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_ALREADY_RUNNING,                          "Another instance is already running on the ALSA card");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_EVENT_WAIT,                               "Error during event wait");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_CARD_EVENT_POLL,                          "Error polling ALSA card events");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_MIDI_EVENT_POLL,                          "Error polling MIDI events");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_CARD_DISCONNECTED_AT_STARTUP,             "ALSA card disconnected at startup");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_MIDI_DEVICE_DISCONNECTED_AT_STARTUP,      "MIDI device disconnected at startup");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_CARD_DISCONNECTED_IN_MONITOR_LOOP,        "ALSA card disconnected in monitor loop");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_MIDI_DEVICE_DISCONNECTED_IN_MONITOR_LOOP, "MIDI device disconnected in monitor loop");
}

static void print_version(const char *sProgramName) {
    fprintf(
        stdout,
        "%s %s (build %s)\n",
        sProgramName,
        PROGRAM_VERSION,
        PROGRAM_BUILD_DATE
    );
}

static void print_license(void) {
    fprintf(stdout, "alsa-rme-adi2-volume-control - Service exposing ALSA mute/volume controls on an RME ADI-2 device via MIDI\n");
    fprintf(stdout, "Copyright (C) 2026  Alberto Pettarin\n");
    fprintf(stdout, "\n");
    fprintf(stdout, "This program is free software: you can redistribute it and/or modify\n");
    fprintf(stdout, "it under the terms of the GNU General Public License as published by\n");
    fprintf(stdout, "the Free Software Foundation, either version 3 of the License, or\n");
    fprintf(stdout, "(at your option) any later version.\n");
    fprintf(stdout, "\n");
    fprintf(stdout, "This program is distributed in the hope that it will be useful,\n");
    fprintf(stdout, "but WITHOUT ANY WARRANTY; without even the implied warranty of\n");
    fprintf(stdout, "MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the\n");
    fprintf(stdout, "GNU General Public License for more details.\n");
    fprintf(stdout, "\n");
    fprintf(stdout, "You should have received a copy of the GNU General Public License\n");
    fprintf(stdout, "along with this program.  If not, see <https://www.gnu.org/licenses/>.\n");
}

/* Parse the value szValue of the command line option szOption
 * as an integer (see parse_integer), storing it in *piResult on success.
 * If bCheckNotNegative is true, checks that the value is not negative.
 * Return true on success; otherwise, log an error and return false. */
static int parse_integer_option(
    const char *szOption,
    const char *szValue,
    int iBase,
    int bCheckNotNegative,
    int *piResult
) {
    int iResult = 0;
    if (BOOL_IS_FALSE(parse_integer(szValue, iBase, &iResult))) {
        log_error(
            "Invalid value '%s' for option '%s': it must be an integer",
            szValue,
            szOption
        );
        return BOOL_FALSE;
    }
    if (
        (BOOL_IS_TRUE(bCheckNotNegative)) &&
        (iResult < 0)
    ) {
        log_error(
            "Invalid value '%s' for option '%s': it must be an integer >= 0",
            szValue,
            szOption
        );
        return BOOL_FALSE;
    }
    *piResult = iResult;
    return BOOL_TRUE;
}

/* Parse the value szValue of the command line option szOption
 * as a finite double (see parse_finite_double), storing it in *pdResult.
 * Return true on success; otherwise, log an error and return false. */
static int parse_double_option(
    const char *szOption,
    const char *szValue,
    double *pdResult
) {
    if (
        BOOL_IS_TRUE(parse_finite_double(szValue, pdResult))
    ) {
        return BOOL_TRUE;
    }
    log_error(
        "Invalid value '%s' for option '%s': it must be a (finite) number",
        szValue,
        szOption
    );
    return BOOL_FALSE;
}

/* Parse the value szValue of the command line option szOption
 * as a string of size at most cMaxLength (including the NUL terminator),
 * storing it in *pszResult.
 * Return true on success; otherwise, log an error and return false. */
static int parse_fixed_size_string_option(
    const char *szOption,
    const char *szValue,
    size_t cMaxLength,
    char *pszResult
) {
    if (strnlen(szValue, cMaxLength) >= cMaxLength) {
        log_error(
            "Invalid value '%s' for option '%s': it must be shorter than %zu characters",
            szValue,
            szOption,
            cMaxLength
        );
        return BOOL_FALSE;
    }
    safe_strncpy(pszResult, szValue, cMaxLength);
    return BOOL_TRUE;
}

/* Short options accepted on the command line, see gpLongOptions */
#define SHORT_OPTIONS "a:b:c:C:d:D:e:Ehi:k:K:l:L:M:No:O:p:P:QRs:STuUvVWXYz:Z:"

/* Short options that cannot be set in a configuration file:
 * the configuration file itself, and those that make
 * the program do something else than running the service */
#define SHORT_OPTIONS_NOT_IN_CONFIGURATION_FILE "cEhQRuVWXY"

/* Short options taking a boolean value (0 or 1),
 * which is a JSON boolean in a configuration file */
#define SHORT_OPTIONS_BOOLEAN "abeikoszZ"

/* Long options accepted on the command line.
 *
 * NOTE: the keys of a configuration file are derived from these names,
 *       see load_configuration_file(). */
static const struct option gpLongOptions[] = {
    /* keep sorted by long option name; use {0,0,0,0} sentinel to end */
    {"add-db-metadata",              required_argument, 0, 'a'},
    {"bound-device-volume",          required_argument, 0, 'b'},
    {"card-number",                  required_argument, 0, 'C'},
    {"configuration-file-path",      required_argument, 0, 'c'},
    {"device-id",                    required_argument, 0, 'D'},
    {"device-name",                  required_argument, 0, 'd'},
    {"enforce-alsa-volume",          required_argument, 0, 'e'},
    {"exit-codes",                   no_argument,       0, 'E'},    /* the short form is not public */
    {"help",                         no_argument,       0, 'h'},
    {"ignore-card-errors",           required_argument, 0, 'z'},    /* the short form is not public */
    {"ignore-midi-errors",           required_argument, 0, 'Z'},    /* the short form is not public */
    {"initialize-state-from-device", required_argument, 0, 'i'},
    {"license",                      no_argument,       0, 'R'},
    {"line12-max-db",                required_argument, 0, 'L'},
    {"line12-min-db",                required_argument, 0, 'l'},
    {"line12-switch",                required_argument, 0, 'k'},
    {"line12-volume",                required_argument, 0, 'K'},
    {"list-cards",                   no_argument,       0, 'X'},    /* the short form is not public */
    {"list-device-ids",              no_argument,       0, 'Y'},    /* the short form is not public */
    {"list-device-names",            no_argument,       0, 'W'},    /* the short form is not public */
    {"list-midi-devices",            no_argument,       0, 'Q'},    /* the short form is not public */
    {"midi-device",                  required_argument, 0, 'M'},
    {"no-line12",                    no_argument,       0, 'S'},    /* the short form is not public */
    {"no-lock-card",                 no_argument,       0, 'N'},    /* the short form is not public */
    {"no-phones34",                  no_argument,       0, 'T'},    /* the short form is not public */
    {"no-uninstall-on-exit",         no_argument,       0, 'U'},    /* the short form is not public */
    {"phones34-max-db",              required_argument, 0, 'P'},
    {"phones34-min-db",              required_argument, 0, 'p'},
    {"phones34-switch",              required_argument, 0, 'o'},
    {"phones34-volume",              required_argument, 0, 'O'},
    {"synchronize-state",            required_argument, 0, 's'},
    {"uninstall",                    no_argument,       0, 'u'},    /* the short form is not public */
    {"verbose",                      no_argument,       0, 'v'},
    {"version",                      no_argument,       0, 'V'},
    {0,                              0,                 0,  0 }
};

/* Apply the option with the given short form and value
 * (NULL if the option takes no value) to the configuration.
 * If the device ID is set, *pbDeviceIDWasSet is set to true.
 *
 * Return ERR_OK on success; otherwise, log an error
 * and return ERR_ERROR_INVALID_ARGUMENT. */
static int apply_option(
    int iOption,
    const char *szValue,
    int *pbDeviceIDWasSet
) {
    switch (iOption) {
        case 'a':
            if (BOOL_IS_FALSE(parse_integer_option(
                "--add-db-metadata", szValue, 10, BOOL_FALSE, &(gpConfiguration.bAddDBMetadata)
            ))) {
                return ERR_ERROR_INVALID_ARGUMENT;
            }
            break;
        case 'b':
            if (BOOL_IS_FALSE(parse_integer_option(
                "--bound-device-volume", szValue, 10, BOOL_FALSE, &(gpConfiguration.bBoundDeviceVolume)
            ))) {
                return ERR_ERROR_INVALID_ARGUMENT;
            }
            break;
        case 'C':
            if (BOOL_IS_FALSE(parse_integer_option(
                "--card-number", szValue, 10, BOOL_TRUE, &(gpConfiguration.iCardNumber)
            ))) {
                return ERR_ERROR_INVALID_ARGUMENT;
            }
            break;
        case 'd':
            if (BOOL_IS_FALSE(parse_fixed_size_string_option(
                "--device-name", szValue, DEVICE_NAME_MAX_LENGTH, gpConfiguration.szDeviceName
            ))) {
                return ERR_ERROR_INVALID_ARGUMENT;
            }
            break;
        case 'D':
            if (BOOL_IS_FALSE(parse_integer_option(
                "--device-id", szValue, 0, BOOL_TRUE, &(gpConfiguration.iDeviceID)
            ))) {
                return ERR_ERROR_INVALID_ARGUMENT;
            }
            *pbDeviceIDWasSet = BOOL_TRUE;
            break;
        case 'e':
            if (BOOL_IS_FALSE(parse_integer_option(
                "--enforce-alsa-volume", szValue, 10, BOOL_FALSE, &(gpConfiguration.bEnforceALSAVolume)
            ))) {
                return ERR_ERROR_INVALID_ARGUMENT;
            }
            break;
        case 'E':
            gpConfiguration.bPrintExitCodes = BOOL_TRUE;
            break;
        case 'h':
            gpConfiguration.bPrintUsage = BOOL_TRUE;
            break;
        case 'i':
            if (BOOL_IS_FALSE(parse_integer_option(
                "--initialize-state-from-device", szValue, 10, BOOL_FALSE, &(gpConfiguration.bInitializeStateFromDevice)
            ))) {
                return ERR_ERROR_INVALID_ARGUMENT;
            }
            break;
        case 'k':
            if (BOOL_IS_FALSE(parse_integer_option(
                "--line12-switch", szValue, 10, BOOL_FALSE, &(gpConfiguration.stLine12.bStartupSwitch)
            ))) {
                return ERR_ERROR_INVALID_ARGUMENT;
            }
            break;
        case 'K':
            if (BOOL_IS_FALSE(parse_integer_option(
                "--line12-volume", szValue, 10, BOOL_FALSE, &(gpConfiguration.stLine12.iStartupVolume)
            ))) {
                return ERR_ERROR_INVALID_ARGUMENT;
            }
            break;
        case 'l':
            if (BOOL_IS_FALSE(parse_double_option(
                "--line12-min-db", szValue, &(gpConfiguration.stLine12.dMinDB)
            ))) {
                return ERR_ERROR_INVALID_ARGUMENT;
            }
            break;
        case 'L':
            if (BOOL_IS_FALSE(parse_double_option(
                "--line12-max-db", szValue, &(gpConfiguration.stLine12.dMaxDB)
            ))) {
                return ERR_ERROR_INVALID_ARGUMENT;
            }
            break;
        case 'M':
            if (BOOL_IS_FALSE(parse_fixed_size_string_option(
                "--midi-device", szValue, MIDI_DEVICE_MAX_LENGTH, gpConfiguration.szMIDIDevice
            ))) {
                return ERR_ERROR_INVALID_ARGUMENT;
            }
            break;
        case 'N':
            gpConfiguration.bLockCard = BOOL_FALSE;
            break;
        case 'o':
            if (BOOL_IS_FALSE(parse_integer_option(
                "--phones34-switch", szValue, 10, BOOL_FALSE, &(gpConfiguration.stPhones34.bStartupSwitch)
            ))) {
                return ERR_ERROR_INVALID_ARGUMENT;
            }
            break;
        case 'O':
            if (BOOL_IS_FALSE(parse_integer_option(
                "--phones34-volume", szValue, 10, BOOL_FALSE, &(gpConfiguration.stPhones34.iStartupVolume)
            ))) {
                return ERR_ERROR_INVALID_ARGUMENT;
            }
            break;
        case 'p':
            if (BOOL_IS_FALSE(parse_double_option(
                "--phones34-min-db", szValue, &(gpConfiguration.stPhones34.dMinDB)
            ))) {
                return ERR_ERROR_INVALID_ARGUMENT;
            }
            break;
        case 'P':
            if (BOOL_IS_FALSE(parse_double_option(
                "--phones34-max-db", szValue, &(gpConfiguration.stPhones34.dMaxDB)
            ))) {
                return ERR_ERROR_INVALID_ARGUMENT;
            }
            break;
        case 'Q':
            gpConfiguration.bListMIDIDevices = BOOL_TRUE;
            break;
        case 'R':
            gpConfiguration.bPrintLicense = BOOL_TRUE;
            break;
        case 's':
            if (BOOL_IS_FALSE(parse_integer_option(
                "--synchronize-state", szValue, 10, BOOL_FALSE, &(gpConfiguration.bSynchronizeState)
            ))) {
                return ERR_ERROR_INVALID_ARGUMENT;
            }
            break;
        case 'S':
            gpConfiguration.stLine12.bControl = BOOL_FALSE;
            break;
        case 'T':
            gpConfiguration.stPhones34.bControl = BOOL_FALSE;
            break;
        case 'u':
            gpConfiguration.bUninstall = BOOL_TRUE;
            break;
        case 'U':
            gpConfiguration.bUninstallOnExit = BOOL_FALSE;
            break;
        case 'v':
            set_verbose_log(BOOL_TRUE);
            break;
        case 'V':
            gpConfiguration.bPrintVersion = BOOL_TRUE;
            break;
        case 'W':
            gpConfiguration.bListDeviceNames = BOOL_TRUE;
            break;
        case 'X':
            gpConfiguration.bListCards = BOOL_TRUE;
            break;
        case 'Y':
            gpConfiguration.bListDeviceIDs = BOOL_TRUE;
            break;
        case 'z':
            if (BOOL_IS_FALSE(parse_integer_option(
                "--ignore-card-errors", szValue, 10, BOOL_FALSE, &(gpConfiguration.bIgnoreCardErrors)
            ))) {
                return ERR_ERROR_INVALID_ARGUMENT;
            }
            break;
        case 'Z':
            if (BOOL_IS_FALSE(parse_integer_option(
                "--ignore-midi-errors", szValue, 10, BOOL_FALSE, &(gpConfiguration.bIgnoreMIDIErrors)
            ))) {
                return ERR_ERROR_INVALID_ARGUMENT;
            }
            break;
        case 'c':
            /* the configuration file is loaded by parse_args() */
            break;
        default:
            return ERR_ERROR_INVALID_ARGUMENT;
    } /* end switch iOption */

    return ERR_OK;
}

/* Apply one option read from a configuration file:
 * see apply_option(), pContext being its pbDeviceIDWasSet. */
static int apply_configuration_file_option(
    int iOption,
    const char *szValue,
    void *pContext
) {
    return apply_option(iOption, szValue, (int *)pContext);
}

/* Parse the command line arguments, storing them in the configuration.
 *
 * If a configuration file is specified, its options are applied first,
 * and those specified on the command line are applied on top of them,
 * wherever the option of the configuration file is in the command line. */
static int parse_args(int argc, char *argv[]) {
    /* the options specified on the command line, in order:
     * there cannot be more of them than arguments */
    int piOptions[argc];
    const char *pszValues[argc];
    size_t cOptions = 0;
    const char *szConfigurationFile = NULL;
    int opt = 0;
    int bDeviceIDWasSet = BOOL_FALSE;
    int iRet = ERR_OK;

    /* Collect the options, without applying them yet */
    while (
        (opt = getopt_long(
            argc,
            argv,
            SHORT_OPTIONS,
            gpLongOptions,
            NULL
        )) != -1
    ) {
        if (opt == '?') {
            /* unknown option or missing value: already reported */
            return ERR_ERROR_INVALID_ARGUMENT;
        }
        if (opt == 'c') {
            /* if specified more than once, the last one is used */
            szConfigurationFile = optarg;
        }
        piOptions[cOptions] = opt;
        pszValues[cOptions] = optarg;
        cOptions += 1;
    } /* end while opt */

    /* Apply the options of the configuration file, if any,
     * and then those of the command line on top of them */
    if (szConfigurationFile != NULL) {
        iRet = load_configuration_file(
            szConfigurationFile,
            gpLongOptions,
            SHORT_OPTIONS_NOT_IN_CONFIGURATION_FILE,
            SHORT_OPTIONS_BOOLEAN,
            apply_configuration_file_option,
            &bDeviceIDWasSet
        );
        if (ERR_CODE_IS_ERROR(iRet)) {
            return iRet;
        }
    }
    for (size_t i = 0; i < cOptions; i++) {
        iRet = apply_option(piOptions[i], pszValues[i], &bDeviceIDWasSet);
        if (ERR_CODE_IS_ERROR(iRet)) {
            return iRet;
        }
    }
    if (szConfigurationFile != NULL) {
        log_verbose("Loaded configuration file '%s'", szConfigurationFile);
    }

    /* This program takes no positional arguments */
    if (optind < argc) {
        log_error("Unexpected argument: '%s'", argv[optind]);
        return ERR_ERROR_INVALID_ARGUMENT;
    }

    if (
        (BOOL_IS_FALSE(validate_no_output_options())) ||
        (BOOL_IS_FALSE(validate_device_name())) ||
        (BOOL_IS_FALSE(validate_device_id(bDeviceIDWasSet))) ||
        (BOOL_IS_FALSE(validate_midi_device())) ||
        (BOOL_IS_FALSE(validate_boolean_options())) ||
        (BOOL_IS_FALSE(validate_min_max_db_values())) ||
        (BOOL_IS_FALSE(validate_initial_raw_volume_values())) ||
        (BOOL_IS_FALSE(validate_initial_switch_values()))
    ) {
        return ERR_ERROR_INVALID_ARGUMENT;
    }

    return ERR_OK;
}


/* *************************************************************************
 * CLI Main
 * ************************************************************************* */

/* Return the exit code of the service corresponding to the given
 * error code, or iDefaultExitCode if the error code has no specific one. */
static int get_exit_code_for_error(int iErrorCode, int iDefaultExitCode) {
    switch (iErrorCode) {
        case ERR_ERROR_CARD_EVENT_POLL:
            return EXIT_ERROR_CARD_EVENT_POLL;
        case ERR_ERROR_CARD_DISCONNECTED_AT_STARTUP:
            return EXIT_ERROR_CARD_DISCONNECTED_AT_STARTUP;
        case ERR_ERROR_CARD_DISCONNECTED_IN_MONITOR_LOOP:
            return EXIT_ERROR_CARD_DISCONNECTED_IN_MONITOR_LOOP;
        case ERR_ERROR_CONTROL_REMOVED:
            return EXIT_ERROR_CONTROL_REMOVED;
        case ERR_ERROR_MIDI_EVENT_POLL:
            return EXIT_ERROR_MIDI_EVENT_POLL;
        case ERR_ERROR_MIDI_DEVICE_DISCONNECTED_AT_STARTUP:
            return EXIT_ERROR_MIDI_DEVICE_DISCONNECTED_AT_STARTUP;
        case ERR_ERROR_MIDI_DEVICE_DISCONNECTED_IN_MONITOR_LOOP:
            return EXIT_ERROR_MIDI_DEVICE_DISCONNECTED_IN_MONITOR_LOOP;
        case ERR_ERROR_EVENT_WAIT:
            return EXIT_ERROR_EVENT_WAIT;
        default:
            return iDefaultExitCode;
    }
}

int main(int argc, char *argv[]) {
    int iRet = ERR_OK;
    int iExitCode = EXIT_OK;
    snd_ctl_t *ctl = NULL;
    snd_rawmidi_t *midi = NULL;
    __attribute__((format(printf, 1, 2))) \
        void (*pfLogFunction)(const char *msg, ...) = NULL;
    OutputControl stLine12;
    OutputControl stPhones34;
    DeviceStateReader stDeviceStateReader;

    /* Note that the OutputControl objects are allocated on the stack */
    OutputControl *pOutputControls[] = {
        &stLine12,
        &stPhones34
    };
    OutputParameters *pOutputParameters[] = {
        &(gpConfiguration.stLine12),
        &(gpConfiguration.stPhones34)
    };
    size_t cOutputControls = (
        sizeof(pOutputControls) / sizeof(pOutputControls[0])
    );

    /* Names of all the user-defined control elements of the service */
    const char *const pszUDCENames[] = {
        gpConfiguration.stLine12.szUDCEVolumeName,
        gpConfiguration.stLine12.szUDCESwitchName,
        gpConfiguration.stPhones34.szUDCEVolumeName,
        gpConfiguration.stPhones34.szUDCESwitchName
    };
    size_t cUDCENames = sizeof(pszUDCENames) / sizeof(pszUDCENames[0]);

    for (size_t i = 0; i < cOutputControls; i++) {
        memset(pOutputControls[i], 0, sizeof(*(pOutputControls[i])));
    }

    /* The device state reader is allocated on the stack too:
     * its MIDI input is closed until it is opened below, if needed */
    memset(&stDeviceStateReader, 0, sizeof(stDeviceStateReader));

    /* Set the default verbosity of the log */
    set_verbose_log(DEFAULT_VERBOSE_LOG);

    /* Parse command line arguments */
    iRet = parse_args(argc, argv);
    if (ERR_CODE_IS_ERROR(iRet)) {
        log_error("Invalid or excess command line arguments");
        print_usage(argv[0], stderr);
        iExitCode = EXIT_ERROR_INVALID_ARGUMENTS;
        goto cleanup;
    }

    /* Print the usage and exit */
    if (BOOL_IS_TRUE(gpConfiguration.bPrintUsage)) {
        set_verbose_log(BOOL_FALSE);
        print_usage(argv[0], stdout);
        iExitCode = EXIT_OK;
        goto cleanup;
    }

    /* Print the version and exit */
    if (BOOL_IS_TRUE(gpConfiguration.bPrintVersion)) {
        set_verbose_log(BOOL_FALSE);
        print_version(argv[0]);
        iExitCode = EXIT_OK;
        goto cleanup;
    }

    /* Print the exit codes and exit */
    if (BOOL_IS_TRUE(gpConfiguration.bPrintExitCodes)) {
        set_verbose_log(BOOL_FALSE);
        print_exit_codes();
        iExitCode = EXIT_OK;
        goto cleanup;
    }

    /* Print the license and exit */
    if (BOOL_IS_TRUE(gpConfiguration.bPrintLicense)) {
        set_verbose_log(BOOL_FALSE);
        print_license();
        iExitCode = EXIT_OK;
        goto cleanup;
    }

    /* Print the list of cards and exit */
    if (BOOL_IS_TRUE(gpConfiguration.bListCards)) {
        set_verbose_log(BOOL_FALSE);
        print_cards();
        iExitCode = EXIT_OK;
        goto cleanup;
    }

    /* Print the list of device IDs and exit */
    if (BOOL_IS_TRUE(gpConfiguration.bListDeviceIDs)) {
        set_verbose_log(BOOL_FALSE);
        print_device_ids();
        iExitCode = EXIT_OK;
        goto cleanup;
    }

    /* Print the list of device names and exit */
    if (BOOL_IS_TRUE(gpConfiguration.bListDeviceNames)) {
        set_verbose_log(BOOL_FALSE);
        print_device_names();
        iExitCode = EXIT_OK;
        goto cleanup;
    }

    /* Print the list of MIDI devices */
    if (BOOL_IS_TRUE(gpConfiguration.bListMIDIDevices)) {
        set_verbose_log(BOOL_FALSE);
        print_midi_devices();
        iExitCode = EXIT_OK;
        goto cleanup;
    }

    /* Set up the handlers of the termination signals */
    install_termination_signal_handlers();

    /* Ensure that the device ID and card number are set,
     * possibly autodetecting them if not set by the user. */
    iRet = ensure_device_id_and_card_number(
        &gpConfiguration.iDeviceID,
        &gpConfiguration.iCardNumber,
        gpConfiguration.szDeviceName
    );
    if (ERR_CODE_IS_ERROR(iRet)) {
        iExitCode = EXIT_ERROR_CANNOT_FIND_CARD;
        goto cleanup;
    }
    log_info("Using device ID '0x%02X'", gpConfiguration.iDeviceID);
    log_info("Using ALSA card '%d'", gpConfiguration.iCardNumber);

    /* Set the card hw string from the card number */
    set_card_hw_string(
        gpConfiguration.szCardHw,
        gpConfiguration.iCardNumber
    );

    /* Open card */
    iRet = snd_ctl_open(&ctl, gpConfiguration.szCardHw, 0);
    if (ERR_ALSA_CODE_IS_ERROR(iRet) || (ctl == NULL)) {
        log_error(
            "Cannot open ALSA card '%s': %s",
            gpConfiguration.szCardHw,
            snd_strerror(iRet)
        );
        iExitCode = EXIT_ERROR_CANNOT_OPEN_CARD;
        goto cleanup;
    }
    log_verbose("Opened ALSA card '%s'", gpConfiguration.szCardHw);

    /* Allow only one instance per card,
     * both in normal mode and in uninstall mode,
     * unless the user disabled the lock with --no-lock-card */
    if (BOOL_IS_TRUE(gpConfiguration.bLockCard)) {
        iRet = lock_card(ctl);
    } else {
        log_info("Skip locking the ALSA card");
        iRet = ERR_OK;
    }
    if (ERR_CODE_IS_ERROR(iRet)) {
        log_error(
            "Another instance is already running on ALSA card '%d'",
            gpConfiguration.iCardNumber
        );
        /* close the card here, so that the clean-up below
         * does not remove the controls of the running instance */
        snd_ctl_close(ctl);
        ctl = NULL;
        iExitCode = EXIT_ERROR_ALREADY_RUNNING;
        goto cleanup;
    }

    if (BOOL_IS_TRUE(gpConfiguration.bUninstall)) {
        /* Uninstall mode: go to the service clean-up immediately */
        log_verbose("Uninstall mode: exit immediately");
        iExitCode = EXIT_OK;
        goto cleanup;
    }

    /* Normal mode: ensure no user-defined control elements are defined,
     * ignoring any errors that might occur trying to remove them,
     * for example because no such user-defined control elements
     * survived a previous execution of the service. */
    uninstall_all_alsa_udce_s(ctl, pszUDCENames, cUDCENames);

    /* Ensure that the MIDI device is set,
     * possibly autodetecting it if not set by the user. */
    iRet = ensure_midi_device(
        gpConfiguration.szMIDIDevice,
        gpConfiguration.iCardNumber
    );
    if (ERR_CODE_IS_ERROR(iRet)) {
        log_error(
            "Cannot find a valid MIDI device for ALSA card number '%d'",
            gpConfiguration.iCardNumber
        );
        iExitCode = EXIT_ERROR_CANNOT_FIND_MIDI_DEVICE;
        goto cleanup;
    }
    log_info("Using MIDI device '%s'", gpConfiguration.szMIDIDevice);

    /* Open the MIDI device with flag 0 (default, blocking) */
    iRet = snd_rawmidi_open(NULL, &midi, gpConfiguration.szMIDIDevice, 0);
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_error(
            "Cannot open MIDI device '%s': %s",
            gpConfiguration.szMIDIDevice,
            snd_strerror(iRet)
        );
        iExitCode = EXIT_ERROR_CANNOT_OPEN_MIDI_DEVICE;
        goto cleanup;
    }

    /* Read the state of the device, if requested: open the MIDI device
     * a second time, for reading only, and get the initial state from it.
     *
     * NOTE: this is done before creating the control elements,
     *       so that they are created with their final values. */
    if (
        BOOL_IS_TRUE(gpConfiguration.bInitializeStateFromDevice) ||
        BOOL_IS_TRUE(gpConfiguration.bSynchronizeState)
    ) {
        init_device_state_reader(
            &stDeviceStateReader,
            (unsigned char)gpConfiguration.iDeviceID
        );
        iRet = open_device_state_reader(
            &stDeviceStateReader,
            gpConfiguration.szMIDIDevice
        );
        if (ERR_CODE_IS_ERROR(iRet)) {
            iExitCode = EXIT_ERROR_CANNOT_OPEN_MIDI_DEVICE;
            goto cleanup;
        }

        iRet = discard_stale_device_messages(&stDeviceStateReader);
        if (
            ERR_CODE_IS_OK(iRet) &&
            BOOL_IS_TRUE(is_service_running()) &&
            BOOL_IS_TRUE(gpConfiguration.bInitializeStateFromDevice)
        ) {
            /* wait for the state of the controlled outputs only */
            unsigned char pchRMEOutputs[
                sizeof(pOutputParameters) / sizeof(pOutputParameters[0])
            ];
            size_t cRMEOutputs = 0;
            for (size_t i = 0; i < cOutputControls; i++) {
                if (BOOL_IS_TRUE(pOutputParameters[i]->bControl)) {
                    pchRMEOutputs[cRMEOutputs] = pOutputParameters[i]->chRMEOutput;
                    cRMEOutputs += 1;
                }
            }
            iRet = get_initial_state_from_device(
                midi,
                &stDeviceStateReader,
                pchRMEOutputs,
                cRMEOutputs
            );
        }
        if (ERR_CODE_IS_ERROR(iRet)) {
            iExitCode = get_exit_code_for_error(iRet, EXIT_ERROR_GENERIC);
            goto cleanup;
        }
        if (BOOL_IS_FALSE(is_service_running())) {
            /* a termination signal arrived while reading the device:
             * exit without sending anything to it */
            log_info("Terminated while reading the state of the device");
            iExitCode = EXIT_OK;
            goto cleanup;
        }

        if (BOOL_IS_FALSE(gpConfiguration.bSynchronizeState)) {
            /* the MIDI input is no longer needed: close it;
             * the state read from the device stays valid */
            close_device_state_reader(&stDeviceStateReader);
        }
    }

    /* Initialize output controls */
    for (size_t i = 0; i < cOutputControls; i++) {
        iRet = init_output_control(
            ctl,
            gpConfiguration.iDeviceID,
            pOutputParameters[i],
            BOOL_IS_TRUE(gpConfiguration.bInitializeStateFromDevice)
                ? get_device_output_state(
                    &stDeviceStateReader,
                    pOutputParameters[i]->chRMEOutput
                )
                : NULL,
            gpConfiguration.bAddDBMetadata,
            gpConfiguration.bBoundDeviceVolume,
            gpConfiguration.bEnforceALSAVolume,
            pOutputControls[i]
        );
        if (ERR_CODE_IS_ERROR(iRet)) {
            iExitCode = get_exit_code_for_error(
                iRet,
                EXIT_ERROR_CANNOT_ADD_CONTROL
            );
            goto cleanup;
        }
    }

    /* Run the monitoring loop */
    log_info(
        "Start control loop for device ID '0x%02X' "
        "on MIDI device '%s' of ALSA card number '%d'",
        gpConfiguration.iDeviceID,
        gpConfiguration.szMIDIDevice,
        gpConfiguration.iCardNumber
    );
    iRet = monitor_loop(
        ctl,
        midi,
        BOOL_IS_TRUE(gpConfiguration.bSynchronizeState) ? &stDeviceStateReader : NULL,
        pOutputControls,
        cOutputControls,
        gpConfiguration.bIgnoreCardErrors,
        gpConfiguration.bIgnoreMIDIErrors
    );
    log_info("Control loop exited with return code '%d'", iRet);
    if (ERR_CODE_IS_ERROR(iRet)) {
        iExitCode = get_exit_code_for_error(
            iRet,
            EXIT_ERROR_GENERIC_IN_MONITOR_LOOP
        );
        goto cleanup;
    }

    /* Service exited successfully */
    iExitCode = EXIT_OK;

cleanup:
    log_verbose("Cleaning service up ...");

    /* Uninstall user-defined control elements */
    if (
        BOOL_IS_FALSE(gpConfiguration.bUninstall) &&
        BOOL_IS_FALSE(gpConfiguration.bUninstallOnExit)
    ) {
        /* Normal mode, but no uninstall on exit was selected */
        log_info(
            "Skip uninstalling user-defined control elements on exit"
        );
    } else {
        /* Uninstall mode, or normal mode with uninstall on exit,
         * ignoring any errors */
        if (ctl != NULL) {
            uninstall_all_alsa_udce_s(ctl, pszUDCENames, cUDCENames);
            if (BOOL_IS_TRUE(gpConfiguration.bUninstall)) {
                /* in uninstall mode, print a log message at INFO level */
                pfLogFunction = log_info;
            } else {
                pfLogFunction = log_verbose;

            }
            pfLogFunction(
                "ALSA card '%d' no longer has user-defined control elements",
                gpConfiguration.iCardNumber
            );
        }
    }

    /* Close objects */
    for (size_t i = 0; i < cOutputControls; i++) {
        free_output_control(pOutputControls[i]);
    }
    close_device_state_reader(&stDeviceStateReader);
    if (midi) {
        snd_rawmidi_close(midi);
        log_verbose("Closed raw MIDI object");
    }
    if (ctl) {
        snd_ctl_close(ctl);
        log_verbose("Closed ALSA sound object");
    }

    log_verbose("Cleaning service up ... done");
    log_verbose("Cleaned service up");

    /* Log exit code and return it */
    log_verbose("Service exited with code '%d'", iExitCode);
    return iExitCode;
}
