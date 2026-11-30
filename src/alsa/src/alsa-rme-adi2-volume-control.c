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

#define _GNU_SOURCE                         /* for ppoll() */

#include <stdio.h>                          /* for stderr, stdout, etc. */
#include <stdlib.h>                         /* for strtod, strtol, etc. */
#include <limits.h>                         /* for INT_MAX, INT_MIN */
#include <ctype.h>                          /* for isspace() */
#include <stdarg.h>                         /* for va_list */
#include <string.h>                         /* for str* */
#include <signal.h>                         /* for sig* */
#include <unistd.h>                         /* for optarg */
#include <getopt.h>                         /* for getopt_long() */
#include <poll.h>                           /* for ppoll() */
#include <sys/file.h>                       /* for flock() */
#include <errno.h>                          /* for errno, EINTR, etc. */
#include <math.h>                           /* for isfinite() */
#include <alsa/asoundlib.h>                 /* for snd* */

#include "rme-adi2.h"                       /* RME ADI-2 specific constants */
#include "alsa-rme-adi2-volume-control.h"   /* service constants and macros */


/* *************************************************************************
 * Local type declarations
 * ************************************************************************* */

typedef struct {
    snd_ctl_elem_id_t *pVolumeID;
    snd_ctl_elem_id_t *pSwitchID;
    char szUDCEVolumeName[UDCE_NAME_MAX_LENGTH];
    char szUDCESwitchName[UDCE_NAME_MAX_LENGTH];
    double dVolumeMaxDB;
    double dVolumeMinDB;
    int bInitialized;
    int bSwitch;
    int bSwitchLast;
    int iVolume;
    int iVolumeLast;
    unsigned char chRMEDeviceID;
    unsigned char chRMEOutput;
} OutputControl;

typedef struct {
    char szUDCEVolumeName[UDCE_NAME_MAX_LENGTH];
    char szUDCESwitchName[UDCE_NAME_MAX_LENGTH];
    double dMinDB;
    double dMaxDB;
    int bControl;
    int iStartupVolume;
    int bStartupSwitch;
    unsigned char chRMEOutput;
} OutputParameters;

typedef struct {
    const char *szDeviceName;
    unsigned char chDeviceID;
    int iProbeOrder;
} RMEDeviceFamily;

typedef struct {
    OutputParameters stLine12;
    OutputParameters stPhones34;
    char szCardHw[CARD_HW_MAX_LENGTH];
    char szMIDIDevice[MIDI_DEVICE_MAX_LENGTH];
    char szDeviceName[DEVICE_NAME_MAX_LENGTH];
    int iCardNumber;
    int iDeviceID;
    int bAddDBMetadata;
    int bListCards;
    int bListDeviceIDs;
    int bListDeviceNames;
    int bListMIDIDevices;
    int bLockCard;
    int bPrintExitCodes;
    int bPrintLicense;
    int bPrintUsage;
    int bPrintVersion;
    int bUninstall;
    int bUninstallOnExit;
    int bVerboseLog;
} ServiceConfiguration;

typedef struct {
    char szOptionName[64];
    double dValue;
} StringDoublePair;

typedef struct {
    char szOptionName[64];
    int iValue;
} StringIntegerPair;


/* *************************************************************************
 * Global state variables
 * ************************************************************************* */

/* Flag tracking whether the service is running or not */
static volatile sig_atomic_t gbServiceIsRunning = (sig_atomic_t)BOOL_TRUE;

/* Service configuration */
static ServiceConfiguration gpConfiguration = {
    .stLine12 = {
        .szUDCEVolumeName = UDCE_LINE12_VOLUME_NAME,
        .szUDCESwitchName = UDCE_LINE12_SWITCH_NAME,
        .dMinDB = DEFAULT_LINE12_VOLUME_MIN_DB,
        .dMaxDB = DEFAULT_LINE12_VOLUME_MAX_DB,
        .bControl = DEFAULT_LINE12_CONTROL,
        .iStartupVolume = DEFAULT_LINE12_STARTUP_VOLUME_VALUE,
        .bStartupSwitch = DEFAULT_LINE12_STARTUP_SWITCH_VALUE,
        .chRMEOutput = RME_PARAM_LINE
    },
    .stPhones34 = {
        .szUDCEVolumeName = UDCE_PHONES34_VOLUME_NAME,
        .szUDCESwitchName = UDCE_PHONES34_SWITCH_NAME,
        .dMinDB = DEFAULT_PHONES34_VOLUME_MIN_DB,
        .dMaxDB = DEFAULT_PHONES34_VOLUME_MAX_DB,
        .bControl = DEFAULT_PHONES34_CONTROL,
        .iStartupVolume = DEFAULT_PHONES34_STARTUP_VOLUME_VALUE,
        .bStartupSwitch = DEFAULT_PHONES34_STARTUP_SWITCH_VALUE,
        .chRMEOutput = RME_PARAM_PHONES
    },
    .szCardHw = DEFAULT_CARD_HW,
    .szMIDIDevice = DEFAULT_MIDI_DEVICE,
    .szDeviceName = DEFAULT_DEVICE_NAME,
    .iCardNumber = DEFAULT_CARD_NUMBER,
    .iDeviceID = DEFAULT_DEVICE_ID,
    .bAddDBMetadata = DEFAULT_ADD_DB_METADATA,
    .bListCards = DEFAULT_LIST_CARDS,
    .bListDeviceIDs = DEFAULT_LIST_DEVICE_IDS,
    .bListDeviceNames = DEFAULT_LIST_DEVICE_NAMES,
    .bListMIDIDevices = DEFAULT_LIST_MIDI_DEVICES,
    .bLockCard = DEFAULT_LOCK_CARD,
    .bPrintExitCodes = DEFAULT_PRINT_EXIT_CODES,
    .bPrintLicense = DEFAULT_PRINT_LICENSE,
    .bPrintUsage = DEFAULT_PRINT_USAGE,
    .bPrintVersion = DEFAULT_PRINT_VERSION,
    .bUninstall = DEFAULT_UNINSTALL,
    .bUninstallOnExit = DEFAULT_UNINSTALL_ON_EXIT,
    .bVerboseLog = DEFAULT_VERBOSE_LOG
};

/* Supported RME ADI-2 product families.
 *
 * The order of the entries in the table is the order
 * used by the functions that print the list of device IDs and names.
 *
 * The iProbeOrder is the order in which the families are probed
 * when the device name is DEVICE_NAME_AUTODETECT (i.e., "autodetect"),
 * lower values first, first matching card is selected.
 *
 * The iProbeOrder values must be exactly 0, 1, ..., (count - 1),
 * without gaps. */
static const RMEDeviceFamily DEVICE_FAMILIES[] = {
    { DEVICE_NAME_RME_ADI2_DAC,  RME_DEVICE_FAMILY_ADI2_DAC,  2 },
    { DEVICE_NAME_RME_ADI2_PRO,  RME_DEVICE_FAMILY_ADI2_PRO,  1 },
    { DEVICE_NAME_RME_ADI24_PRO, RME_DEVICE_FAMILY_ADI24_PRO, 0 },
};
#define DEVICE_FAMILIES_COUNT (sizeof(DEVICE_FAMILIES) / sizeof(DEVICE_FAMILIES[0]))


/* *************************************************************************
 * Log helpers
 * ************************************************************************* */

__attribute__((format(printf, 1, 2)))
static void log_info(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fprintf(stdout, "[INFO] ");
    vfprintf(stdout, fmt, ap);
    fprintf(stdout, "\n");
    fflush(stdout);
    va_end(ap);
}

__attribute__((format(printf, 1, 2)))
static void log_error(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "[ERRO] ");
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    fflush(stderr);
    va_end(ap);
}

__attribute__((format(printf, 1, 2)))
static void log_verbose(const char *fmt, ...) {
    if (BOOL_IS_FALSE(gpConfiguration.bVerboseLog)) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    fprintf(stdout, "[DEBU] ");
    vfprintf(stdout, fmt, ap);
    fprintf(stdout, "\n");
    fflush(stdout);
    va_end(ap);
}


/* *************************************************************************
 * String helpers
 * ************************************************************************* */

/* Copy at most (cbDest - 1) bytes of szSrc into szDest,
 * always setting the NUL terminator on the last byte of szDest.
 *
 * cbDest must be the full size, in bytes, of the destination buffer.
 * If szSrc is longer than (cbDest - 1) bytes, it is truncated.
 *
 * NOTE: noinline is required because, when this function is inlined
 *       at -O2 or higher, GCC emits a false-positive
 *       -Wstringop-truncation warning, which breaks the build
 *       since warnings are treated as errors. */
__attribute__((noinline))
static void safe_strncpy(char *szDest, const char *szSrc, size_t cbDest) {
    if ((szDest == NULL) || (szSrc == NULL) || (cbDest == 0)) {
        return;
    }
    strncpy(szDest, szSrc, cbDest - 1);
    szDest[cbDest - 1] = '\0';
}

/* Find the first occurrence of needle in haystack,
 * examining at most len bytes of haystack
 * and stopping at its NUL terminator, if found earlier.
 *
 * Return a pointer to the first byte of the match inside haystack,
 * or NULL if needle does not occur in the examined bytes.
 * If needle is the empty string, return haystack.
 *
 * Both haystack and needle must be non-NULL, NUL-terminated strings.
 * The whole needle must be contained in the examined bytes:
 * if needle is longer than len bytes, NULL is returned.
 * At most (len + 1) bytes of needle are read.
 *
 * NOTE: strnstr is not part of the GNU stdlib, but from the BSD stdlib:
 *       define it here, with the same behavior,
 *       instead of depending on the latter. */
static char *safe_strnstr(const char *haystack, const char *needle, size_t len) {
    size_t needle_len = strnlen(needle, len);
    if (needle[needle_len] != '\0') {
        /* needle is longer than len bytes: it cannot match */
        return NULL;
    }
    if (needle_len == 0) {
        return (char *)haystack;
    }
    while (len >= needle_len && *haystack) {
        if (strncmp(haystack, needle, needle_len) == 0) {
            return (char *)haystack;
        }
        haystack++;
        len--;
    }
    return NULL;
}


/* Parse the string szValue as an integer in the given base
 * (as in strtol: 10 for decimal, 0 to also accept the 0x and 0 prefixes),
 * storing it in *piResult.
 *
 * Return true if szValue is a valid integer that fits in an int,
 * and false otherwise, in which case *piResult is not modified.
 * The empty string, leading whitespace, and trailing characters
 * after the number (e.g., "12abc") are all rejected.
 *
 * NOTE: szValue is not modified, so it can be optarg itself;
 *       there is no need to copy it into a temporary buffer. */
static int parse_integer(const char *szValue, int iBase, int *piResult) {
    char *pEnd = NULL;
    long lValue = 0;

    if ((szValue == NULL) || (piResult == NULL)) {
        return BOOL_FALSE;
    }
    /* strtol silently skips leading whitespace: reject it here */
    if ((szValue[0] == '\0') || (isspace((unsigned char)szValue[0]))) {
        return BOOL_FALSE;
    }
    errno = 0;
    lValue = strtol(szValue, &pEnd, iBase);
    if (
        (pEnd == szValue) ||                        /* no digits found */
        (*pEnd != '\0') ||                          /* trailing characters */
        (errno == ERANGE) ||                        /* does not fit in a long */
        (lValue < INT_MIN) || (lValue > INT_MAX)    /* does not fit in an int */
    ) {
        return BOOL_FALSE;
    }
    *piResult = (int)lValue;
    return BOOL_TRUE;
}

/* Parse the string szValue as a finite double,
 * storing it in *pdResult.
 *
 * Return true if szValue is a valid finite number,
 * and false otherwise, in which case *pdResult is not modified.
 * The empty string, leading whitespace, trailing characters
 * after the number (e.g., "-50x"), "inf", "nan", and values
 * that overflow a double are all rejected.
 *
 * NOTE: szValue is not modified, so it can be optarg itself;
 *       there is no need to copy it into a temporary buffer. */
static int parse_finite_double(const char *szValue, double *pdResult) {
    char *pEnd = NULL;
    double dValue = 0.0;

    if ((szValue == NULL) || (pdResult == NULL)) {
        return BOOL_FALSE;
    }
    /* strtod silently skips leading whitespace: reject it here */
    if ((szValue[0] == '\0') || (isspace((unsigned char)szValue[0]))) {
        return BOOL_FALSE;
    }
    dValue = strtod(szValue, &pEnd);
    if (
        (pEnd == szValue) ||                        /* no digits found */
        (*pEnd != '\0') ||                          /* trailing characters */
        (!isfinite(dValue))                         /* inf, nan, or overflow */
    ) {
        return BOOL_FALSE;
    }
    *pdResult = dValue;
    return BOOL_TRUE;
}


/* *************************************************************************
 * RME device family helpers
 * ************************************************************************* */

/* Return true if the given device name is "autodetect",
 * and false otherwise. */
static int device_name_is_autodetect(const char *szDeviceName) {
    return (
        strncmp(
            szDeviceName,
            DEVICE_NAME_AUTODETECT,
            DEVICE_NAME_MAX_LENGTH
        ) == 0
    ) ? BOOL_TRUE : BOOL_FALSE;
}

