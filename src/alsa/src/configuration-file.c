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

#include <stdio.h>                                          /* for fopen, fread, snprintf, etc. */
#include <stdlib.h>                                         /* for malloc, free */
#include <string.h>                                         /* for strlen, strchr, strerror */
#include <errno.h>                                          /* for errno */
#include <getopt.h>                                         /* for struct option, no_argument */
#include <cJSON.h>                                          /* for cJSON* */

#include "type-helpers.h"                                   /* boolean values */
#include "error-helpers.h"                                  /* error codes */
#include "alsa-rme-adi2-volume-control.h"                   /* log helpers */
#include "configuration-file.h"                             /* JSON configuration file helpers */


/* *************************************************************************
 * JSON configuration file helpers
 * ************************************************************************* */

/* Apply one "key": value member read from a configuration file.
 *
 * The key is the long name of an option, with '_' in place of '-'.
 * A null value leaves the option alone, whatever the option is.
 * Otherwise, the value must be:
 * - true or false for an option that takes no value,
 *   which is applied if true and left alone if false;
 * - true or false for an option that takes a boolean value (0 or 1);
 * - a number or a string for any other option: its text is parsed
 *   as the value of the option on the command line would be.
 *
 * See load_configuration_file() for the other parameters.
 *
 * Return ERR_OK on success; otherwise, log an error
 * and return ERR_ERROR_INVALID_ARGUMENT. */
static int apply_configuration_file_member(
    const cJSON *pMember,
    const struct option *pLongOptions,
    const char *szShortOptionsNotInFile,
    const char *szShortOptionsBoolean,
    ConfigurationFileApplyOption pfnApplyOption,
    void *pContext
) {
    const struct option *pOption = NULL;
    const char *szKey = pMember->string;
    size_t cbKey = strlen(szKey);
    char szNumber[CONFIGURATION_FILE_NUMBER_MAX_LENGTH];

    /* Find the option whose long name is the key, with '_' for '-' */
    for (size_t i = 0; pLongOptions[i].name != NULL; i++) {
        const char *szName = pLongOptions[i].name;
        int bMatch = (strlen(szName) == cbKey) ? BOOL_TRUE : BOOL_FALSE;
        for (size_t j = 0; BOOL_IS_TRUE(bMatch) && (j < cbKey); j++) {
            if (szKey[j] != ((szName[j] == '-') ? '_' : szName[j])) {
                bMatch = BOOL_FALSE;
            }
        }
        if (BOOL_IS_TRUE(bMatch)) {
            pOption = &(pLongOptions[i]);
            break;
        }
    }
    if (pOption == NULL) {
        log_error("Unknown key '%s'", szKey);
        return ERR_ERROR_INVALID_ARGUMENT;
    }
    if (strchr(szShortOptionsNotInFile, pOption->val) != NULL) {
        log_error("Key '%s' cannot be set in a configuration file", szKey);
        return ERR_ERROR_INVALID_ARGUMENT;
    }

    if (cJSON_IsNull(pMember)) {
        /* same as not specifying the option */
        return ERR_OK;
    }

    if (pOption->has_arg == no_argument) {
        if (!cJSON_IsBool(pMember)) {
            log_error(
                "Invalid value for key '%s': it must be true, false, or null",
                szKey
            );
            return ERR_ERROR_INVALID_ARGUMENT;
        }
        if (cJSON_IsFalse(pMember)) {
            /* same as not specifying the option */
            return ERR_OK;
        }
        return pfnApplyOption(pOption->val, NULL, pContext);
    }

    if (strchr(szShortOptionsBoolean, pOption->val) != NULL) {
        if (!cJSON_IsBool(pMember)) {
            log_error(
                "Invalid value for key '%s': it must be true, false, or null",
                szKey
            );
            return ERR_ERROR_INVALID_ARGUMENT;
        }
        return pfnApplyOption(
            pOption->val,
            cJSON_IsTrue(pMember) ? "1" : "0",
            pContext
        );
    }

    if (cJSON_IsString(pMember)) {
        return pfnApplyOption(
            pOption->val,
            pMember->valuestring,
            pContext
        );
    }
    if (cJSON_IsNumber(pMember)) {
        /* NOTE: "%.15g" prints back the number as it was written,
         *       for any number that an option might take
         *       (e.g., 50 as "50" and -60.5 as "-60.5"). */
        snprintf(szNumber, sizeof(szNumber), "%.15g", pMember->valuedouble);
        return pfnApplyOption(pOption->val, szNumber, pContext);
    }
    log_error(
        "Invalid value for key '%s': it must be a number, a string, or null",
        szKey
    );
    return ERR_ERROR_INVALID_ARGUMENT;
}

