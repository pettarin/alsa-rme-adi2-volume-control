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

#ifndef DEVICE_STATE_H
#define DEVICE_STATE_H

#include <alsa/asoundlib.h>                                             /* for snd_rawmidi_t */
#include <stddef.h>                                                     /* for size_t */

#include "rme-adi2.h"                                                   /* for RME_SYSEX_MAX_LENGTH */

/* Constants used to read the state of the RME device */
#define DISCARD_STALE_INPUT_QUIET_MS    50                              /* The MIDI input is clean after being silent for this time, in ms */
#define DISCARD_STALE_INPUT_TIMEOUT_MS  500                             /* Max time, in ms, spent discarding what was queued on the MIDI input */
#define GET_INITIAL_STATE_TIMEOUT_MS    2000                            /* Max time, in ms, to wait for the device to report its initial state */
#define MIDI_READ_BUFFER_LENGTH         256                             /* Length, in bytes, of the buffer used to read from the MIDI device */
#define SYSEX_MESSAGE_MAX_LENGTH        (RME_SYSEX_MAX_LENGTH + 2)      /* Length, in bytes, of the buffer holding one SysEx message sent by the device */

/* What the RME device last reported for one of its outputs */
typedef struct {
    double dVolumeDB;                                                   /* volume, in dB */
    int bSwitch;                                                        /* mute state, as a switch value: true (mute off) or false (mute on) */
    int bVolumeKnown;                                                   /* true if the volume was reported at least once */
    int bSwitchKnown;                                                   /* true if the mute state was reported at least once */
    int bVolumeChanged;                                                 /* true if the volume was reported since the last sync */
    int bSwitchChanged;                                                 /* true if the mute state was reported since the last sync */
    unsigned char chRMEOutput;                                          /* RME output: RME_PARAM_LINE or RME_PARAM_PHONES */
} DeviceOutputState;

/* Reader of the state of the RME device: the MIDI input,
 * the MIDI SysEx message being assembled from the bytes read from it,
 * and the state reported so far for each output */
typedef struct {
    snd_rawmidi_t *midi;                                                /* MIDI input, non-blocking; NULL when closed */
    DeviceOutputState stLine12;                                         /* state reported for line output 1/2 */
    DeviceOutputState stPhones34;                                       /* state reported for phones output 3/4 */
    size_t cbMessage;                                                   /* number of bytes in pchMessage */
    int bInMessage;                                                     /* true between a SysEx start byte and its end byte */
    unsigned char chRMEDeviceID;                                        /* RME device ID */
    unsigned char pchMessage[SYSEX_MESSAGE_MAX_LENGTH];                 /* SysEx message being assembled */
} DeviceStateReader;

/* Close the MIDI input of the given device state reader, if open.
 * The state reported so far for each output is not modified. */
void close_device_state_reader(DeviceStateReader *pReader);

/* Discard what the device queued for the MIDI input before it was opened.
 *
 * Once it has received a valid message, the device keeps sending
 * its status and the changes of its parameters, even when nobody
 * is reading them; what it queued in the meantime is delivered
 * as soon as the MIDI input is read for the first time.
 * These messages are stale: a volume they carry might no longer be
 * the volume of the device. They are dropped by reading the MIDI input
 * until it stays silent for DISCARD_STALE_INPUT_QUIET_MS
 * (the device sends its status once per second),
 * for at most DISCARD_STALE_INPUT_TIMEOUT_MS.
 *
 * Return ERR_OK if the MIDI input was drained or a termination signal
 * arrived (the caller must test is_service_running()),
 * or an error otherwise. */
int discard_stale_device_messages(DeviceStateReader *pReader);

/* Return the state of the given RME output held by the reader,
 * or NULL if chRMEOutput is not one of the outputs. */
DeviceOutputState *get_device_output_state(
    DeviceStateReader *pReader,
    unsigned char chRMEOutput
);

/* Get the initial state (volume, mute) of the cRMEOutputs outputs
 * in pchRMEOutputs (each RME_PARAM_LINE or RME_PARAM_PHONES)
 * from the ADI-2 device: request all its settings and wait
 * until it has reported the volume and the mute state of each
 * of those outputs, for at most GET_INITIAL_STATE_TIMEOUT_MS.
 *
 * The values reported are held by the reader, whose bVolumeKnown
 * and bSwitchKnown flags tell which values were actually received.
 *
 * Return ERR_OK if the wait ended, even if some values are missing,
 * or if a termination signal arrived (the caller must test
 * is_service_running()); return an error otherwise. */
int get_initial_state_from_device(
    snd_rawmidi_t *midi,
    DeviceStateReader *pReader,
    const unsigned char *pchRMEOutputs,
    size_t cRMEOutputs
);

/* Initialize the given device state reader for the device
 * with the given ID: the MIDI input is closed, no message is
 * being assembled, and nothing is known about the outputs. */
void init_device_state_reader(
    DeviceStateReader *pReader,
    unsigned char chRMEDeviceID
);

/* Open the MIDI input of the given MIDI device.
 *
 * Return ERR_OK on success, or an error otherwise,
 * for instance if the MIDI input is in use by another process. */
int open_device_state_reader(
    DeviceStateReader *pReader,
    const char *szMIDIDevice
);

/* Read all the bytes available on the MIDI input, without waiting,
 * updating the state of the outputs held by the reader
 * with the volume and mute state reported by the device.
 *
 * bAtStartup tells whether the function is called at startup (true)
 * or from the monitor loop (false).
 *
 * Return ERR_OK if no error occurred, or an error otherwise,
 * see read_device_midi_bytes(). */
int read_device_state(DeviceStateReader *pReader, int bAtStartup);

#endif /* DEVICE_STATE_H guard */