/* Return the device family with the given (exact) name,
 * or NULL if no such family exists. */
static const RMEDeviceFamily *find_device_family_by_name(
    const char *szDeviceName
) {
    for (size_t i = 0; i < DEVICE_FAMILIES_COUNT; i++) {
        if (
            strncmp(
                szDeviceName,
                DEVICE_FAMILIES[i].szDeviceName,
                DEVICE_NAME_MAX_LENGTH
            ) == 0
        ) {
            return &DEVICE_FAMILIES[i];
        }
    }
    return NULL;
}

/* Return the device family with the given device ID,
 * or NULL if no such family exists. */
static const RMEDeviceFamily *find_device_family_by_id(int iDeviceID) {
    for (size_t i = 0; i < DEVICE_FAMILIES_COUNT; i++) {
        if (iDeviceID == (int)DEVICE_FAMILIES[i].chDeviceID) {
            return &DEVICE_FAMILIES[i];
        }
    }
    return NULL;
}

/* Return the device family with the given probe order,
 * or NULL if no such family exists. */
static const RMEDeviceFamily *find_device_family_by_probe_order(int iProbeOrder) {
    for (size_t i = 0; i < DEVICE_FAMILIES_COUNT; i++) {
        if (iProbeOrder == DEVICE_FAMILIES[i].iProbeOrder) {
            return &DEVICE_FAMILIES[i];
        }
    }
    return NULL;
}


/* *************************************************************************
 * ALSA card helpers
 * ************************************************************************* */

/* Print the list of cards as a table with colums (Index, ID, Name). */
static void print_cards(void) {
    int iCard = -1;
    char *szCardName;

    fprintf(stdout, "Index\tID\tName\n");
    while ((! ERR_ALSA_CODE_IS_ERROR(snd_card_next(&iCard))) && (iCard >= 0)) {
        if (ERR_ALSA_CODE_IS_ERROR(snd_card_get_name(iCard, &szCardName))) {
            /* ignore error and continue looping over the available cards */
            continue;
        }
        if (szCardName == NULL) {
            continue;
        }
        fprintf(stdout, "%d\thw:%d\t%s\n", iCard, iCard, szCardName);
        free(szCardName);
    }
}

/* Find the card number of a card whose name contains the given query string,
 * returning it.
 *
 * The first (lowest card number) non-negative match is returned.
 *
 * If no match is found, return -1. */
static int find_card_by_name(const char *szQuery) {
    int iCard = -1;
    char *szCardName;

    log_verbose("Find ALSA card by name matching query '%s'", szQuery);

    while ((! ERR_ALSA_CODE_IS_ERROR(snd_card_next(&iCard))) && (iCard >= 0)) {
        if (ERR_ALSA_CODE_IS_ERROR(snd_card_get_name(iCard, &szCardName))) {
            continue;
        }
        if (szCardName == NULL) {
            continue;
        }

        log_verbose(
            "Discovered ALSA card number '%d' with name '%s'",
            iCard,
            szCardName
        );

        /* NOTE: matching szQuery as substring of szCardName */
        if (safe_strnstr(szCardName, szQuery, DEVICE_NAME_MAX_LENGTH) != NULL) {
            log_verbose(
                "ALSA card number '%d' with name '%s' "
                "matches the query '%s': returning it",
                iCard,
                szCardName,
                szQuery
            );
            free(szCardName);
            return iCard;
        }

        /* no match: free szCardName and continue looping */
        free(szCardName);
    }

    /* no match found: log and return -1 to signal failure */
    log_verbose(
        "No ALSA card found whose name matches the query '%s'",
        szQuery
    );
    return -1;
}

/* Find the first card corresponding to the given device family
 * (name and ID): return true if found, otherwise return false. */
static int find_card_and_set_configuration(const RMEDeviceFamily *pFamily) {
    int iCardNumber = find_card_by_name(pFamily->szDeviceName);
    if (iCardNumber < 0) {
        /* card not found */
        return BOOL_FALSE;
    }

    /* card found */
    gpConfiguration.iDeviceID = pFamily->chDeviceID;
    gpConfiguration.iCardNumber = iCardNumber;
    safe_strncpy(
        gpConfiguration.szDeviceName,
        pFamily->szDeviceName,
        DEVICE_NAME_MAX_LENGTH
    );
    log_verbose(
        "Found ALSA card number '%d' for device ID '0x%02X' (%s)",
        iCardNumber,
        pFamily->chDeviceID,
        pFamily->szDeviceName
    );
    return BOOL_TRUE;
}

/* Return the device family matching the name of the ALSA card iCard,
 * or NULL if the card name cannot be read or matches no family.
 *
 * If pOnlyFamily is not NULL, only that family is considered;
 * otherwise all families are tried, in increasing iProbeOrder. */
static const RMEDeviceFamily *find_device_family_for_card(
    int iCard,
    const RMEDeviceFamily *pOnlyFamily
) {
    char *szCardName = NULL;
    const RMEDeviceFamily *pFamily = NULL;
    const RMEDeviceFamily *pMatch = NULL;

    if (
        ERR_ALSA_CODE_IS_ERROR(snd_card_get_name(iCard, &szCardName)) ||
        (szCardName == NULL)
    ) {
        log_error("Cannot read the name of ALSA card number '%d'", iCard);
        return NULL;
    }
    log_verbose("ALSA card number '%d' has name '%s'", iCard, szCardName);

    for (int iProbeOrder = 0; iProbeOrder < (int)DEVICE_FAMILIES_COUNT; iProbeOrder++) {
        pFamily = find_device_family_by_probe_order(iProbeOrder);
        if (
            (pFamily == NULL) ||
            ((pOnlyFamily != NULL) && (pFamily != pOnlyFamily))
        ) {
            continue;
        }
        /* NOTE: matching the family name as substring of szCardName */
        if (
            safe_strnstr(
                szCardName,
                pFamily->szDeviceName,
                DEVICE_NAME_MAX_LENGTH
            ) != NULL
        ) {
            pMatch = pFamily;
            break;
        }
    }

    if (pMatch == NULL) {
        if (pOnlyFamily != NULL) {
            log_error(
                "ALSA card number '%d' with name '%s' "
                "does not match device name '%s'",
                iCard,
                szCardName,
                pOnlyFamily->szDeviceName
            );
        } else {
            log_error(
                "ALSA card number '%d' with name '%s' "
                "does not match any supported device name",
                iCard,
                szCardName
            );
        }
    }

    free(szCardName);
    return pMatch;
}

/* Determine the device ID if the user did not specify it explicitly.
 *
 * If the user specified the card number, derive the device ID
 * from the name of that card: if the device name is "autodetect",
 * try all supported ADI-2 product families, in increasing iProbeOrder;
 * otherwise, check that the card name matches the given device name.
 *
 * If the user did not specify the card number,
 * search for a matching card using the device name:
 * if the device name is "autodetect",
 * try all supported ADI-2 product families, in increasing iProbeOrder;
 * otherwise, try only the family with the given device name.
 * The first matching card found (lowest card number) is set and used.
 *
 * Return true if a matching card is found; otherwise return false. */
static int ensure_device_id_is_set(void) {
    const RMEDeviceFamily *pFamily = NULL;
    const RMEDeviceFamily *pOnlyFamily = NULL;

    if (gpConfiguration.iDeviceID != DEVICE_ID_NOT_SET) {
        log_verbose(
            "Device ID '0x%02X' explicitly specified by the user",
            gpConfiguration.iDeviceID
        );
        return BOOL_TRUE;
    }

    if (gpConfiguration.iCardNumber != CARD_NUMBER_NOT_SET) {
        /* card number explicitly specified by the user:
         * derive the device ID from that card,
         * instead of searching all cards */
        log_verbose(
            "Find device ID from ALSA card number '%d' and device name '%s'",
            gpConfiguration.iCardNumber,
            gpConfiguration.szDeviceName
        );
        if (BOOL_IS_FALSE(device_name_is_autodetect(gpConfiguration.szDeviceName))) {
            pOnlyFamily = find_device_family_by_name(gpConfiguration.szDeviceName);
            if (pOnlyFamily == NULL) {
                return BOOL_FALSE;
            }
        }
        pFamily = find_device_family_for_card(
            gpConfiguration.iCardNumber,
            pOnlyFamily
        );
        if (pFamily == NULL) {
            return BOOL_FALSE;
        }
        gpConfiguration.iDeviceID = pFamily->chDeviceID;
        safe_strncpy(
            gpConfiguration.szDeviceName,
            pFamily->szDeviceName,
            DEVICE_NAME_MAX_LENGTH
        );
        log_verbose(
            "Device ID '0x%02X' (%s) determined from ALSA card number '%d'",
            pFamily->chDeviceID,
            pFamily->szDeviceName,
            gpConfiguration.iCardNumber
        );
        return BOOL_TRUE;
    }

    log_verbose(
        "Find ALSA card number and device ID from device name '%s'",
        gpConfiguration.szDeviceName
    );

    if (BOOL_IS_FALSE(device_name_is_autodetect(gpConfiguration.szDeviceName))) {
        /* specific device name: try only the corresponding family */
        pFamily = find_device_family_by_name(gpConfiguration.szDeviceName);
        if (pFamily == NULL) {
            return BOOL_FALSE;
        }
        return find_card_and_set_configuration(pFamily);
    }

    /* autodetect: try all families, in increasing iProbeOrder */
    for (int iProbeOrder = 0; iProbeOrder < (int)DEVICE_FAMILIES_COUNT; iProbeOrder++) {
        pFamily = find_device_family_by_probe_order(iProbeOrder);
        if (pFamily == NULL) {
            log_verbose(
                "No device family with probe order '%d': skipping it",
                iProbeOrder
            );
            continue;
        }
        if (BOOL_IS_TRUE(find_card_and_set_configuration(pFamily))) {
            return BOOL_TRUE;
        }
    }

    return BOOL_FALSE;
}

/* Determine the card number if the user did not specify it explicitly,
 * searching for a card whose name matches the device ID.
 *
 * Return true if a matching card is found; otherwise return false. */
static int ensure_card_number_is_set(void) {
    const RMEDeviceFamily *pFamily = NULL;

    if (gpConfiguration.iCardNumber != CARD_NUMBER_NOT_SET) {
        log_verbose(
            "ALSA card number '%d' explicitly specified by the user "
            "or already determined",
            gpConfiguration.iCardNumber
        );
        return BOOL_TRUE;
    }

    pFamily = find_device_family_by_id(gpConfiguration.iDeviceID);
    if (pFamily == NULL) {
        log_verbose(
            "gpConfiguration.iDeviceID has unsupported value '%d'",
            gpConfiguration.iDeviceID
        );
        return BOOL_FALSE;
    }

    return find_card_and_set_configuration(pFamily);
}

/* Determine the device ID and card number
 * if the user did not specify them.
 *
 * See the two helper functions:
 *
 * - ensure_device_id_is_set()
 * - ensure_card_number_is_set()
 *
 * for the details of the probing.
 *
 * Return ERR_OK if both the device ID and the card number
 * could be determined, otherwise return an error. */
static int ensure_device_id_and_card_number(void) {
    int bCardFound = BOOL_FALSE;

    bCardFound = ensure_device_id_is_set();
    if (BOOL_IS_FALSE(bCardFound)) {
        log_error("Cannot find an ALSA card matching the provided criteria");
        return ERR_ERROR_GENERIC;
    }

    bCardFound = ensure_card_number_is_set();
    if (BOOL_IS_FALSE(bCardFound)) {
        log_error(
            "Cannot find an ALSA card matching device id '0x%02X'",
            gpConfiguration.iDeviceID
        );
        return ERR_ERROR_GENERIC;
    }

    return ERR_OK;
}

/* Set the card hw string from the card number */
static void set_card_hw_string(void) {
    snprintf(
        gpConfiguration.szCardHw,
        CARD_HW_MAX_LENGTH,
        "hw:%d",
        gpConfiguration.iCardNumber
    );
}

/* Acquire an exclusive lock on the control device of the card,
 * so that only one instance at a time works on its control elements.
 * The lock is advisory: it does not affect other programs using the card.
 * It is released when ctl is closed or when the process ends.
 *
 * Return ERR_OK if the lock was acquired, or if it could not be attempted
 * (in the latter case a message is logged and the program runs without the lock);
 * return ERR_ERROR_CARD_LOCKED if another instance holds the lock. */
static int lock_card(snd_ctl_t *ctl) {
    struct pollfd stPollDescriptor;

    /* Get the file descriptor of the control device */
    memset(&stPollDescriptor, 0, sizeof(stPollDescriptor));
    if (
        (snd_ctl_poll_descriptors_count(ctl) != 1) ||
        (snd_ctl_poll_descriptors(ctl, &stPollDescriptor, 1) != 1)
    ) {
        log_info("Cannot get the file descriptor of the card: not locking it");
        return ERR_OK;
    }

    /* Try to take the lock, without waiting for it */
    if (ERR_SYSCALL_CODE_IS_ERROR(
        flock(stPollDescriptor.fd, LOCK_EX | LOCK_NB)
    )) {
        if (errno == EWOULDBLOCK) {
            /* the lock is held by another instance */
            return ERR_ERROR_CARD_LOCKED;
        }
        /* in all other cases (e.g., out of memory),
         * continue without the lock */
        log_info(
            "Cannot lock the card '%s': continuing anyway",
            strerror(errno))
        ;
    }
    return ERR_OK;
}


