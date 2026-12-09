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

#ifndef MONITOR_LOOP_H
#define MONITOR_LOOP_H

#include <alsa/asoundlib.h>                     /* for snd_ctl_t, snd_rawmidi_t */
#include <stddef.h>                             /* for size_t */

#include "device-state.h"                       /* for DeviceStateReader */
#include "output-control.h"                     /* for OutputControl */

/* Constants used in the monitor loop */
#define IGNORED_ERROR_RETRY_DELAY_MS    1000    /* Time, in ms, the monitor loop waits after an ignored error before trying again */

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
int monitor_loop(
    snd_ctl_t *ctl,
    snd_rawmidi_t *midi,
    DeviceStateReader *pReader,
    OutputControl *pOutputControls[],
    size_t cOutputControls,
    int bIgnoreCardErrors,
    int bIgnoreMIDIErrors
);

#endif /* MONITOR_LOOP_H guard */
