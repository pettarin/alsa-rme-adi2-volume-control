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

#ifndef ALSA_RME_ADI2_VOLUME_CONTROL_H
#define ALSA_RME_ADI2_VOLUME_CONTROL_H

#include "rme-adi2.h"

/* Program version */
#define PROGRAM_VERSION                                     "4.0.0"
#define PROGRAM_BUILD_DATE                                  "2026-12-10"

/* Boolean values */
#define BOOL_FALSE                                          0
#define BOOL_TRUE                                           1
#define BOOL_IS_TRUE(x)                                     ((x) == BOOL_TRUE)
#define BOOL_IS_FALSE(x)                                    (! BOOL_IS_TRUE(x))
#define BOOL_IS_VALID(x)                                    (((x) == BOOL_TRUE) || ((x) == BOOL_FALSE))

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

/* ALSA User-defined control elements.
 *
 * The names must be
 * "prefix Playback Volume" and "prefix Playback Switch"
 * for ALSA to recognize them as
 * a single volume+mute switch combination named "prefix",
 * e.g. in how they appear in the alsamixer TUI.
 *
 * Note that "Playback" is necessary, otherwise the controls
 * will also act for capture (recording), not just playback.
 * */
#define UDCE_LINE12_VOLUME_NAME                             "Line Output 1/2 Playback Volume"
#define UDCE_LINE12_SWITCH_NAME                             "Line Output 1/2 Playback Switch"
#define UDCE_PHONES34_VOLUME_NAME                           "Phones Output 3/4 Playback Volume"
#define UDCE_PHONES34_SWITCH_NAME                           "Phones Output 3/4 Playback Switch"

/* Constants used to read a configuration file */
#define CONFIGURATION_FILE_MAX_LENGTH                       65536                       /* Max length, in bytes, of a configuration file */
#define CONFIGURATION_FILE_NUMBER_MAX_LENGTH                32                          /* Max length, in bytes, of the text of a number read from a configuration file */

/* Constants used in strn* functions and struct declarations */
#define CARD_HW_MAX_LENGTH                                  32                          /* Max length, in bytes, of an ALSA hw string */
#define DEVICE_NAME_MAX_LENGTH                              128                         /* Max length, in bytes, of an RME device name */
#define MIDI_DEVICE_MAX_LENGTH                              32                          /* Max length, in bytes, of a MIDI device (hw:N,x,y) */
#define UDCE_NAME_MAX_LENGTH                                128                         /* Max length, in bytes, of an ALSA user-defined control element */

/* Constants used to read the state of the RME device */
#define DISCARD_STALE_INPUT_QUIET_MS                        50                          /* The MIDI input is clean after being silent for this time, in ms */
#define DISCARD_STALE_INPUT_TIMEOUT_MS                      500                         /* Max time, in ms, spent discarding what was queued on the MIDI input */
#define GET_INITIAL_STATE_TIMEOUT_MS                        2000                        /* Max time, in ms, to wait for the device to report its initial state */
#define IGNORED_ERROR_RETRY_DELAY_MS                        1000                        /* Time, in ms, the monitor loop waits after an ignored error before trying again */
#define MIDI_READ_BUFFER_LENGTH                             256                         /* Length, in bytes, of the buffer used to read from the MIDI device */
#define SYSEX_MESSAGE_MAX_LENGTH                            (RME_SYSEX_MAX_LENGTH + 2)  /* Length, in bytes, of the buffer holding one SysEx message sent by the device */

/* Volume ranges for the ALSA user-defined control elements */
#define VOL_MIN                                             0                           /* Min volume for the ALSA user-defined control elements */
#define VOL_MAX                                             100                         /* Max volume for the ALSA user-defined control elements */

/* Hardcoded/special values for CLI/service configuration */
#define CARD_HW_NOT_SET                                     ""
#define CARD_NUMBER_NOT_SET                                 (-1)
#define DEVICE_ID_NOT_SET                                   (-1)
#define DEVICE_NAME_AUTODETECT                              "autodetect"
#define DEVICE_NAME_RME_ADI2_DAC                            "ADI-2 DAC"
#define DEVICE_NAME_RME_ADI2_PRO                            "ADI-2 Pro"
#define DEVICE_NAME_RME_ADI24_PRO                           "ADI-2/4 Pro"
#define MIDI_DEVICE_AUTODETECT                              "autodetect"