/* *************************************************************************
 * ALSA user-defined control elements helpers
 * ************************************************************************* */

/* Uninstall an ALSA user-defined control element (UDCE)
 * specified by name from the given card ctl. */
static int uninstall_alsa_udce_by_name(
    snd_ctl_t *ctl,
    const char *szName
) {
    snd_ctl_elem_id_t *id;
    snd_ctl_elem_id_alloca(&id);
    snd_ctl_elem_id_set_interface(id, SND_CTL_ELEM_IFACE_MIXER);
    snd_ctl_elem_id_set_name(id, szName);
    int iRet = ERR_OK;

    iRet = snd_ctl_elem_remove(ctl, id);
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_verbose("Unable to remove control with name '%s'", szName);
        return ERR_ERROR_GENERIC;
    }

    log_verbose("Removed control with name '%s'", szName);
    return ERR_OK;
}

/* Uninstall all ALSA user-defined control elements (UDCEs)
 * from the given card ctl. */
static void uninstall_all_alsa_udce_s(snd_ctl_t *ctl) {
    const char *gszUDCENames[] = {
        gpConfiguration.stLine12.szUDCEVolumeName,
        gpConfiguration.stLine12.szUDCESwitchName,
        gpConfiguration.stPhones34.szUDCEVolumeName,
        gpConfiguration.stPhones34.szUDCESwitchName
    };
    int iRemovedCount = 0;
    int iRet = ERR_OK;

    if (ctl == NULL) {
        return;
    }

    size_t cCount = sizeof(gszUDCENames) / sizeof(gszUDCENames[0]);
    for (size_t i = 0; i < cCount; i++) {
        iRet = uninstall_alsa_udce_by_name(ctl, gszUDCENames[i]);
        if (ERR_CODE_IS_OK(iRet)) {
            iRemovedCount += 1;
        }
    }
    log_verbose(
        "Removed %d out of %zu user-defined control element(s)",
        iRemovedCount,
        cCount
    );
}

/* Install a new control (identified by id and szName) on the card ctl.
 * The control is a boolean switch (mute) if bElementIsSwitch is true,
 * otherwise it is an integer value (volume). */
static int install_control_element(
    snd_ctl_t *ctl,
    snd_ctl_elem_id_t *id,
    const char *szName,
    int iInitialValue,
    int bElementIsSwitch
) {
    snd_ctl_elem_info_t *info = NULL;
    snd_ctl_elem_value_t *value = NULL;
    int iRet = ERR_OK;

    /* Set up element ID */
    snd_ctl_elem_info_alloca(&info);
    snd_ctl_elem_id_set_interface(id, SND_CTL_ELEM_IFACE_MIXER);
    snd_ctl_elem_id_set_name(id, szName);
    snd_ctl_elem_info_set_id(info, id);

    /* Create new control */
    if (BOOL_IS_TRUE(bElementIsSwitch)) {
        iRet = snd_ctl_add_boolean_elem_set(
            ctl,
            info,
            1,      /* element_count */
            1       /* member_count */
        );
    } else {
        iRet = snd_ctl_add_integer_elem_set(
            ctl,
            info,
            1,          /* element_count */
            1,          /* member_count */
            VOL_MIN,    /* min */
            VOL_MAX,    /* max */
            1           /* step */
        );
    }
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_error(
            "Failed to create control '%s': %s",
            szName,
            snd_strerror(iRet)
        );
        goto cleanup;
    }
    snd_ctl_elem_id_set_numid(id, 0);
    snd_ctl_elem_info_set_id(info, id);
    iRet = snd_ctl_elem_info(ctl, info);
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_error(
            "Cannot find the created control '%s': %s",
            szName,
            snd_strerror(iRet)
        );
        goto cleanup;
    }
    snd_ctl_elem_info_get_id(info, id);
    log_verbose(
        "Created the control element '%s' with numid '%u'",
        szName,
        snd_ctl_elem_id_get_numid(id)
    );

    /* Set the initial value */
    snd_ctl_elem_value_alloca(&value);
    snd_ctl_elem_value_set_id(value, id);
    if (BOOL_IS_TRUE(bElementIsSwitch)) {
        snd_ctl_elem_value_set_boolean(value, 0, iInitialValue);
    } else {
        snd_ctl_elem_value_set_integer(value, 0, iInitialValue);
    }
    iRet = snd_ctl_elem_write(ctl, value);
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_error(
            "Failed to set initial value of '%s': %s",
            szName,
            snd_strerror(iRet)
        );
        goto cleanup;
    }

    /* Unlock the control so other processes can write to it */
    iRet = snd_ctl_elem_unlock(ctl, id);
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_error(
            "Unlock of '%s' failed: %s",
            szName,
            snd_strerror(iRet)
        );
        goto cleanup;
    }

    iRet = ERR_OK;

cleanup:
    return iRet;
}

/* Attach dB metadata to the volume control element with the given id,
 * declaring that VOL_MIN corresponds to dMinDB and VOL_MAX to dMaxDB,
 * with a linear mapping in between, so that mixers can display dB values.
 *
 * Return ERR_OK on success, or the ALSA error code otherwise. */
static int set_volume_db_range(
    snd_ctl_t *ctl,
    snd_ctl_elem_id_t *id,
    const char *szName,
    double dMinDB,
    double dMaxDB
) {
    /* TLV layout: type, length of the data in bytes, then the data;
     * for DB_MINMAX the data is (min, max) in units of 0.01 dB */
    unsigned int puiTLV[] = {
        SND_CTL_TLVT_DB_MINMAX,
        2 * sizeof(unsigned int),
        (unsigned int)(int)lround(dMinDB * 100.0),
        (unsigned int)(int)lround(dMaxDB * 100.0),
    };

    int iRet = snd_ctl_elem_tlv_write(ctl, id, puiTLV);
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_error(
            "Failed to set the dB range of '%s': %s",
            szName,
            snd_strerror(iRet)
        );
        return iRet;
    }
    log_verbose(
        "Set the dB range of '%s' to [%0.1f, %0.1f] dB",
        szName,
        dMinDB,
        dMaxDB
    );
    return ERR_OK;
}

/* read the value of an ALSA user-defined control element */
static int read_alsa_udce_value(
    snd_ctl_t *ctl,
    snd_ctl_elem_id_t *id,
    snd_ctl_elem_value_t **pValue
) {
    int iRet = ERR_OK;
    if (pValue == NULL) {
        return ERR_ERROR_GENERIC;
    }
    if (*pValue == NULL) {
        return ERR_ERROR_GENERIC;
    }
    snd_ctl_elem_value_set_id(*pValue, id);
    iRet = snd_ctl_elem_read(ctl, *pValue);
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        return ERR_ERROR_GENERIC;
    }
    return ERR_OK;
}

/* read the integer value of an ALSA user-defined control element */
static int read_alsa_udce_integer_value(
    snd_ctl_t *ctl,
    snd_ctl_elem_id_t *id,
    int *piValue
) {
    int iRet = ERR_OK;

    snd_ctl_elem_value_t *value = NULL;
    snd_ctl_elem_value_alloca(&value);
    iRet = read_alsa_udce_value(ctl, id, &value);
    if (ERR_CODE_IS_ERROR(iRet)) {
        log_error(
            "Unable to read ALSA user-defined control element integer value"
        );
        return iRet;
    }

    /* idx=0 is the index of the value in the control element */
    *piValue = snd_ctl_elem_value_get_integer(value, 0);

    log_verbose("Read integer value %d", *piValue);
    return iRet;
}

/* read the boolean value of an ALSA user-defined control element */
static int read_alsa_udce_boolean_value(
    snd_ctl_t *ctl,
    snd_ctl_elem_id_t *id,
    int *pbValue
) {
    int iRet = ERR_OK;

    snd_ctl_elem_value_t *value = NULL;
    snd_ctl_elem_value_alloca(&value);
    iRet = read_alsa_udce_value(ctl, id, &value);
    if (ERR_CODE_IS_ERROR(iRet)) {
        log_error(
            "Unable to read ALSA user-defined control element boolean value"
        );
        return iRet;
    }

    /* idx=0 is the index of the value in the control element */
    *pbValue = (
        (snd_ctl_elem_value_get_boolean(value, 0) ? BOOL_TRUE : BOOL_FALSE)
    );

    log_verbose("Read boolean value %d", *pbValue);
    return iRet;
}

/* Check if an event is generated by the given control element */
static int is_event_from_udce(snd_ctl_event_t *event, snd_ctl_elem_id_t *id) {
    unsigned int uNumID = snd_ctl_elem_id_get_numid(id);

    if (uNumID != 0) {
        return (
            (snd_ctl_event_elem_get_numid(event) == uNumID) ? BOOL_TRUE : BOOL_FALSE
        );
    }

    return (
        (snd_ctl_event_elem_get_interface(event) == snd_ctl_elem_id_get_interface(id)) &&
        (strcmp(snd_ctl_event_elem_get_name(event), snd_ctl_elem_id_get_name(id)) == 0)
    ) ? BOOL_TRUE : BOOL_FALSE;
}

/* Check if an event is generated by the given output control */
static int is_event_from_output_control(
    snd_ctl_event_t *event,
    OutputControl *pOutputControl
) {
    if (
        (pOutputControl == NULL) ||
        (BOOL_IS_FALSE(pOutputControl->bInitialized))
    ) {
        /* output control is not initialized, exit immediately with false */
        return BOOL_FALSE;
    }
    return (
        BOOL_IS_TRUE(is_event_from_udce(event, pOutputControl->pVolumeID)) ||
        BOOL_IS_TRUE(is_event_from_udce(event, pOutputControl->pSwitchID))
    ) ? BOOL_TRUE : BOOL_FALSE;
}


/* *************************************************************************
 * MIDI helpers
 * ************************************************************************* */

/* Check if the given szMIDIDevice can be opened:
 * if so, return true; otherwise return false. */
static int is_valid_midi_device(const char *szMIDIDevice) {
    int iRet = ERR_OK;
    snd_rawmidi_t *midi = NULL;

    log_verbose("Check if MIDI device '%s' is valid", szMIDIDevice);
    /* NOTE: the flag SND_RAWMIDI_NONBLOCK prevents interfering
     *       with other processes that might be using the MIDI device
     *       being probed. */
    iRet = snd_rawmidi_open(NULL, &midi, szMIDIDevice, SND_RAWMIDI_NONBLOCK);
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_verbose("MIDI device '%s' is NOT valid", szMIDIDevice);
        return BOOL_FALSE;
    }

    snd_rawmidi_close(midi);
    log_verbose("MIDI device '%s' is valid", szMIDIDevice);
    return BOOL_TRUE;
}

/* Enumerate the MIDI output ports of the given iCardNumber X,
 * as reported by ALSA, in the form hw:X,device,subdevice.
 *
 * Return true if at least one MIDI output port is found, and false otherwise.
 *
 * If bFirstOnly is true, copy the first port found into szFoundMIDIDevice
 * (of size cbFoundMIDIDevice bytes) and return;
 * if false, print (MIDI Device, Card Name) for all the ports found;
 * szFoundMIDIDevice is not used and can be NULL. */
static int probe_midi_devices_for_card(
    int iCardNumber,
    const char *szCardName,
    int bFirstOnly,
    char *szFoundMIDIDevice,
    size_t cbFoundMIDIDevice
) {
    char szCardHw[CARD_HW_MAX_LENGTH];
    char szMIDIDevice[MIDI_DEVICE_MAX_LENGTH];
    snd_ctl_t *ctl = NULL;
    snd_rawmidi_info_t *info = NULL;
    int iDevice = -1;
    int bFound = BOOL_FALSE;

    snprintf(szCardHw, sizeof(szCardHw), "hw:%d", iCardNumber);
    if (ERR_ALSA_CODE_IS_ERROR(snd_ctl_open(&ctl, szCardHw, 0))) {
        log_verbose(
            "Cannot open ALSA card '%s' to enumerate its MIDI devices",
            szCardHw
        );
        return BOOL_FALSE;
    }

    snd_rawmidi_info_alloca(&info);
    while (
        (! ERR_ALSA_CODE_IS_ERROR(
            snd_ctl_rawmidi_next_device(ctl, &iDevice))
        ) &&
        (iDevice >= 0)
    ) {
        /* this program only writes to the MIDI device: look at output ports */
        snd_rawmidi_info_set_device(info, (unsigned int)iDevice);
        snd_rawmidi_info_set_subdevice(info, 0);
        snd_rawmidi_info_set_stream(info, SND_RAWMIDI_STREAM_OUTPUT);
        if (ERR_ALSA_CODE_IS_ERROR(snd_ctl_rawmidi_info(ctl, info))) {
            /* this device has no output ports */
            continue;
        }

        unsigned int cSubdevices = snd_rawmidi_info_get_subdevices_count(info);
        for (unsigned int j = 0; j < cSubdevices; j++) {
            snprintf(
                szMIDIDevice,
                sizeof(szMIDIDevice),
                "hw:%d,%d,%u",
                iCardNumber,
                iDevice,
                j
            );
            bFound = BOOL_TRUE;
            if (BOOL_IS_TRUE(bFirstOnly)) {
                safe_strncpy(szFoundMIDIDevice, szMIDIDevice, cbFoundMIDIDevice);
                goto cleanup;
            }
            fprintf(stdout, "%s\t%s\n", szMIDIDevice, szCardName);
        }
    }

cleanup:
    snd_ctl_close(ctl);
    return bFound;
}

