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

#ifndef OUTPUT_CONTROL_H
#define OUTPUT_CONTROL_H

#include <alsa/asoundlib.h>     /* for snd_ctl*, snd_rawmidi_t */

#include "constants.h"          /* UDCE_NAME_MAX_LENGTH */

/* What the RME device last reported for one of its outputs */
typedef struct {
    double dVolumeDB;                                       /* volume, in dB */
    int bSwitch;                                            /* mute state, as a switch value: true (mute off) or false (mute on) */
    int bVolumeKnown;                                       /* true if the volume was reported at least once */
    int bSwitchKnown;                                       /* true if the mute state was reported at least once */
    int bVolumeChanged;                                     /* true if the volume was reported since the last sync */
    int bSwitchChanged;                                     /* true if the mute state was reported since the last sync */
    unsigned char chRMEOutput;                              /* RME output: RME_PARAM_LINE or RME_PARAM_PHONES */
} DeviceOutputState;

/* One controlled output of the RME device while the service runs:
 * its two ALSA user-defined control elements (volume and switch),
 * their current values, and what is still to be sent to the device */
typedef struct {
    snd_ctl_elem_id_t *pVolumeID;                           /* ID of the volume control element */
    snd_ctl_elem_id_t *pSwitchID;                           /* ID of the switch (mute) control element */
    char szUDCEVolumeName[UDCE_NAME_MAX_LENGTH];            /* name of the volume control element */
    char szUDCESwitchName[UDCE_NAME_MAX_LENGTH];            /* name of the switch (mute) control element */
    double dVolumeMaxDB;                                    /* volume, in dB, corresponding to VOL_MAX */
    double dVolumeMinDB;                                    /* volume, in dB, corresponding to VOL_MIN */
    int bBoundDeviceVolume;                                 /* true to bound the volume of the device to [dVolumeMinDB, dVolumeMaxDB] */
    int bDeviceVolumeOutOfRange;                            /* true if the device last reported a volume outside [dVolumeMinDB, dVolumeMaxDB] */
    int bEnforceALSAVolume;                                 /* true to enforce the exact ALSA volume on the device */
    int bInitialized;                                       /* true if the control elements have been created */
    int bSwitch;                                            /* current switch value: true (mute off) or false (mute on) */
    int bSwitchLast;                                        /* value of bSwitch when the last change was applied */
    int bSwitchPending;                                     /* true if bSwitch is not on the device yet */
    int bVolumePending;                                     /* true if iVolume is not on the device yet */
    int iVolume;                                            /* current volume value, in [VOL_MIN, VOL_MAX] */
    int iVolumeLast;                                        /* value of iVolume when the last change was applied */
    unsigned char chRMEDeviceID;                            /* RME device ID */
    unsigned char chRMEOutput;                              /* RME output: RME_PARAM_LINE or RME_PARAM_PHONES */
} OutputControl;

/* Configuration of one output of the RME device, from the command line:
 * whether it is controlled, its dB range, and its startup values */
typedef struct {
    char szUDCEVolumeName[UDCE_NAME_MAX_LENGTH];            /* name of the volume control element */
    char szUDCESwitchName[UDCE_NAME_MAX_LENGTH];            /* name of the switch (mute) control element */
    double dMinDB;                                          /* volume, in dB, corresponding to VOL_MIN */
    double dMaxDB;                                          /* volume, in dB, corresponding to VOL_MAX */
    int bControl;                                           /* true if the control elements of the output must be created */
    int iStartupVolume;                                     /* initial volume value, in [VOL_MIN, VOL_MAX] */
    int bStartupSwitch;                                     /* initial switch value: true (mute off) or false (mute on) */
    unsigned char chRMEOutput;                              /* RME output: RME_PARAM_LINE or RME_PARAM_PHONES */
} OutputParameters;

