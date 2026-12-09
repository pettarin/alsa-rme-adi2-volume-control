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

#ifndef EXIT_CODES_H
#define EXIT_CODES_H

#include <stdlib.h>     /* for EXIT_SUCCESS, EXIT_FAILURE */

/* Exit codes from the systemd and LSB specifications, see
 * https://www.freedesktop.org/software/systemd/man/latest/systemd.exec.html#Process%20Exit%20Codes
 * and
 * https://refspecs.linuxbase.org/LSB_5.0.0/LSB-Core-generic/LSB-Core-generic/iniscrptact.html */

/* generic success code */
#ifndef EXIT_SUCCESS
#define EXIT_SUCCESS                                        0
#endif
/* generic failure or unspecified error */
#ifndef EXIT_FAILURE
#define EXIT_FAILURE                                        1
#endif
/* invalid or excess arguments */
#ifndef EXIT_INVALIDARGUMENT
#define EXIT_INVALIDARGUMENT                                2
#endif
/* unimplemeted feature */
#ifndef EXIT_NOTIMPLEMENTED
#define EXIT_NOTIMPLEMENTED                                 3
#endif
/* the user has insufficient privileges */
#ifndef EXIT_NOPERMISSION
#define EXIT_NOPERMISSION                                   4
#endif
/* the program is not installed */
#ifndef EXIT_NOTINSTALLED
#define EXIT_NOTINSTALLED                                   5
#endif
/* the program is not configured */
#ifndef EXIT_NOTCONFIGURED
#define EXIT_NOTCONFIGURED                                  6
#endif
/* the program is not running */
#ifndef EXIT_NOTRUNNING
#define EXIT_NOTRUNNING                                     7
#endif
/* codes 8-99 are reserved for future LSB use */
/* codes 100-149 are reserved for distribution use */
/* codes 150-199 are reserved for application use */
/* codes 200-254 are reserved */

/* Exit codes for the whole service (0 OK, >1 error);
 * only these symbolic names must be used in the program source code */
#define EXIT_OK                                             EXIT_SUCCESS
#define EXIT_ERROR_GENERIC                                  EXIT_FAILURE
#define EXIT_ERROR_INVALID_ARGUMENTS                        EXIT_INVALIDARGUMENT
#define EXIT_ERROR_CANNOT_FIND_CARD                         150
#define EXIT_ERROR_CANNOT_OPEN_CARD                         151
#define EXIT_ERROR_CANNOT_FIND_MIDI_DEVICE                  152
#define EXIT_ERROR_CANNOT_OPEN_MIDI_DEVICE                  153
#define EXIT_ERROR_CANNOT_ADD_CONTROL                       154
#define EXIT_ERROR_GENERIC_IN_MONITOR_LOOP                  155
/* #define EXIT_ERROR_EVENT_POLL                            156                         // retired: replaced by codes 160-162 */
/* #define EXIT_ERROR_CARD_DISCONNECTED                     157                         // retired: replaced by codes 163-166 */
#define EXIT_ERROR_CONTROL_REMOVED                          158
#define EXIT_ERROR_ALREADY_RUNNING                          159
#define EXIT_ERROR_EVENT_WAIT                               160
#define EXIT_ERROR_CARD_EVENT_POLL                          161
#define EXIT_ERROR_MIDI_EVENT_POLL                          162
#define EXIT_ERROR_CARD_DISCONNECTED_AT_STARTUP             163
#define EXIT_ERROR_MIDI_DEVICE_DISCONNECTED_AT_STARTUP      164
#define EXIT_ERROR_CARD_DISCONNECTED_IN_MONITOR_LOOP        165
#define EXIT_ERROR_MIDI_DEVICE_DISCONNECTED_IN_MONITOR_LOOP 166

#endif /* EXIT_CODES_H guard */