/* Ensure that gpConfiguration.szMIDIDevice holds valid a MIDI device
 * (e.g., "hw:0,0,0"), possibly autodetecting it if not explicitly specified.
 *
 * Return ERR_OK if a valid MIDI device is found, or an error otherwise. */
static int ensure_midi_device(void) {
    if (
        strncmp(
            gpConfiguration.szMIDIDevice,
            MIDI_DEVICE_AUTODETECT,
            MIDI_DEVICE_MAX_LENGTH
        ) != 0
    ) {
        log_verbose(
            "Check if MIDI device '%s' for card number '%d' is valid",
            gpConfiguration.szMIDIDevice,
            gpConfiguration.iCardNumber
        );

        if (BOOL_IS_TRUE(is_valid_midi_device(gpConfiguration.szMIDIDevice))) {
            return ERR_OK;
        }

        return ERR_ERROR_GENERIC;
    }

    log_verbose(
        "Autodetect MIDI device for card number '%d'",
        gpConfiguration.iCardNumber
    );
    if (BOOL_IS_TRUE(probe_midi_devices_for_card(
        gpConfiguration.iCardNumber,
        NULL,
        BOOL_TRUE,
        gpConfiguration.szMIDIDevice,
        sizeof(gpConfiguration.szMIDIDevice)
    ))) {
        return ERR_OK;
    }

    return ERR_ERROR_GENERIC;
}

/* Print the list of MIDI devices as a table
 * with colums (MIDI Device, Card Name). */
static void print_midi_devices(void) {
    int iCard = -1;
    char *szCardName;

    fprintf(stdout, "MIDI Device\tCard Name\n");
    while ((! ERR_ALSA_CODE_IS_ERROR(snd_card_next(&iCard))) && (iCard >= 0)) {
        if (ERR_ALSA_CODE_IS_ERROR(snd_card_get_name(iCard, &szCardName))) {
            /* ignore error and continue looping over the available cards */
            continue;
        }
        if (szCardName == NULL) {
            continue;
        }
        probe_midi_devices_for_card(iCard, szCardName, BOOL_FALSE, NULL, 0);
        free(szCardName);
    }
}

/* Convert the given volume value (in [VOL_MIN, VOL_MAX])
 * to a dB value (in [dVolumeMinDB, dVolumeMaxDB]), with a linear mapping. */
static double convert_volume_control_value_to_db(
    int iVolume,
    double dVolumeMinDB,
    double dVolumeMaxDB
) {
    return dVolumeMinDB + ((dVolumeMaxDB - dVolumeMinDB) * iVolume) / VOL_MAX;
}

/* Convert the given volume value in dB to the corresponding two bytes
 * that can be sent to the RME ADI-2 device via MIDI SysEx
 * to set that volume. */
static void convert_db_value_to_sysex_bytes(
    double dValueDB,
    unsigned char *pchHigh,
    unsigned char *pchLow
) {
    int raw = (
        RME_VALUE_RAW_VOLUME_OFFSET
        + (int)lround(dValueDB * RME_VALUE_RAW_VOLUME_MULTIPLIER)
    );

    /* Ensure the raw value is in the allowed range */
    if (raw < RME_VALUE_RAW_VOLUME_MIN) {
        raw = RME_VALUE_RAW_VOLUME_MIN;
    }
    if (raw > RME_VALUE_RAW_VOLUME_MAX) {
        raw = RME_VALUE_RAW_VOLUME_MAX;
    }

    /* Assign to the two byte output arguments.
     *
     * NOTE: the following masks are CORRECT,
     *       in particular the computation of pchHigh:
     *       positive dB values wrap to 00 xx
     *       as the 12-bit encoding requires. */
    *pchHigh = (raw >> 7) & 0x1F;
    *pchLow = raw & 0x7F;
}

/* Send an absolute dB level to ADI-2 via MIDI SysEx */
static int send_db(
    snd_rawmidi_t *midi,
    unsigned char chRMEDeviceID,
    unsigned char chRMEOutput,
    double dValueDB
) {
    unsigned char chHighByte = 0;
    unsigned char chLowByte = 0;
    convert_db_value_to_sysex_bytes(dValueDB, &chHighByte, &chLowByte);

    /* Example: set -10.0 dB on line 1/2 on RME ADI 2/4 PRO SE

       F0 00 20 0D 73 02 1B 1F 1C F7
       -- -------- -- -- -- ----- --
       ^  ^        ^  ^  ^  ^     ^
       |  |        |  |  |  |     |
       |  |        |  |  |  |     +- SysEx end (0xF7)
       |  |        |  |  |  +- -10 db
       |  |        |  |  +- line 1/2 (0x1B)
       |  |        |  +- set (0x02)
       |  |        +- ADI 2/4 PRO SE (0x73)
       |  +- RME ID (0x00 0x20 0x0D)
       +- SysEx start (0xF0)

    */
    unsigned char pchSysEx[] = {
        RME_SYSEX_START,                /* SysEx start */
        RME_SYSEX_MANUFACTURER_ID_0,    /* RME manufacturer ID */
        RME_SYSEX_MANUFACTURER_ID_1,
        RME_SYSEX_MANUFACTURER_ID_2,
        chRMEDeviceID,                  /* Device ID */
        RME_SYSEX_COMMAND_SET,          /* Command: set value */
        chRMEOutput,                    /* Parameter: output (line12 or phones34) */
        chHighByte,                     /* Value: volume bytes */
        chLowByte,
        RME_SYSEX_END                   /* SysEx end */
    };

    log_verbose(
        "WRITE MIDI SysEx: "
        "%02X %02X %02X %02X %02X %02X %02X %02X %02X %02X"
        " (volume: %.1f dB, output: %s)",
        pchSysEx[0], pchSysEx[1], pchSysEx[2], pchSysEx[3], pchSysEx[4],
        pchSysEx[5], pchSysEx[6], pchSysEx[7], pchSysEx[8], pchSysEx[9],
        dValueDB,
        (chRMEOutput == RME_PARAM_LINE) ? "line12" : "phones34"
    );

    ssize_t cbWritten = snd_rawmidi_write(midi, pchSysEx, sizeof(pchSysEx));
    if (ERR_ALSA_CODE_IS_ERROR(cbWritten)) {
        log_error("WRITE MIDI SysEx failed: %s", snd_strerror(cbWritten));
        return ERR_ERROR_GENERIC;
    }
    return ERR_OK;
}

/* Send control value as volume to ADI-2 */
static int send_volume(
    snd_rawmidi_t *midi,
    unsigned char chRMEDeviceID,
    unsigned char chRMEOutput,
    int iValue,
    double dVolumeMinDB,
    double dVolumeMaxDB
) {
    double dValueDB = 0;
    int iRet = ERR_OK;

    dValueDB = convert_volume_control_value_to_db(
        iValue,
        dVolumeMinDB,
        dVolumeMaxDB
    );
    iRet = send_db(midi, chRMEDeviceID, chRMEOutput, dValueDB);
    if (ERR_CODE_IS_OK(iRet)) {
        log_info(
            "SET volume %d == %.1f dB on %s",
            iValue,
            dValueDB,
            (chRMEOutput == RME_PARAM_LINE) ? "line12" : "phones34"
        );
    } else {
        log_error(
            "SET volume %d == %0.1f dB on %s failed: error %d",
            iValue,
            dValueDB,
            (chRMEOutput == RME_PARAM_LINE) ? "line12" : "phones34",
            iRet
        );
    }
    return iRet;
}

/* Send mute on/off command to ADI-2 via MIDI SysEx */
static int send_mute(
    snd_rawmidi_t *midi,
    unsigned char chRMEDeviceID,
    unsigned char chRMEOutput,
    unsigned char chRMEValueMute
) {
    /* Example: mute line 1/2 on RME ADI 2/4 PRO SE

       F0 00 20 0D 73 02 1B 60 01 F7
       -- -------- -- -- -- -- -- --
       ^  ^        ^  ^  ^  ^  ^  ^
       |  |        |  |  |  |  |  |
       |  |        |  |  |  |  |  +- SysEx end (0xF7)
       |  |        |  |  |  |  +- mute on (0x01)
       |  |        |  |  |  +- mute parameter (0x60)
       |  |        |  |  +- line 1/2 (0x1B)
       |  |        |  +- set (0x02)
       |  |        +- ADI 2/4 PRO SE (0x73)
       |  +- RME ID (0x00 0x20 0x0D)
       +- SysEx start (0xF0)

    */
    unsigned char pchSysEx[] = {
        RME_SYSEX_START,                /* SysEx start */
        RME_SYSEX_MANUFACTURER_ID_0,    /* RME manufacturer ID */
        RME_SYSEX_MANUFACTURER_ID_1,
        RME_SYSEX_MANUFACTURER_ID_2,
        chRMEDeviceID,                  /* Device ID */
        RME_SYSEX_COMMAND_SET,          /* Command: set value */
        chRMEOutput,                    /* Parameter: output (line12 or phones34) */
        RME_PARAM_MUTE,                 /* Parameter: mute */
        chRMEValueMute,                 /* Value: RME_VALUE_MUTE_OFF or RME_VALUE_MUTE_ON */
        RME_SYSEX_END                   /* SysEx end */
    };

    log_verbose(
        "WRITE MIDI SysEx: "
        "%02X %02X %02X %02X %02X %02X %02X %02X %02X %02X"
        " (mute: %s, output: %s)",
        pchSysEx[0], pchSysEx[1], pchSysEx[2], pchSysEx[3], pchSysEx[4],
        pchSysEx[5], pchSysEx[6], pchSysEx[7], pchSysEx[8], pchSysEx[9],
        (chRMEValueMute == RME_VALUE_MUTE_ON ? "on" : "off"),
        (chRMEOutput == RME_PARAM_LINE) ? "line12" : "phones34"
    );

    ssize_t cbWritten = snd_rawmidi_write(midi, pchSysEx, sizeof(pchSysEx));
    if (ERR_ALSA_CODE_IS_ERROR(cbWritten)) {
        log_error("WRITE MIDI SysEx failed: %s", snd_strerror(cbWritten));
        return ERR_ERROR_GENERIC;
    } else {
        log_info(
            "SET mute %s on %s",
            (chRMEValueMute == RME_VALUE_MUTE_ON ? "on" : "off"),
            (chRMEOutput == RME_PARAM_LINE) ? "line12" : "phones34"
        );
    }
    return ERR_OK;
}


/* *************************************************************************
 * Output Controls
 * ************************************************************************* */

static void free_output_control(OutputControl *pOutputControl) {
    if (!((pOutputControl) && (BOOL_IS_TRUE(pOutputControl->bInitialized)))) {
        return;
    }

    if (pOutputControl->pVolumeID) {
        snd_ctl_elem_id_free(pOutputControl->pVolumeID);
        pOutputControl->pVolumeID = NULL;
    }
    if (pOutputControl->pSwitchID) {
        snd_ctl_elem_id_free(pOutputControl->pSwitchID);
        pOutputControl->pSwitchID = NULL;
    }
    pOutputControl->bInitialized = BOOL_FALSE;
}

static void save_volume_switch_values(OutputControl *pOutputControl) {
    pOutputControl->iVolumeLast = pOutputControl->iVolume;
    pOutputControl->bSwitchLast = pOutputControl->bSwitch;
}

static int control_has_new_state(OutputControl *pOutputControl) {
    return (
        (pOutputControl->iVolume != pOutputControl->iVolumeLast) ||
        (pOutputControl->bSwitch != pOutputControl->bSwitchLast)
    ) ? BOOL_TRUE : BOOL_FALSE;
}

