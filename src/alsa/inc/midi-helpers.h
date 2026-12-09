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

#ifndef MIDI_HELPERS_H
#define MIDI_HELPERS_H

#include <alsa/asoundlib.h>                                 /* for snd_rawmidi_t */

/* Ensure that szMIDIDevice holds a valid MIDI device (e.g., "hw:0,0,0")
 * for the card with number iCardNumber.
 *
 * On input, szMIDIDevice is the MIDI device or MIDI_DEVICE_AUTODETECT:
 * in the latter case, it is replaced by the first MIDI device
 * of the card, if any. szMIDIDevice must be a buffer
 * of MIDI_DEVICE_MAX_LENGTH bytes.
 *
 * Return ERR_OK if a valid MIDI device is found, or an error otherwise. */
int ensure_midi_device(char *szMIDIDevice, int iCardNumber);

/* Print the list of MIDI devices as a table
 * with colums (MIDI Device, Card Name). */
void print_midi_devices(void);

/* Return the name of the given RME output, for logging purposes. */
const char *get_output_name(unsigned char chRMEOutput);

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
);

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
);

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
);

/* Send control value as volume to ADI-2 */
int send_volume(
    snd_rawmidi_t *midi,
    unsigned char chRMEDeviceID,
    unsigned char chRMEOutput,
    int iValue,
    double dVolumeMinDB,
    double dVolumeMaxDB
);

/* Send mute on/off command to ADI-2 via MIDI SysEx */
int send_mute(
    snd_rawmidi_t *midi,
    unsigned char chRMEDeviceID,
    unsigned char chRMEOutput,
    unsigned char chRMEValueMute
);

/* Send the "send all settings" request to ADI-2 via MIDI SysEx.
 *
 * The device answers with several MIDI SysEx messages carrying
 * all its parameters, including the volume and the mute state
 * of its outputs, in the same 3-byte containers used to set them. */
int send_request_all_settings(
    snd_rawmidi_t *midi,
    unsigned char chRMEDeviceID
);

#endif /* MIDI_HELPERS_H guard */
