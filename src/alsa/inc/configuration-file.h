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

#ifndef CONFIGURATION_FILE_H
#define CONFIGURATION_FILE_H

#include <getopt.h>                                         /* for struct option */

/* Constants used to read a configuration file */
#define CONFIGURATION_FILE_MAX_LENGTH                       65536                       /* Max length, in bytes, of a configuration file */
#define CONFIGURATION_FILE_NUMBER_MAX_LENGTH                32                          /* Max length, in bytes, of the text of a number read from a configuration file */

/* Function applying the option with the given short form and value
 * (NULL if the option takes no value), read from a configuration file.
 * pContext is the pointer given to load_configuration_file().
 *
 * It must return ERR_OK on success; otherwise, it must log an error
 * and return an error code, which ends the loading of the file. */
typedef int (*ConfigurationFileApplyOption)(
    int iOption,
    const char *szValue,
    void *pContext
);

/* Load the configuration file with the given path (absolute,
 * or relative to the current working directory), applying
 * the options that it sets by calling pfnApplyOption for each of them.
 *
 * The file is a JSON object whose members are the sections;
 * each section is a JSON object whose members are the options.
 * The sections only group the options: their names are not checked.
 *
 * The key of an option is its long name in pLongOptions (a table
 * ending with an all-zero entry, as for getopt_long), with '_'
 * in place of '-'. A null value leaves the option alone,
 * whatever the option is. Otherwise, the value must be:
 * - true or false for an option that takes no value,
 *   which is applied if true and left alone if false;
 * - true or false for an option that takes a boolean value (0 or 1),
 *   i.e., whose short form is in szShortOptionsBoolean;
 * - a number or a string for any other option: its text is applied
 *   as the value of the option on the command line would be.
 * The options whose short form is in szShortOptionsNotInFile
 * cannot be set in a configuration file.
 *
 * pContext is passed to pfnApplyOption as it is.
 *
 * Return ERR_OK on success; otherwise, log an error
 * and return ERR_ERROR_INVALID_ARGUMENT. */
int load_configuration_file(
    const char *szPath,
    const struct option *pLongOptions,
    const char *szShortOptionsNotInFile,
    const char *szShortOptionsBoolean,
    ConfigurationFileApplyOption pfnApplyOption,
    void *pContext
);

#endif /* CONFIGURATION_FILE_H guard */
