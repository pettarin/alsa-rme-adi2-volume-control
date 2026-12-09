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

#ifndef ERROR_HELPERS_H
#define ERROR_HELPERS_H

/* Error codes: 0 is OK, anything else is an error */
#define ERR_OK                                              0
#define ERR_ERROR_GENERIC                                   (-1)
#define ERR_ERROR_INVALID_ARGUMENT                          (-2)
#define ERR_ERROR_CARD_LOCKED                               (-3)
#define ERR_ERROR_CONTROL_REMOVED                           (-4)
#define ERR_ERROR_CARD_DISCONNECTED_AT_STARTUP              (-5)
#define ERR_ERROR_MIDI_DEVICE_DISCONNECTED_AT_STARTUP       (-6)
#define ERR_ERROR_CARD_EVENT_POLL                           (-7)
#define ERR_ERROR_CARD_DISCONNECTED_IN_MONITOR_LOOP         (-8)
#define ERR_ERROR_MIDI_EVENT_POLL                           (-9)
#define ERR_ERROR_MIDI_DEVICE_DISCONNECTED_IN_MONITOR_LOOP  (-10)
#define ERR_ERROR_EVENT_WAIT                                (-11)
#define ERR_CODE_IS_OK(x)                                   ((x) == ERR_OK)
#define ERR_CODE_IS_ERROR(x)                                (! ERR_CODE_IS_OK(x))

/* ALSA error codes: any negative value is an error;
 * note that certain ALSA functions might return values > 0,
 * so no ERR_ALSA_OK is defined here */
#define ERR_ALSA_CODE_IS_ERROR(x)                           ((x) < 0)

/* syscall (e.g., from ppoll) error codes: any negative value is an error;
 * note that certain syscall functions might return values > 0,
 * so no ERR_SYSCALL_OK is defined here */
#define ERR_SYSCALL_CODE_IS_ERROR(x)                        ((x) < 0)

#endif /* ERROR_HELPERS_H guard */
