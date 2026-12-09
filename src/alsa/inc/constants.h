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

#ifndef CONSTANTS_H
#define CONSTANTS_H

/* Constants used in strn* functions and struct declarations */
#define CARD_HW_MAX_LENGTH          32              /* Max length, in bytes, of an ALSA hw string */
#define MIDI_DEVICE_MAX_LENGTH      32              /* Max length, in bytes, of a MIDI device (hw:N,x,y) */
#define RME_DEVICE_NAME_MAX_LENGTH  128             /* Max length, in bytes, of an RME device name */

/* Special values of the ALSA card hw string, ALSA card number,
 * RME device ID, and MIDI device */
#define CARD_HW_NOT_SET             ""
#define CARD_NUMBER_NOT_SET         (-1)
#define DEVICE_ID_NOT_SET           (-1)
#define MIDI_DEVICE_AUTODETECT      "autodetect"

/* RME device names, i.e., the names of the RME device families,
 * matched against the ALSA card names;
 * RME_DEVICE_NAME_AUTODETECT stands for any of them */
#define RME_DEVICE_NAME_AUTODETECT  "autodetect"
#define RME_DEVICE_NAME_ADI2_DAC    "ADI-2 DAC"
#define RME_DEVICE_NAME_ADI2_PRO    "ADI-2 Pro"
#define RME_DEVICE_NAME_ADI24_PRO   "ADI-2/4 Pro"

/* Volume ranges for the ALSA user-defined control elements */
#define VOL_MIN                     0               /* Min volume for the ALSA user-defined control elements */
#define VOL_MAX                     100             /* Max volume for the ALSA user-defined control elements */

#endif /* CONSTANTS_H guard */