static int init_output_control(
    snd_ctl_t *ctl,
    unsigned char chRMEDeviceID,
    OutputParameters *pOutputParameters,
    OutputControl *pOutputControl
) {
    int iRet = ERR_OK;

    if (BOOL_IS_FALSE(pOutputParameters->bControl)) {
        /* do not add controls for this output, exit immediately */
        goto cleanup;
    }

    pOutputControl->chRMEDeviceID = chRMEDeviceID;
    pOutputControl->chRMEOutput = pOutputParameters->chRMEOutput;

    /* set the initial values for bSwitch, iVolume, bSwitchLast, iVolumeLast */
    pOutputControl->iVolume = pOutputParameters->iStartupVolume;
    pOutputControl->bSwitch = pOutputParameters->bStartupSwitch;
    save_volume_switch_values(pOutputControl);

    /* set the min and max volume DB */
    pOutputControl->dVolumeMinDB = pOutputParameters->dMinDB;
    pOutputControl->dVolumeMaxDB = pOutputParameters->dMaxDB;

    /* copy the UDCE names, they will be used for logging and querying */
    safe_strncpy(
        pOutputControl->szUDCEVolumeName,
        pOutputParameters->szUDCEVolumeName,
        UDCE_NAME_MAX_LENGTH
    );
    safe_strncpy(
        pOutputControl->szUDCESwitchName,
        pOutputParameters->szUDCESwitchName,
        UDCE_NAME_MAX_LENGTH
    );

    /* Allocate and create volume UDCE */
    iRet = snd_ctl_elem_id_malloc(&(pOutputControl->pVolumeID));
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_error(
            "Cannot allocate volume UDCE '%s'",
            pOutputControl->szUDCEVolumeName
        );
        iRet = ERR_ERROR_GENERIC;
        goto cleanup;
    }
    iRet = install_control_element(
        ctl,
        pOutputControl->pVolumeID,
        pOutputControl->szUDCEVolumeName,
        pOutputControl->iVolume,
        BOOL_FALSE
    );
    if (ERR_CODE_IS_ERROR(iRet)) {
        log_error(
            "Cannot add volume UDCE '%s'",
            pOutputControl->szUDCEVolumeName
        );
        goto cleanup;
    }

    /* Add the dB metadata to the volume UDCE, if requested.
     *
     * NOTE: a failure is logged but it is not fatal,
     *       since the controls work without the dB metadata. */
    if (BOOL_IS_TRUE(gpConfiguration.bAddDBMetadata)) {
        (void)set_volume_db_range(
            ctl,
            pOutputControl->pVolumeID,
            pOutputControl->szUDCEVolumeName,
            pOutputControl->dVolumeMinDB,
            pOutputControl->dVolumeMaxDB
        );
    }

    /* Allocate and create switch UDCE */
    iRet = snd_ctl_elem_id_malloc(&(pOutputControl->pSwitchID));
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_error(
            "Cannot allocate switch UDCE '%s'",
            pOutputControl->szUDCESwitchName
        );
        iRet = ERR_ERROR_GENERIC;
        goto cleanup;
    }
    iRet = install_control_element(
        ctl,
        pOutputControl->pSwitchID,
        pOutputControl->szUDCESwitchName,
        pOutputControl->bSwitch,
        BOOL_TRUE
    );
    if (ERR_CODE_IS_ERROR(iRet)) {
        log_error(
            "Cannot add switch UDCE '%s'",
            pOutputControl->szUDCESwitchName
        );
        goto cleanup;
    }

    pOutputControl->bInitialized = BOOL_TRUE;

    iRet = ERR_OK;

cleanup:

    if (ERR_CODE_IS_ERROR(iRet)) {
        if (pOutputControl->pVolumeID) {
            snd_ctl_elem_id_free(pOutputControl->pVolumeID);
            pOutputControl->pVolumeID = NULL;
        }
        if (pOutputControl->pSwitchID) {
            snd_ctl_elem_id_free(pOutputControl->pSwitchID);
            pOutputControl->pSwitchID = NULL;
        }
    }

    return iRet;
}


/* *************************************************************************
 * Monitor Loop
 * ************************************************************************* */

/* Signal handler for the monitor loop */
static void monitor_loop_signal_handler(int iSignal) {
    (void)iSignal;
    gbServiceIsRunning = (sig_atomic_t)BOOL_FALSE;
}

/* Validate the value of a volume UDCE,
 * returning true if OK, and false otherwise */
static int validate_volume_value(int iVolume) {
    /* NOTE: for unknown reasons, sometimes the first time
     *       the volume value is read, it returns an invalid value */
    if ((iVolume < VOL_MIN) || (iVolume > VOL_MAX)) {
        log_verbose(
            "Invalid value '%d' for the volume, ignoring it",
            iVolume
        );
        return BOOL_FALSE;
    }
    return BOOL_TRUE;
}

/* Validate the value of a switch UDCE,
 * returning true if OK, and false otherwise */
static int validate_switch_value(int bSwitch) {
    /* Check explicitly != BOOL_TRUE, BOOL_FALSE instead of using
     * BOOL_IS_* macros, to ensure only the canonical values are read */
    if ((bSwitch != BOOL_TRUE) && (bSwitch != BOOL_FALSE)) {
        log_verbose(
            "Invalid value '%d' for the switch, ignoring it",
            bSwitch
        );
        return BOOL_FALSE;
    }
    return BOOL_TRUE;
}

/* Apply the current state (volume, mute) to the MIDI device */
static void apply_state(
    snd_rawmidi_t *midi,
    OutputControl *pOutputControl
) {
    if (
        (pOutputControl == NULL) ||
        (BOOL_IS_FALSE(pOutputControl->bInitialized))
    ) {
        /* output control is not initialized, exit immediately */
        return;
    }

    /* NOTE: here we ignore errors from the send_() functions */
    if (BOOL_IS_TRUE(pOutputControl->bSwitch)) {
        /* UDCE is enabled (mute off): send mute off and volume value */
        send_mute(
            midi,
            pOutputControl->chRMEDeviceID,
            pOutputControl->chRMEOutput,
            RME_VALUE_MUTE_OFF
        );
        send_volume(
            midi,
            pOutputControl->chRMEDeviceID,
            pOutputControl->chRMEOutput,
            pOutputControl->iVolume,
            pOutputControl->dVolumeMinDB,
            pOutputControl->dVolumeMaxDB
        );
    } else {
        /* UDCE is disabled (mute on): send mute on */
        send_mute(
            midi,
            pOutputControl->chRMEDeviceID,
            pOutputControl->chRMEOutput,
            RME_VALUE_MUTE_ON
        );
    }
}

/* Monitor loop (main service loop) */
static int monitor_loop(
    snd_ctl_t *ctl,
    snd_rawmidi_t *midi,
    OutputControl *pOutputControls[],
    size_t cOutputControls
) {
    int iPollDescriptorsCount = 0;
    int iPollDescriptorsReadCount = 0;
    int iRet = ERR_OK;
    int iPollErrno = 0;
    int iVolumeNewValue = 0;
    int bSwitchNewValue = 0;
    unsigned short usRevents = 0;
    unsigned int uEventMask = 0;
    OutputControl *pEventFrom = NULL;
    snd_ctl_event_t *event = NULL;
    sigset_t stSignalsToBlock;
    sigset_t stOriginalMask;

    /* Signals that stop the service, see the signal handler */
    sigemptyset(&stSignalsToBlock);
    sigaddset(&stSignalsToBlock, SIGINT);
    sigaddset(&stSignalsToBlock, SIGTERM);

    /* Allocate stack memory for the event */
    snd_ctl_event_alloca(&event);

    /* Read events in non-blocking mode, so that ppoll() is the only place
     * where the monitor loop waits */
    iRet = snd_ctl_nonblock(ctl, 1);
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_error("Cannot set non-blocking mode: %s", snd_strerror(iRet));
        return ERR_ERROR_GENERIC;
    }

    /* Subscribe to control events */
    iRet = snd_ctl_subscribe_events(ctl, 1);
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_error("Cannot subscribe to events: %s", snd_strerror(iRet));
        return ERR_ERROR_GENERIC;
    }

    /* Get poll descriptors */
    iPollDescriptorsCount = snd_ctl_poll_descriptors_count(ctl);
    if (iPollDescriptorsCount < 1) {
        log_error("Invalid poll descriptor count: %d", iPollDescriptorsCount);
        return ERR_ERROR_GENERIC;
    }
    struct pollfd pPollDescriptors[iPollDescriptorsCount];
    memset(pPollDescriptors, 0, sizeof(pPollDescriptors));
    iPollDescriptorsReadCount = snd_ctl_poll_descriptors(ctl, pPollDescriptors, iPollDescriptorsCount);
    if (iPollDescriptorsReadCount != iPollDescriptorsCount) {
        log_error(
            "Not all poll descriptors were read. Expected '%d' but got '%d'.",
            iPollDescriptorsCount,
            iPollDescriptorsReadCount
        );
        return ERR_ERROR_GENERIC;
    }

    /* Send initial state */
    for (size_t i = 0; i < cOutputControls; i++) {
        /* TODO implement a real MIDI SysEx read of mute and volume state */
        apply_state(midi, pOutputControls[i]);
    }
    for (size_t i = 0; i < cOutputControls; i++) {
        if (BOOL_IS_TRUE(pOutputControls[i]->bInitialized)) {
            log_info(
                "Monitoring ALSA user-defined control elements "
                "'%s' and '%s' for changes",
                pOutputControls[i]->szUDCEVolumeName,
                pOutputControls[i]->szUDCESwitchName
            );
        }
    }

    /* gbServiceIsRunning can be set to false by the signal handler,
     * interrupting the monitor loop */
    for (;;) {

        /* Block the termination signals while testing the flag:
         * a signal arriving from here on stays pending until ppoll(),
         * which unblocks it atomically as it starts waiting,
         * so it cannot be missed. */
        sigprocmask(SIG_BLOCK, &stSignalsToBlock, &stOriginalMask);
        if (BOOL_IS_FALSE(gbServiceIsRunning)) {
            sigprocmask(SIG_SETMASK, &stOriginalMask, NULL);
            break;
        }

        /* Wait for the next event or signal,
         * then restore the signal mask, so that the rest of the loop
         * runs with the termination signals unblocked.
         * errno is saved first, since sigprocmask() might change it. */
        iRet = ppoll(
            pPollDescriptors,
            (nfds_t)iPollDescriptorsCount,
            NULL,
            &stOriginalMask
        );
        iPollErrno = errno;
        sigprocmask(SIG_SETMASK, &stOriginalMask, NULL);

        if (ERR_SYSCALL_CODE_IS_ERROR(iRet)) {
            /* ppoll returned an error: inspect its errno */
            if (iPollErrno == EINTR) {
                /* system call ppoll interrupted by a signal:
                 * test the flag again  */
                continue;
            }
            /* in all other cases (EFAULT, EINVAL, ENOMEM), error out */
            log_error("Event poll error: %s", strerror(iPollErrno));
            return ERR_ERROR_EVENT_POLL;
        }

        /* Check poll result */
        iRet = snd_ctl_poll_descriptors_revents(
            ctl,
            pPollDescriptors,
            iPollDescriptorsCount,
            &usRevents
        );
        if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
            /* usRevents was not set: error out */
            log_error("Cannot get the poll events: %s", snd_strerror(iRet));
            return ERR_ERROR_EVENT_POLL;
        }
        if (usRevents & (POLLERR | POLLHUP | POLLNVAL)) {
            /* The ALSA card was disconnected and/or powered off:
             * error out so that the service terminates
             * the current execution.
             * If run by systemd, a new execution can be attempted,
             * in case the ALSA card returns available later. */
            log_error("The ALSA card was disconnected");
            return ERR_ERROR_CARD_DISCONNECTED;
        }
        if (!(usRevents & POLLIN)) {
            /* no data to be read:
             * evaluates the loop condition again  */
            continue;
        }
        /* POLLIN is set: there is at least one event to be read,
         * all the pending events are drained below */

        /* Read all the pending events */
        while (BOOL_IS_TRUE(gbServiceIsRunning)) {
            iRet = snd_ctl_read(ctl, event);
            if ((iRet == 0) || (iRet == -EAGAIN) || (iRet == -EINTR)) {
                /* no more pending events, or interrupted by a signal:
                 * go back to the outer loop */
                break;
            }
            if (iRet == -ENODEV) {
                /* same as the POLLERR | POLLHUP | POLLNVAL case above */
                log_error("The ALSA card was disconnected");
                return ERR_ERROR_CARD_DISCONNECTED;
            }
            if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
                log_error("Cannot read control event: %s", snd_strerror(iRet));
                return ERR_ERROR_GENERIC;
            }

            pEventFrom = NULL;

            /* Check if the event is from a control element */
            if (snd_ctl_event_get_type(event) != SND_CTL_EVENT_ELEM) {
                /* evaluate next event */
                continue;
            }

            /* Check if the event belongs to one of the output controls */
            for (size_t i = 0; i < cOutputControls; i++) {
                if (BOOL_IS_TRUE(
                    is_event_from_output_control(event, pOutputControls[i])
                )) {
                    pEventFrom = pOutputControls[i];
                    break;
                }
            }
            if (pEventFrom == NULL) {
                /* evaluate next event */
                continue;
            }

            /* Check the nature of the event.
             *
             * NOTE: SND_CTL_EVENT_MASK_REMOVE is all bits set, so it must be
             *       compared for equality, before testing individual bits. */
            uEventMask = snd_ctl_event_elem_get_mask(event);
            if (uEventMask == SND_CTL_EVENT_MASK_REMOVE) {
                /* One of the control elements was removed,
                 * for instance by another instance or by --uninstall:
                 * error out so that the service terminates
                 * the current execution. */
                log_error(
                    "The control element '%s' was removed",
                    snd_ctl_event_elem_get_name(event)
                );
                return ERR_ERROR_CONTROL_REMOVED;
            }
            if (!(uEventMask & SND_CTL_EVENT_MASK_VALUE)) {
                /* not a value change (e.g., info or TLV change): skip it */
                log_verbose(
                    "Ignoring event with mask '0x%X' on control element '%s'",
                    uEventMask,
                    snd_ctl_event_elem_get_name(event)
                );
                continue;
            }

            /* Read the new values for volume and switch */
            iRet = read_alsa_udce_integer_value(
                ctl,
                pEventFrom->pVolumeID,
                &iVolumeNewValue
            );
            if (ERR_CODE_IS_ERROR(iRet)) {
                log_error("Unable to read the value of the volume");
                return iRet;
            }
            iRet = read_alsa_udce_boolean_value(
                ctl,
                pEventFrom->pSwitchID,
                &bSwitchNewValue
            );
            if (ERR_CODE_IS_ERROR(iRet)) {
                log_error("Unable to read the value of the mute switch");
                return iRet;
            }

            /* Validate the new values and apply them */
            if (BOOL_IS_TRUE(validate_volume_value(iVolumeNewValue))) {
                pEventFrom->iVolume = iVolumeNewValue;
            }
            if (BOOL_IS_TRUE(validate_switch_value(bSwitchNewValue))) {
                pEventFrom->bSwitch = bSwitchNewValue;
            }
            if (BOOL_IS_TRUE(control_has_new_state(pEventFrom))) {
                apply_state(midi, pEventFrom);
                save_volume_switch_values(pEventFrom);
            }

        } /* end of inner while reading all the pending events */

    } /* end of outer for (;;), left when gbServiceIsRunning is false */

    return ERR_OK;
}


