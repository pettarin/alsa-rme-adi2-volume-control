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

#ifndef LOG_HELPERS_H
#define LOG_HELPERS_H

/* Log an error message to stderr. */
__attribute__((format(printf, 1, 2)))
void log_error(const char *fmt, ...);

/* Log an information message to stdout. */
__attribute__((format(printf, 1, 2)))
void log_info(const char *fmt, ...);

/* Enable (true) or disable (false) the verbose log,
 * i.e., the messages logged with log_verbose().
 * The verbose log is disabled until this function is called. */
void log_set_verbose(int bVerbose);

/* Log a debug message to stdout, only if the verbose log is enabled. */
__attribute__((format(printf, 1, 2)))
void log_verbose(const char *fmt, ...);

#endif /* LOG_HELPERS_H guard */