/* Read the whole file with the given path into a newly allocated,
 * NUL-terminated buffer, which the caller must free.
 *
 * Return the buffer; otherwise, log an error and return NULL. */
static char *read_configuration_file(const char *szPath) {
    FILE *pFile = NULL;
    char *pchBuffer = NULL;
    size_t cbRead = 0;

    pFile = fopen(szPath, "r");
    if (pFile == NULL) {
        log_error(
            "Cannot open configuration file '%s': %s",
            szPath,
            strerror(errno)
        );
        return NULL;
    }

    /* one byte more than the max length, to detect a longer file */
    pchBuffer = malloc(CONFIGURATION_FILE_MAX_LENGTH + 1);
    if (pchBuffer == NULL) {
        log_error("Cannot allocate memory for configuration file '%s'", szPath);
        fclose(pFile);
        return NULL;
    }
    cbRead = fread(pchBuffer, 1, CONFIGURATION_FILE_MAX_LENGTH + 1, pFile);
    if (ferror(pFile)) {
        log_error("Cannot read configuration file '%s'", szPath);
        free(pchBuffer);
        fclose(pFile);
        return NULL;
    }
    fclose(pFile);
    if (cbRead > CONFIGURATION_FILE_MAX_LENGTH) {
        log_error(
            "Configuration file '%s' is longer than %d bytes",
            szPath,
            CONFIGURATION_FILE_MAX_LENGTH
        );
        free(pchBuffer);
        return NULL;
    }
    pchBuffer[cbRead] = '\0';
    return pchBuffer;
}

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
) {
    char *pchBuffer = NULL;
    const char *pchParseEnd = NULL;
    cJSON *pRoot = NULL;
    const cJSON *pSection = NULL;
    const cJSON *pMember = NULL;
    int iLineNumber = 1;
    int iRet = ERR_OK;

    pchBuffer = read_configuration_file(szPath);
    if (pchBuffer == NULL) {
        return ERR_ERROR_INVALID_ARGUMENT;
    }

    /* NOTE: with require_null_terminated, anything
     *       following the JSON value is an error. */
    pRoot = cJSON_ParseWithOpts(pchBuffer, &pchParseEnd, 1);
    if (pRoot == NULL) {
        if (pchParseEnd != NULL) {
            for (const char *pch = pchBuffer; pch < pchParseEnd; pch++) {
                if (*pch == '\n') {
                    iLineNumber += 1;
                }
            }
        }
        log_error(
            "Invalid configuration file '%s': JSON syntax error at line %d",
            szPath,
            iLineNumber
        );
        iRet = ERR_ERROR_INVALID_ARGUMENT;
        goto cleanup;
    }
    if (!cJSON_IsObject(pRoot)) {
        log_error(
            "Invalid configuration file '%s': it must contain a JSON object",
            szPath
        );
        iRet = ERR_ERROR_INVALID_ARGUMENT;
        goto cleanup;
    }

    cJSON_ArrayForEach(pSection, pRoot) {
        if (!cJSON_IsObject(pSection)) {
            log_error(
                "Invalid configuration file '%s': "
                "section '%s' must be a JSON object",
                szPath,
                pSection->string
            );
            iRet = ERR_ERROR_INVALID_ARGUMENT;
            goto cleanup;
        }
        cJSON_ArrayForEach(pMember, pSection) {
            iRet = apply_configuration_file_member(
                pMember,
                pLongOptions,
                szShortOptionsNotInFile,
                szShortOptionsBoolean,
                pfnApplyOption,
                pContext
            );
            if (ERR_CODE_IS_ERROR(iRet)) {
                log_error(
                    "Invalid configuration file '%s': "
                    "error at key '%s' of section '%s'",
                    szPath,
                    pMember->string,
                    pSection->string
                );
                goto cleanup;
            }
        }
    }

cleanup:
    cJSON_Delete(pRoot);
    free(pchBuffer);
    return iRet;
}