/* *************************************************************************
 * CLI Helpers
 * ************************************************************************* */

/* Return true if at least one output is selected
 * (that is, at most one of --no-line12 and --no-phones34 was provided),
 * and false otherwise. */
static int validate_no_output_options(void) {
    if (
        BOOL_IS_TRUE(gpConfiguration.stLine12.bControl) ||
        BOOL_IS_TRUE(gpConfiguration.stPhones34.bControl)
    ) {
        return BOOL_TRUE;
    }
    log_error(
        "Options '--no-line12' and '--no-phones34' "
        "cannot be both specified at the same time"
    );
    return BOOL_FALSE;
}

/* Return true if the device ID in the configuration is supported
 * (or was not set), and false otherwise. */
static int validate_device_id(int bDeviceIDWasSet) {
    int iDeviceID = gpConfiguration.iDeviceID;
    if (BOOL_IS_TRUE(
        ((BOOL_IS_FALSE(bDeviceIDWasSet)) && (iDeviceID == DEVICE_ID_NOT_SET)) ||
        (find_device_family_by_id(iDeviceID) != NULL)
    )) {
        return BOOL_TRUE;
    }
    log_error("Invalid device ID: '0x%02X'", iDeviceID);
    return BOOL_FALSE;
}

/* Return true if the device name in the configuration is supported
 * (or it was not set), and false otherwise. */
static int validate_device_name(void) {
    const char *szDeviceName = gpConfiguration.szDeviceName;
    if (
        (BOOL_IS_TRUE(device_name_is_autodetect(szDeviceName))) ||
        (find_device_family_by_name(szDeviceName) != NULL)
    ) {
        return BOOL_TRUE;
    }
    log_error("Invalid device name: '%s'", gpConfiguration.szDeviceName);
    return BOOL_FALSE;
}

/* Return true if the MIDI device in the configuration is supported
 * (or it was not set), and false otherwise. */
static int validate_midi_device(void) {
    /* NOTE: for now only check if the string is not empty;
     *       not checking if szMIDIDevice is in the form "hw:X[,Y[,Z]]"
     *       since the value might be provided by the user and
     *       it is not clear that that form is the only one accepted by ALSA. */
    const char *szMIDIDevice = gpConfiguration.szMIDIDevice;
    size_t cbMIDIDevice = sizeof(gpConfiguration.szMIDIDevice);
    if (BOOL_IS_TRUE(strnlen(szMIDIDevice, cbMIDIDevice) > 0)) {
        return BOOL_TRUE;
    }
    log_error("Invalid midi device: '%s'", gpConfiguration.szMIDIDevice);
    return BOOL_FALSE;
}

/* Return true if the value of --add-db-metadata in the configuration
 * is a valid boolean value, and false otherwise. */
static int validate_add_db_metadata(void) {
    if (BOOL_IS_VALID(gpConfiguration.bAddDBMetadata)) {
        return BOOL_TRUE;
    }
    log_error(
        "Invalid value for option '--add-db-metadata': '%d'",
        gpConfiguration.bAddDBMetadata
    );
    return BOOL_FALSE;
}

/* Return true if the line12/phones34 initial raw volume values
 * in the configuration are supported (or they were not set),
 * and false otherwise. */
static int validate_initial_raw_volume_value(int iVolume, const char *szOption) {
    if (
        /* to be uncommented when read state from device is implemented */
        /* (iVolume == INITIAL_VOLUME_VALUE_NOT_SET) || */
        ((iVolume >= VOL_MIN) && (iVolume <= VOL_MAX))
    ) {
        return BOOL_TRUE;
    }
    log_error(
        "Invalid initial raw volume value for option '%s': '%d'",
        szOption,
        iVolume
    );
    return BOOL_FALSE;
}
static int validate_initial_raw_volume_values(void) {
    StringIntegerPair pstPairs[] = {
        {"--line12-volume", gpConfiguration.stLine12.iStartupVolume},
        {"--phones34-volume", gpConfiguration.stPhones34.iStartupVolume},
    };
    size_t cCount = sizeof(pstPairs) / sizeof(pstPairs[0]);

    for (size_t i = 0; i < cCount; i++) {
        if (BOOL_IS_FALSE(
            validate_initial_raw_volume_value(
                pstPairs[i].iValue,
                pstPairs[i].szOptionName
            )
        )) {
            return BOOL_FALSE;
        }
    }
    return BOOL_TRUE;
}

/* Return true if the line12/phones34 initial switch values
 * in the configuration are supported (or they were not set),
 * and false otherwise. */
static int validate_initial_switch_value(int iValue, const char *szOption) {
    if (
        /* to be uncommented when read state from device is implemented */
        /* (iValue == INITIAL_SWITCH_VALUE_NOT_SET) || */
        (BOOL_IS_VALID(iValue))
    ) {
        return BOOL_TRUE;
    }
    log_error(
        "Invalid initial switch value for option '%s': '%d'",
        szOption,
        iValue
    );
    return BOOL_FALSE;
}
static int validate_initial_switch_values(void) {
    StringIntegerPair pstPairs[] = {
        {"--line12-switch", gpConfiguration.stLine12.bStartupSwitch},
        {"--phones34-switch", gpConfiguration.stPhones34.bStartupSwitch},
    };
    size_t cCount = sizeof(pstPairs) / sizeof(pstPairs[0]);

    for (size_t i = 0; i < cCount; i++) {
        if (BOOL_IS_FALSE(
            validate_initial_switch_value(
                pstPairs[i].iValue,
                pstPairs[i].szOptionName
            )
        )) {
            return BOOL_FALSE;
        }
    }
    return BOOL_TRUE;
}

/* Return true if the line12/phones34 min/max DB values
 * in the configuration are supported (or they were not set),
 * and false otherwise. */
static int validate_min_max_db_values(void) {
    StringDoublePair pstPairs[] = {
        {"--line12-min-db", gpConfiguration.stLine12.dMinDB},
        {"--line12-max-db", gpConfiguration.stLine12.dMaxDB},
        {"--phones34-min-db", gpConfiguration.stPhones34.dMinDB},
        {"--phones34-max-db", gpConfiguration.stPhones34.dMaxDB},
    };
    size_t cCount = sizeof(pstPairs) / sizeof(pstPairs[0]);

    for (size_t i = 0; i < cCount; i++) {
        if (BOOL_IS_TRUE(
            (pstPairs[i].dValue < RME_VALUE_VOLUME_MIN_DB) ||
            (pstPairs[i].dValue > RME_VALUE_VOLUME_MAX_DB)
        )) {
            log_error(
                "Invalid value '%0.1f' for option '%s': "
                "it must be between '%0.1f' dB and '%0.1f' dB",
                pstPairs[i].dValue,
                pstPairs[i].szOptionName,
                RME_VALUE_VOLUME_MIN_DB,
                RME_VALUE_VOLUME_MAX_DB
            );
            return BOOL_FALSE;
        }
    }

    for (size_t i = 0; i < cCount; i += 2) {
        if (BOOL_IS_TRUE(
            (pstPairs[i].dValue >= pstPairs[i + 1].dValue)
        )) {
            log_error(
                "The value of option '%s' must be smaller than "
                "the value of option '%s'. "
                "Got instead: '%0.1f' >= '%0.1f'.",
                pstPairs[i].szOptionName,
                pstPairs[i + 1].szOptionName,
                pstPairs[i].dValue,
                pstPairs[i + 1].dValue
            );
            return BOOL_FALSE;
        }
    }

    return BOOL_TRUE;
}

static void print_device_names(void) {
    fprintf(stdout, "RME Product Family (Device Name)\n");
    fprintf(stdout, "- '%s'\n", DEVICE_NAME_AUTODETECT);
    for (size_t i = 0; i < DEVICE_FAMILIES_COUNT; i++) {
        fprintf(
            stdout,
            "- '%s'\n",
            DEVICE_FAMILIES[i].szDeviceName
        );
    }
}

static void print_device_ids(void) {
    fprintf(stdout, "ID\tRME Product Family\n");
    for (size_t i = 0; i < DEVICE_FAMILIES_COUNT; i++) {
        fprintf(
            stdout,
            "0x%02X\t%s\n",
            DEVICE_FAMILIES[i].chDeviceID,
            DEVICE_FAMILIES[i].szDeviceName
        );
    }
}

static void print_usage(const char *sProgramName, FILE *pStream) {
    fprintf(pStream, "Usage: %s [options]\n", sProgramName);
    fprintf(pStream, "\n");
    fprintf(pStream, "Creates ALSA mute and volume controls for RME ADI-2 devices.\n");
    fprintf(pStream, "\n");
    fprintf(pStream, "Options:\n"); /* keep sorted by short option, then lexicographically */
    fprintf(pStream, "  -a, --add-db-metadata INTEGER   Add dB metadata to the volume controls, so that mixers can display dB values (%d=do not add, %d=add, default: %d)\n", BOOL_FALSE, BOOL_TRUE, gpConfiguration.bAddDBMetadata);
    fprintf(pStream, "  -C, --card-number INTEGER       Use the ALSA card with the given number; if specified, overrides the card detected by --device-name; option --list-cards prints the detected ones\n");
    fprintf(pStream, "  -d, --device-name STRING        RME device name (case sensitive, default: '%s'); option --list-device-names prints the supported ones\n", DEFAULT_DEVICE_NAME);
    fprintf(pStream, "  -D, --device-id INTEGER         RME device ID; if specified, overrides the device ID detected by --device-name; option --list-device-ids prints the supported ones\n");
    fprintf(pStream, "      --exit-codes                Print the exit codes\n");
    fprintf(pStream, "  -h, --help                      Print this help\n");
    fprintf(pStream, "      --license                   Print the license\n");
    fprintf(pStream, "  -k, --line12-switch INTEGER     Initial state for line output 1/2 (%d=muted, %d=unmuted, default: %d)\n", BOOL_FALSE, BOOL_TRUE, DEFAULT_LINE12_STARTUP_SWITCH_VALUE);
    fprintf(pStream, "  -K, --line12-volume INTEGER     Initial raw volume for line output 1/2 (in [0, 100], default: %d)\n", DEFAULT_LINE12_STARTUP_VOLUME_VALUE);
    fprintf(pStream, "  -l, --line12-min-db DB          Minimum dB value for line output 1/2, corresponding to 0%% volume (in [%0.1f, %0.1f], default: %.1f dB)\n", RME_VALUE_VOLUME_MIN_DB, RME_VALUE_VOLUME_MAX_DB, DEFAULT_LINE12_VOLUME_MIN_DB);
    fprintf(pStream, "  -L, --line12-max-db DB          Maximum dB value for line output 1/2, corresponding to 100%% volume (in [%0.1f, %0.1f], default: %.1f dB)\n", RME_VALUE_VOLUME_MIN_DB, RME_VALUE_VOLUME_MAX_DB, DEFAULT_LINE12_VOLUME_MAX_DB);
    fprintf(pStream, "      --list-cards                List all ALSA cards and exit\n");
    fprintf(pStream, "      --list-device-ids           List all supported device IDs and exit\n");
    fprintf(pStream, "      --list-device-names         List all supported device names and exit\n");
    fprintf(pStream, "      --list-midi-devices         List all MIDI devices and exit\n");
    fprintf(pStream, "  -M, --midi-device STRING        Use the specified MIDI device: 'autodetect' (default) or 'hw:X[,Y[,Z]]'; option --list-midi-devices prints the detected ones\n");
    fprintf(pStream, "      --no-line12                 Do not install controls for line output 1/2\n");
    fprintf(pStream, "      --no-lock-card              If specified, do not lock the ALSA card, allowing more than one instance to run on it\n");
    fprintf(pStream, "      --no-phones34               Do not install controls for phones output 3/4\n");
    fprintf(pStream, "      --no-uninstall-on-exit      If specified, do not uninstall ALSA user-defined control elements when the program exits\n");
    fprintf(pStream, "  -o, --phones34-switch INTEGER   Initial state for phones output 3/4 (%d=muted, %d=unmuted, default: %d)\n", BOOL_FALSE, BOOL_TRUE, DEFAULT_PHONES34_STARTUP_SWITCH_VALUE);
    fprintf(pStream, "  -O, --phones34-volume INTEGER   Initial raw volume for phones output 3/4 (in [0, 100], default: %d)\n", DEFAULT_PHONES34_STARTUP_VOLUME_VALUE);
    fprintf(pStream, "  -p, --phones34-min-db DB        Minimum dB value for phones output 3/4, corresponding to 0%% volume (in [%0.1f, %0.1f], default: %.1f dB)\n", RME_VALUE_VOLUME_MIN_DB, RME_VALUE_VOLUME_MAX_DB, DEFAULT_PHONES34_VOLUME_MIN_DB);
    fprintf(pStream, "  -P, --phones34-max-db DB        Maximum dB value for phones output 3/4, corresponding to 100%% volume (in [%0.1f, %0.1f], default: %.1f dB)\n", RME_VALUE_VOLUME_MIN_DB, RME_VALUE_VOLUME_MAX_DB, DEFAULT_PHONES34_VOLUME_MAX_DB);
    fprintf(pStream, "      --uninstall                 Uninstall ALSA user-defined control elements and exit\n");
    fprintf(pStream, "  -v, --verbose                   Enable verbose output\n");
    fprintf(pStream, "  -V, --version                   Print the name and version of this program and exit\n");
    fprintf(pStream, "\n");
    fprintf(pStream, "Examples:\n");
    fprintf(pStream, "  %s --list-cards\n", sProgramName);
    fprintf(pStream, "  %s --list-midi-devices\n", sProgramName);
    fprintf(pStream, "  %s --uninstall\n", sProgramName);
    fprintf(pStream, "  %s --verbose --device-name \"%s\"\n", sProgramName, DEVICE_NAME_RME_ADI2_DAC);
    fprintf(pStream, "  %s --card-number 1 --device-id 0x%02X --line12-min-db -25.0 --line12-max-db 0.0 --line12-volume 70 --line12-switch 1 --no-phones34\n", sProgramName, RME_DEVICE_FAMILY_ADI24_PRO);
}