/* Send to the MIDI device the part of the state (mute, volume)
 * of the given output control that is not on the device yet,
 * as tracked by its bSwitchPending and bVolumePending flags.
 *
 * The mute state is sent if it is pending.
 * The volume is sent if it is pending and the output is not muted:
 * the volume of a muted output stays pending until the output is unmuted.
 *
 * NOTE: this is the only function sending the mute state and the volume
 *       to the MIDI device. The errors from the send_() functions
 *       are ignored, but a value that could not be sent stays pending. */
void apply_pending_state(
    snd_rawmidi_t *midi,
    OutputControl *pOutputControl
);

/* Apply to the MIDI device a change of the state (volume, mute)
 * made on the ALSA side: the mute state is always sent;
 * the volume is sent if the output is not muted, otherwise,
 * if it changed, it is sent when the output is unmuted.
 *
 * NOTE: this function must be called before save_volume_switch_values(),
 *       since it compares the volume with its last value. */
void apply_state(
    snd_rawmidi_t *midi,
    OutputControl *pOutputControl
);

/* Return true if the volume or the switch value of the given
 * output control differs from its last value, see
 * save_volume_switch_values(), and false otherwise. */
int control_has_new_state(OutputControl *pOutputControl);

/* Free the IDs of the control elements of the given output control,
 * which is not initialized anymore afterwards.
 * Nothing is done if it is NULL or not initialized. */
void free_output_control(OutputControl *pOutputControl);

/* Initialize the given output control and create its control elements.
 *
 * If pDeviceOutputState is NULL, the initial volume and mute state
 * are the startup values in pOutputParameters, to be sent to the device.
 * Otherwise, they are the values that the device reported, which are
 * not sent to the device (unless the volume must be resent, see
 * is_volume_resend_needed()); a value that the device did not report
 * falls back to its startup value, to be sent to the device.
 *
 * If bAddDBMetadata is true, the dB metadata is added
 * to the volume control element.
 *
 * bBoundDeviceVolume and bEnforceALSAVolume are stored
 * in the output control: they tell whether a volume read
 * from the device must be resent, see is_volume_resend_needed(). */
int init_output_control(
    snd_ctl_t *ctl,
    unsigned char chRMEDeviceID,
    OutputParameters *pOutputParameters,
    const DeviceOutputState *pDeviceOutputState,
    int bAddDBMetadata,
    int bBoundDeviceVolume,
    int bEnforceALSAVolume,
    OutputControl *pOutputControl
);

/* Check if an event is generated by the given output control */
int is_event_from_output_control(
    snd_ctl_event_t *event,
    OutputControl *pOutputControl
);

/* Save the current volume and switch values of the given output control
 * as its last values, see control_has_new_state(). */
void save_volume_switch_values(OutputControl *pOutputControl);

/* Reflect in the given output control, and in its control elements,
 * the volume and/or the mute state that the device reported
 * since the last call, as held by pDeviceOutputState.
 *
 * The volume is compared at the 0.1 dB resolution of the device:
 * if the device is where the volume value of the control would put it,
 * nothing changes, so that a repeated report does not move the control
 * even when several volume values correspond to the same dB value.
 * Otherwise, the control takes the volume value nearest to
 * the reported dB value (VOL_MIN or VOL_MAX if it is out of range).
 *
 * The values of the output control are changed only after
 * the control elements have been written, and together with
 * their last values, so that the ALSA event caused by the write
 * is not taken for a change to be sent to the device.
 *
 * What was read is not sent back to the device (unless the volume
 * must be resent, see is_volume_resend_needed()), but a value
 * of the control that was still to be sent is sent now, if it can be:
 * for instance, the volume changed in ALSA while the output was muted,
 * when the device reports that the output was unmuted. */
void sync_output_control_from_device(
    snd_ctl_t *ctl,
    snd_rawmidi_t *midi,
    OutputControl *pOutputControl,
    DeviceOutputState *pDeviceOutputState
);

#endif /* OUTPUT_CONTROL_H guard */