/* CLI/service configuration default values */
#define DEFAULT_ADD_DB_METADATA                             BOOL_FALSE
#define DEFAULT_BOUND_DEVICE_VOLUME                         BOOL_TRUE
#define DEFAULT_CARD_HW                                     CARD_HW_NOT_SET
#define DEFAULT_CARD_NUMBER                                 CARD_NUMBER_NOT_SET
#define DEFAULT_DEVICE_ID                                   DEVICE_ID_NOT_SET
#define DEFAULT_DEVICE_NAME                                 DEVICE_NAME_AUTODETECT
#define DEFAULT_ENFORCE_ALSA_VOLUME                         BOOL_TRUE
#define DEFAULT_IGNORE_CARD_ERRORS                          BOOL_FALSE
#define DEFAULT_IGNORE_MIDI_ERRORS                          BOOL_FALSE
#define DEFAULT_INITIALIZE_STATE_FROM_DEVICE                BOOL_TRUE
#define DEFAULT_LIST_CARDS                                  BOOL_FALSE
#define DEFAULT_LIST_DEVICE_IDS                             BOOL_FALSE
#define DEFAULT_LIST_DEVICE_NAMES                           BOOL_FALSE
#define DEFAULT_LIST_MIDI_DEVICES                           BOOL_FALSE
#define DEFAULT_LOCK_CARD                                   BOOL_TRUE
#define DEFAULT_MIDI_DEVICE                                 MIDI_DEVICE_AUTODETECT
#define DEFAULT_PRINT_EXIT_CODES                            BOOL_FALSE
#define DEFAULT_PRINT_LICENSE                               BOOL_FALSE
#define DEFAULT_PRINT_USAGE                                 BOOL_FALSE
#define DEFAULT_PRINT_VERSION                               BOOL_FALSE
#define DEFAULT_SYNCHRONIZE_STATE                           BOOL_TRUE
#define DEFAULT_UNINSTALL                                   BOOL_FALSE
#define DEFAULT_UNINSTALL_ON_EXIT                           BOOL_TRUE
#define DEFAULT_VERBOSE_LOG                                 BOOL_FALSE

#define DEFAULT_LINE12_CONTROL                              BOOL_TRUE                   /* Default value of the line 1/2 output control: true (create) or false (do not create) */
#define DEFAULT_LINE12_STARTUP_VOLUME_VALUE                 50                          /* Default statup volume for line 1/2 output (50 == 50% of [0, 100]) */
#define DEFAULT_LINE12_STARTUP_SWITCH_VALUE                 BOOL_TRUE                   /* Default value of the line 1/2 output switch: true (mute off) or false (mute on) */
#define DEFAULT_LINE12_VOLUME_MAX_DB                        (-10.0)                     /* Default max volume, in dB, for line 1/2 output */
#define DEFAULT_LINE12_VOLUME_MIN_DB                        (-60.0)                     /* Default min volume, in dB, for line 1/2 output */

#define DEFAULT_PHONES34_CONTROL                            BOOL_TRUE                   /* Default value of the phones 3/4 output control: true (create) or false (do not create) */
#define DEFAULT_PHONES34_STARTUP_VOLUME_VALUE               50                          /* Default statup volume for phones 3/4 output (50 == 50% of [0, 100]) */
#define DEFAULT_PHONES34_STARTUP_SWITCH_VALUE               BOOL_TRUE                   /* Default value of the phones 3/4 output switch: true (mute off) or false (mute on) */
#define DEFAULT_PHONES34_VOLUME_MAX_DB                      (-40.0)                     /* Default max volume, in dB, for phones 3/4 output */
#define DEFAULT_PHONES34_VOLUME_MIN_DB                      (-90.0)                     /* Default min volume, in dB, for phones 3/4 output */

/* Log helpers, defined in alsa-rme-adi2-volume-control.c:
 * log_info and log_verbose write to stdout, log_error to stderr;
 * log_verbose writes only if the verbose log is enabled. */
__attribute__((format(printf, 1, 2)))
void log_info(const char *fmt, ...);

__attribute__((format(printf, 1, 2)))
void log_error(const char *fmt, ...);

__attribute__((format(printf, 1, 2)))
void log_verbose(const char *fmt, ...);

#endif /* ALSA_RME_ADI2_VOLUME_CONTROL_H guard */

