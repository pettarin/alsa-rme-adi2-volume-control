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

#ifndef RME_ADI2_H
#define RME_ADI2_H

/* From https://forum.rme-audio.de/viewtopic.php?pid=254806#p254806 :
 *
 * [After the introduction of the EX models in 2026]
 * The Device IDs are unchanged:
 *
 * 0x71    ADI-2 DAC FS
 * 0x72    ADI-2 Pro series (AE, EX, FS, FS BE)
 * 0x73    ADI-2/4 Pro series (EX, SE)
 *
 * The Pro is identical in functionality.
 * The 2/4 Pro EX has digital input gain and RIAA-off option, plus input impedance choice.
 * To know if SE or EX is connected the 'device revision' is used (status message byte 6).
 * Updated MIDI tables will be published as soon as the 2/4 Pro EX is available.
 *
 */

/* RME device IDs */
#define RME_DEVICE_FAMILY_ADI2_DAC          0x71
#define RME_DEVICE_ADI2_DAC_FS              0x71

#define RME_DEVICE_FAMILY_ADI2_PRO          0x72
#define RME_DEVICE_ADI2_PRO_AE              0x72
#define RME_DEVICE_ADI2_PRO_EX              0x72
#define RME_DEVICE_ADI2_PRO_FS              0x72
#define RME_DEVICE_ADI2_PRO_FS_BE           0x72

#define RME_DEVICE_FAMILY_ADI24_PRO         0x73
#define RME_DEVICE_ADI24_PRO_EX             0x73
#define RME_DEVICE_ADI24_PRO_SE             0x73

/* RME device names, i.e., the names of the RME device families,
 * matched against the ALSA card names;
 * RME_DEVICE_NAME_AUTODETECT stands for any of them */
#define RME_DEVICE_NAME_MAX_LENGTH          128             /* Max length, in bytes, of an RME device name */
#define RME_DEVICE_NAME_AUTODETECT          "autodetect"
#define RME_DEVICE_NAME_ADI2_DAC            "ADI-2 DAC"
#define RME_DEVICE_NAME_ADI2_PRO            "ADI-2 Pro"
#define RME_DEVICE_NAME_ADI24_PRO           "ADI-2/4 Pro"

/* RME parameters are transferred in 3-byte containers,
 * both when set by the remote and when sent by the device:
 *
 * byte 1: bits 6..3: channel address (3 = line out, 9 = phones 3/4)
 *         bits 2..0: upper 3 bits of the parameter index
 * byte 2: bits 6..5: lower 2 bits of the parameter index
 *         bits 4..0: upper 5 bits of the value
 * byte 3: bits 6..0: lower 7 bits of the value
 *
 * The value is a 12-bit two's complement integer.
 *
 * The parameters of an output used here are the volume (index 12,
 * in units of 0.1 dB) and the mute (index 15, 0 = off, 1 = on):
 * their indexes share the upper 3 bits, hence they have the same byte 1
 * (RME_PARAM_LINE or RME_PARAM_PHONES), and they are told apart
 * by the bits 6..5 of byte 2 (RME_PARAM_VOLUME or RME_PARAM_MUTE).
 * The other two parameters with the same byte 1 are
 * the lock volume (index 13, 0x20) and the balance (index 14, 0x40). */
#define RME_PARAM_CONTAINER_LENGTH          3
#define RME_PARAM_INDEX_MASK                0x60
#define RME_PARAM_VALUE_HIGH_MASK           0x1F
#define RME_PARAM_VALUE_LOW_MASK            0x7F

/* RME output parameters */
#define RME_PARAM_LINE                      0x1B
#define RME_PARAM_PHONES                    0x4B

/* RME volume parameter, and mute parameter with its off/on values */
#define RME_PARAM_VOLUME                    0x00
#define RME_PARAM_MUTE                      0x60
#define RME_VALUE_MUTE_OFF                  0x00
#define RME_VALUE_MUTE_ON                   0x01

/* RME SysEx constants */
#define RME_SYSEX_START                     0xF0
#define RME_SYSEX_MANUFACTURER_ID_0         0x00            /* RME manufacturer ID spans 3 bytes */
#define RME_SYSEX_MANUFACTURER_ID_1         0x20
#define RME_SYSEX_MANUFACTURER_ID_2         0x0D
#define RME_SYSEX_COMMAND_PARAMETERS        0x01            /* device -> remote: parameters, in 3-byte containers */
#define RME_SYSEX_COMMAND_SET               0x02            /* remote -> device: parameters, in 3-byte containers */
#define RME_SYSEX_COMMAND_GET               0x03            /* remote -> device: request, followed by the request code */
#define RME_SYSEX_REQUEST_ALL_SETTINGS      0x09            /* request code: send all settings */
#define RME_SYSEX_END                       0xF7
#define RME_SYSEX_HEADER_LENGTH             6               /* SysEx start + manufacturer ID (3 bytes) + device ID + command */
#define RME_SYSEX_MAX_LENGTH                256             /* Max length, in bytes, of a SysEx message sent by the device */
#define RME_SYSEX_STATUS_BIT                0x80            /* Set in MIDI status bytes, clear in the data bytes of a SysEx message */
#define RME_SYSEX_REALTIME_MIN              0xF8            /* MIDI real-time bytes (>= 0xF8) can occur inside a SysEx message */

/* RME volume min/max values */
#define RME_VALUE_VOLUME_MIN_DB             (-93.8)
#define RME_VALUE_VOLUME_MAX_DB             (6.0)
#define RME_VALUE_RAW_VOLUME_MULTIPLIER     10
#define RME_VALUE_RAW_VOLUME_OFFSET         4096
#define RME_VALUE_RAW_VOLUME_MIN            ((int)((RME_VALUE_VOLUME_MIN_DB * RME_VALUE_RAW_VOLUME_MULTIPLIER) + RME_VALUE_RAW_VOLUME_OFFSET))
#define RME_VALUE_RAW_VOLUME_MAX            ((int)((RME_VALUE_VOLUME_MAX_DB * RME_VALUE_RAW_VOLUME_MULTIPLIER) + RME_VALUE_RAW_VOLUME_OFFSET))

#endif /* RME_ADI2_H guard */