static void print_exit_codes(void) {
    fprintf(stdout, "Code\tDescription\n");
    fprintf(stdout, "%d\t%s\n", EXIT_OK,                            "Generic success code");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_GENERIC,                 "Generic failure or unspecified error");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_INVALID_ARGUMENTS,       "Invalid or excess arguments");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_CANNOT_FIND_CARD,        "Cannot find ALSA card");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_CANNOT_OPEN_CARD,        "Cannot open ALSA card");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_CANNOT_FIND_MIDI_DEVICE, "Cannot find MIDI device");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_CANNOT_OPEN_MIDI_DEVICE, "Cannot open MIDI device");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_CANNOT_ADD_CONTROL,      "Cannot add controls to ALSA card");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_GENERIC_IN_MONITOR_LOOP, "Generic error in monitor loop");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_EVENT_POLL,              "Event poll error in monitor loop");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_CARD_DISCONNECTED,       "ALSA card disconnected");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_CONTROL_REMOVED,         "ALSA control element removed");
    fprintf(stdout, "%d\t%s\n", EXIT_ERROR_ALREADY_RUNNING,         "Another instance is already running on the ALSA card");
}

static void print_version(const char *sProgramName) {
    fprintf(
        stdout,
        "%s %s (build %s)\n",
        sProgramName,
        PROGRAM_VERSION,
        PROGRAM_BUILD_DATE
    );
}

static void print_license(void) {
    fprintf(stdout, "alsa-rme-adi2-volume-control - Service exposing ALSA mute/volume controls on an RME ADI-2 device via MIDI\n");
    fprintf(stdout, "Copyright (C) 2026  Alberto Pettarin\n");
    fprintf(stdout, "\n");
    fprintf(stdout, "This program is free software: you can redistribute it and/or modify\n");
    fprintf(stdout, "it under the terms of the GNU General Public License as published by\n");
    fprintf(stdout, "the Free Software Foundation, either version 3 of the License, or\n");
    fprintf(stdout, "(at your option) any later version.\n");
    fprintf(stdout, "\n");
    fprintf(stdout, "This program is distributed in the hope that it will be useful,\n");
    fprintf(stdout, "but WITHOUT ANY WARRANTY; without even the implied warranty of\n");
    fprintf(stdout, "MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the\n");
    fprintf(stdout, "GNU General Public License for more details.\n");
    fprintf(stdout, "\n");
    fprintf(stdout, "You should have received a copy of the GNU General Public License\n");
    fprintf(stdout, "along with this program.  If not, see <https://www.gnu.org/licenses/>.\n");
}

/* Parse the value szValue of the command line option szOption
 * as an integer (see parse_integer), storing it in *piResult on success.
 * If bCheckNotNegative is true, checks that the value is not negative.
 * Return true on success; otherwise, log an error and return false. */
static int parse_integer_option(
    const char *szOption,
    const char *szValue,
    int iBase,
    int bCheckNotNegative,
    int *piResult
) {
    int iResult = 0;
    if (BOOL_IS_FALSE(parse_integer(szValue, iBase, &iResult))) {
        log_error(
            "Invalid value '%s' for option '%s': it must be an integer",
            szValue,
            szOption
        );
        return BOOL_FALSE;
    }
    if (
        (BOOL_IS_TRUE(bCheckNotNegative)) &&
        (iResult < 0)
    ) {
        log_error(
            "Invalid value '%s' for option '%s': it must be an integer >= 0",
            szValue,
            szOption
        );
        return BOOL_FALSE;
    }
    *piResult = iResult;
    return BOOL_TRUE;
}

/* Parse the value szValue of the command line option szOption
 * as a finite double (see parse_finite_double), storing it in *pdResult.
 * Return true on success; otherwise, log an error and return false. */
static int parse_double_option(
    const char *szOption,
    const char *szValue,
    double *pdResult
) {
    if (
        BOOL_IS_TRUE(parse_finite_double(szValue, pdResult))
    ) {
        return BOOL_TRUE;
    }
    log_error(
        "Invalid value '%s' for option '%s': it must be a (finite) number",
        szValue,
        szOption
    );
    return BOOL_FALSE;
}

/* Parse the value szValue of the command line option szOption
 * as a string of size at most cMaxLength (including the NUL terminator),
 * storing it in *pszResult.
 * Return true on success; otherwise, log an error and return false. */
static int parse_fixed_size_string_option(
    const char *szOption,
    const char *szValue,
    size_t cMaxLength,
    char *pszResult
) {
    if (strnlen(szValue, cMaxLength) >= cMaxLength) {
        log_error(
            "Invalid value '%s' for option '%s': it must be shorter than %zu characters",
            szValue,
            szOption,
            cMaxLength
        );
        return BOOL_FALSE;
    }
    safe_strncpy(pszResult, szValue, cMaxLength);
    return BOOL_TRUE;
}

static int parse_args(int argc, char *argv[]) {
    struct option long_opts[] = {
        /* keep sorted by long option name; use {0,0,0,0} sentinel to end */
        {"add-db-metadata",      required_argument, 0, 'a'},
        {"card-number",          required_argument, 0, 'C'},
        {"device-id",            required_argument, 0, 'D'},
        {"device-name",          required_argument, 0, 'd'},
        {"exit-codes",           no_argument,       0, 'E'},    /* the short form is not public */
        {"help",                 no_argument,       0, 'h'},
        {"license",              no_argument,       0, 'R'},
        {"line12-max-db",        required_argument, 0, 'L'},
        {"line12-min-db",        required_argument, 0, 'l'},
        {"line12-switch",        required_argument, 0, 'k'},
        {"line12-volume",        required_argument, 0, 'K'},
        {"list-cards",           no_argument,       0, 'X'},    /* the short form is not public */
        {"list-device-ids",      no_argument,       0, 'Y'},    /* the short form is not public */
        {"list-device-names",    no_argument,       0, 'Z'},    /* the short form is not public */
        {"list-midi-devices",    no_argument,       0, 'Q'},    /* the short form is not public */
        {"midi-device",          required_argument, 0, 'M'},
        {"no-line12",            no_argument,       0, 'S'},    /* the short form is not public */
        {"no-lock-card",         no_argument,       0, 'N'},    /* the short form is not public */
        {"no-phones34",          no_argument,       0, 'T'},    /* the short form is not public */
        {"no-uninstall-on-exit", no_argument,       0, 'U'},    /* the short form is not public */
        {"phones34-max-db",      required_argument, 0, 'P'},
        {"phones34-min-db",      required_argument, 0, 'p'},
        {"phones34-switch",      required_argument, 0, 'o'},
        {"phones34-volume",      required_argument, 0, 'O'},
        {"uninstall",            no_argument,       0, 'u'},    /* the short form is not public */
        {"verbose",              no_argument,       0, 'v'},
        {"version",              no_argument,       0, 'V'},
        {0,                      0,                 0,  0 }
    };

    int opt = 0;
    int bDeviceIDWasSet = BOOL_FALSE;
    while (
        (opt = getopt_long(
            argc,
            argv,
            "a:C:d:D:Ehk:K:l:L:M:No:O:p:P:QRSTuUvVXYZ",
            long_opts,
            NULL
        )) != -1
    ) {
        switch (opt) {
            case 'a':
                if (BOOL_IS_FALSE(parse_integer_option(
                    "--add-db-metadata", optarg, 10, BOOL_FALSE, &(gpConfiguration.bAddDBMetadata)
                ))) {
                    return ERR_ERROR_INVALID_ARGUMENT;
                }
                break;
            case 'C':
                if (BOOL_IS_FALSE(parse_integer_option(
                    "--card-number", optarg, 10, BOOL_TRUE, &(gpConfiguration.iCardNumber)
                ))) {
                    return ERR_ERROR_INVALID_ARGUMENT;
                }
                break;
            case 'd':
                if (BOOL_IS_FALSE(parse_fixed_size_string_option(
                    "--device-name", optarg, DEVICE_NAME_MAX_LENGTH, gpConfiguration.szDeviceName
                ))) {
                    return ERR_ERROR_INVALID_ARGUMENT;
                }
                break;
            case 'D':
                if (BOOL_IS_FALSE(parse_integer_option(
                    "--device-id", optarg, 0, BOOL_TRUE, &(gpConfiguration.iDeviceID)
                ))) {
                    return ERR_ERROR_INVALID_ARGUMENT;
                }
                bDeviceIDWasSet = BOOL_TRUE;
                break;
            case 'E':
                gpConfiguration.bPrintExitCodes = BOOL_TRUE;
                break;
            case 'h':
                gpConfiguration.bPrintUsage = BOOL_TRUE;
                break;
            case 'k':
                if (BOOL_IS_FALSE(parse_integer_option(
                    "--line12-switch", optarg, 10, BOOL_FALSE, &(gpConfiguration.stLine12.bStartupSwitch)
                ))) {
                    return ERR_ERROR_INVALID_ARGUMENT;
                }
                break;
            case 'K':
                if (BOOL_IS_FALSE(parse_integer_option(
                    "--line12-volume", optarg, 10, BOOL_FALSE, &(gpConfiguration.stLine12.iStartupVolume)
                ))) {
                    return ERR_ERROR_INVALID_ARGUMENT;
                }
                break;
            case 'l':
                if (BOOL_IS_FALSE(parse_double_option(
                    "--line12-min-db", optarg, &(gpConfiguration.stLine12.dMinDB)
                ))) {
                    return ERR_ERROR_INVALID_ARGUMENT;
                }
                break;
            case 'L':
                if (BOOL_IS_FALSE(parse_double_option(
                    "--line12-max-db", optarg, &(gpConfiguration.stLine12.dMaxDB)
                ))) {
                    return ERR_ERROR_INVALID_ARGUMENT;
                }
                break;
            case 'M':
                if (BOOL_IS_FALSE(parse_fixed_size_string_option(
                    "--midi-device", optarg, MIDI_DEVICE_MAX_LENGTH, gpConfiguration.szMIDIDevice
                ))) {
                    return ERR_ERROR_INVALID_ARGUMENT;
                }
                break;
            case 'N':
                gpConfiguration.bLockCard = BOOL_FALSE;
                break;
            case 'o':
                if (BOOL_IS_FALSE(parse_integer_option(
                    "--phones34-switch", optarg, 10, BOOL_FALSE, &(gpConfiguration.stPhones34.bStartupSwitch)
                ))) {
                    return ERR_ERROR_INVALID_ARGUMENT;
                }
                break;
            case 'O':
                if (BOOL_IS_FALSE(parse_integer_option(
                    "--phones34-volume", optarg, 10, BOOL_FALSE, &(gpConfiguration.stPhones34.iStartupVolume)
                ))) {
                    return ERR_ERROR_INVALID_ARGUMENT;
                }
                break;
            case 'p':
                if (BOOL_IS_FALSE(parse_double_option(
                    "--phones34-min-db", optarg, &(gpConfiguration.stPhones34.dMinDB)
                ))) {
                    return ERR_ERROR_INVALID_ARGUMENT;
                }
                break;
            case 'P':
                if (BOOL_IS_FALSE(parse_double_option(
                    "--phones34-max-db", optarg, &(gpConfiguration.stPhones34.dMaxDB)
                ))) {
                    return ERR_ERROR_INVALID_ARGUMENT;
                }
                break;
            case 'Q':
                gpConfiguration.bListMIDIDevices = BOOL_TRUE;
                break;
            case 'R':
                gpConfiguration.bPrintLicense = BOOL_TRUE;
                break;
            case 'S':
                gpConfiguration.stLine12.bControl = BOOL_FALSE;
                break;
            case 'T':
                gpConfiguration.stPhones34.bControl = BOOL_FALSE;
                break;
            case 'u':
                gpConfiguration.bUninstall = BOOL_TRUE;
                break;
            case 'U':
                gpConfiguration.bUninstallOnExit = BOOL_FALSE;
                break;
            case 'v':
                gpConfiguration.bVerboseLog = BOOL_TRUE;
                break;
            case 'V':
                gpConfiguration.bPrintVersion = BOOL_TRUE;
                break;
            case 'X':
                gpConfiguration.bListCards = BOOL_TRUE;
                break;
            case 'Y':
                gpConfiguration.bListDeviceIDs = BOOL_TRUE;
                break;
            case 'Z':
                gpConfiguration.bListDeviceNames = BOOL_TRUE;
                break;
            default:
                return ERR_ERROR_INVALID_ARGUMENT;
        } /* end switch opt */
    } /* end while opt */

    /* This program takes no positional arguments */
    if (optind < argc) {
        log_error("Unexpected argument: '%s'", argv[optind]);
        return ERR_ERROR_INVALID_ARGUMENT;
    }

    if (
        (BOOL_IS_FALSE(validate_no_output_options())) ||
        (BOOL_IS_FALSE(validate_device_name())) ||
        (BOOL_IS_FALSE(validate_device_id(bDeviceIDWasSet))) ||
        (BOOL_IS_FALSE(validate_midi_device())) ||
        (BOOL_IS_FALSE(validate_add_db_metadata())) ||
        (BOOL_IS_FALSE(validate_min_max_db_values())) ||
        (BOOL_IS_FALSE(validate_initial_raw_volume_values())) ||
        (BOOL_IS_FALSE(validate_initial_switch_values()))
    ) {
        return ERR_ERROR_INVALID_ARGUMENT;
    }

    return ERR_OK;
}


/* *************************************************************************
 * CLI Main
 * ************************************************************************* */

int main(int argc, char *argv[]) {
    int iRet = ERR_OK;
    int iExitCode = EXIT_OK;
    snd_ctl_t *ctl = NULL;
    snd_rawmidi_t *midi = NULL;
    __attribute__((format(printf, 1, 2))) void (*pfLogFunction)(const char *msg, ...) = NULL;
    OutputControl stLine12;
    OutputControl stPhones34;

    /* Note that the OutputControl objects are allocated on the stack */
    OutputControl *pOutputControls[] = {
        &stLine12,
        &stPhones34
    };
    OutputParameters *pOutputParameters[] = {
        &(gpConfiguration.stLine12),
        &(gpConfiguration.stPhones34)
    };
    size_t cOutputControls = sizeof(pOutputControls) / sizeof(pOutputControls[0]);
    for (size_t i = 0; i < cOutputControls; i++) {
        memset(pOutputControls[i], 0, sizeof(*(pOutputControls[i])));
    }

    /* Parse command line arguments */
    iRet = parse_args(argc, argv);
    if (ERR_CODE_IS_ERROR(iRet)) {
        log_error("Invalid or excess command line arguments");
        print_usage(argv[0], stderr);
        iExitCode = EXIT_ERROR_INVALID_ARGUMENTS;
        goto cleanup;
    }

    /* Print the usage and exit */
    if (BOOL_IS_TRUE(gpConfiguration.bPrintUsage)) {
        gpConfiguration.bVerboseLog = BOOL_FALSE;
        print_usage(argv[0], stdout);
        iExitCode = EXIT_OK;
        goto cleanup;
    }

    /* Print the version and exit */
    if (BOOL_IS_TRUE(gpConfiguration.bPrintVersion)) {
        gpConfiguration.bVerboseLog = BOOL_FALSE;
        print_version(argv[0]);
        iExitCode = EXIT_OK;
        goto cleanup;
    }

    /* Print the exit codes and exit */
    if (BOOL_IS_TRUE(gpConfiguration.bPrintExitCodes)) {
        gpConfiguration.bVerboseLog = BOOL_FALSE;
        print_exit_codes();
        iExitCode = EXIT_OK;
        goto cleanup;
    }

    /* Print the license and exit */
    if (BOOL_IS_TRUE(gpConfiguration.bPrintLicense)) {
        gpConfiguration.bVerboseLog = BOOL_FALSE;
        print_license();
        iExitCode = EXIT_OK;
        goto cleanup;
    }

    /* Print the list of cards and exit */
    if (BOOL_IS_TRUE(gpConfiguration.bListCards)) {
        gpConfiguration.bVerboseLog = BOOL_FALSE;
        print_cards();
        iExitCode = EXIT_OK;
        goto cleanup;
    }

    /* Print the list of device IDs and exit */
    if (BOOL_IS_TRUE(gpConfiguration.bListDeviceIDs)) {
        gpConfiguration.bVerboseLog = BOOL_FALSE;
        print_device_ids();
        iExitCode = EXIT_OK;
        goto cleanup;
    }

    /* Print the list of device names and exit */
    if (BOOL_IS_TRUE(gpConfiguration.bListDeviceNames)) {
        gpConfiguration.bVerboseLog = BOOL_FALSE;
        print_device_names();
        iExitCode = EXIT_OK;
        goto cleanup;
    }

    /* Print the list of MIDI devices */
    if (BOOL_IS_TRUE(gpConfiguration.bListMIDIDevices)) {
        gpConfiguration.bVerboseLog = BOOL_FALSE;
        print_midi_devices();
        iExitCode = EXIT_OK;
        goto cleanup;
    }

    /* Set up signal handlers, without setting SA_RESTART
     * so that ppoll() returns EINTR when interrupted. */
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = monitor_loop_signal_handler;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    /* Ensure that the device ID and card number are set,
     * possibly autodetecting them if not set by the user. */
    iRet = ensure_device_id_and_card_number();
    if (ERR_CODE_IS_ERROR(iRet)) {
        iExitCode = EXIT_ERROR_CANNOT_FIND_CARD;
        goto cleanup;
    }
    log_info("Using device ID '0x%02X'", gpConfiguration.iDeviceID);
    log_info("Using ALSA card '%d'", gpConfiguration.iCardNumber);

    /* Set the card hw string from the card number */
    set_card_hw_string();

    /* Open card */
    iRet = snd_ctl_open(&ctl, gpConfiguration.szCardHw, 0);
    if (ERR_ALSA_CODE_IS_ERROR(iRet) || (ctl == NULL)) {
        log_error(
            "Cannot open ALSA card '%s': %s",
            gpConfiguration.szCardHw,
            snd_strerror(iRet)
        );
        iExitCode = EXIT_ERROR_CANNOT_OPEN_CARD;
        goto cleanup;
    }
    log_verbose("Opened ALSA card '%s'", gpConfiguration.szCardHw);

    /* Allow only one instance per card,
     * both in normal mode and in uninstall mode,
     * unless the user disabled the lock with --no-lock-card */
    if (BOOL_IS_TRUE(gpConfiguration.bLockCard)) {
        iRet = lock_card(ctl);
    } else {
        log_info("Skip locking the ALSA card");
        iRet = ERR_OK;
    }
    if (ERR_CODE_IS_ERROR(iRet)) {
        log_error(
            "Another instance is already running on ALSA card '%d'",
            gpConfiguration.iCardNumber
        );
        /* close the card here, so that the clean-up below
         * does not remove the controls of the running instance */
        snd_ctl_close(ctl);
        ctl = NULL;
        iExitCode = EXIT_ERROR_ALREADY_RUNNING;
        goto cleanup;
    }

    if (BOOL_IS_TRUE(gpConfiguration.bUninstall)) {
        /* Uninstall mode: go to the service clean-up immediately */
        log_verbose("Uninstall mode: exit immediately");
        iExitCode = EXIT_OK;
        goto cleanup;
    }

    /* Normal mode: ensure no user-defined control elements are defined,
     * ignoring any errors that might occur trying to remove them,
     * for example because no such user-defined control elements
     * survived a previous execution of the service. */
    uninstall_all_alsa_udce_s(ctl);

    /* Ensure that the MIDI device is set,
     * possibly autodetecting it if not set by the user. */
    iRet = ensure_midi_device();
    if (ERR_CODE_IS_ERROR(iRet)) {
        log_error(
            "Cannot find a valid MIDI device for ALSA card number '%d'",
            gpConfiguration.iCardNumber
        );
        iExitCode = EXIT_ERROR_CANNOT_FIND_MIDI_DEVICE;
        goto cleanup;
    }
    log_info("Using MIDI device '%s'", gpConfiguration.szMIDIDevice);

    /* Open the MIDI device with flag 0 (default, blocking) */
    iRet = snd_rawmidi_open(NULL, &midi, gpConfiguration.szMIDIDevice, 0);
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_error(
            "Cannot open MIDI device '%s': %s",
            gpConfiguration.szMIDIDevice,
            snd_strerror(iRet)
        );
        iExitCode = EXIT_ERROR_CANNOT_OPEN_MIDI_DEVICE;
        goto cleanup;
    }

    /* Initialize output controls */
    for (size_t i = 0; i < cOutputControls; i++) {
        iRet = init_output_control(
            ctl,
            gpConfiguration.iDeviceID,
            pOutputParameters[i],
            pOutputControls[i]
        );
        if (ERR_CODE_IS_ERROR(iRet)) {
            iExitCode = EXIT_ERROR_CANNOT_ADD_CONTROL;
            goto cleanup;
        }
    }

    /* Run the monitoring loop */
    log_info(
        "Start control loop for device ID '0x%02X' "
        "on MIDI device '%s' of ALSA card number '%d'",
        gpConfiguration.iDeviceID,
        gpConfiguration.szMIDIDevice,
        gpConfiguration.iCardNumber
    );
    iRet = monitor_loop(ctl, midi, pOutputControls, cOutputControls);
    log_info("Control loop exited with return code '%d'", iRet);
    if (ERR_CODE_IS_ERROR(iRet)) {
        switch (iRet) {
            case ERR_ERROR_EVENT_POLL:
                iExitCode = EXIT_ERROR_EVENT_POLL;
                break;
            case ERR_ERROR_CARD_DISCONNECTED:
                iExitCode = EXIT_ERROR_CARD_DISCONNECTED;
                break;
            case ERR_ERROR_CONTROL_REMOVED:
                iExitCode = EXIT_ERROR_CONTROL_REMOVED;
                break;
            default:
                iExitCode = EXIT_ERROR_GENERIC_IN_MONITOR_LOOP;
                break;
        }
        goto cleanup;
    }

    /* Service exited successfully */
    iExitCode = EXIT_OK;

cleanup:
    log_verbose("Cleaning service up ...");

    /* Uninstall user-defined control elements */
    if (
        BOOL_IS_FALSE(gpConfiguration.bUninstall) &&
        BOOL_IS_FALSE(gpConfiguration.bUninstallOnExit)
    ) {
        /* Normal mode, but no uninstall on exit was selected */
        log_info(
            "Skip uninstalling user-defined control elements on exit"
        );
    } else {
        /* Uninstall mode, or normal mode with uninstall on exit,
         * ignoring any errors */
        if (ctl != NULL) {
            uninstall_all_alsa_udce_s(ctl);
            if (BOOL_IS_TRUE(gpConfiguration.bUninstall)) {
                /* in uninstall mode, print a log message at INFO level */
                pfLogFunction = log_info;
            } else {
                pfLogFunction = log_verbose;

            }
            pfLogFunction(
                "ALSA card '%d' no longer has user-defined control elements",
                gpConfiguration.iCardNumber
            );
        }
    }

    /* Close objects */
    for (size_t i = 0; i < cOutputControls; i++) {
        free_output_control(pOutputControls[i]);
    }
    if (midi) {
        snd_rawmidi_close(midi);
        log_verbose("Closed raw MIDI object");
    }
    if (ctl) {
        snd_ctl_close(ctl);
        log_verbose("Closed ALSA sound object");
    }

    log_verbose("Cleaning service up ... done");
    log_verbose("Cleaned service up");

    /* Log exit code and return it */
    log_verbose("Service exited with code '%d'", iExitCode);
    return iExitCode;
}
