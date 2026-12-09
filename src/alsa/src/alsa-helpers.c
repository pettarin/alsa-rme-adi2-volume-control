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

#include <alsa/asoundlib.h>                 /* for snd_card*, snd_ctl* */
#include <errno.h>                          /* for errno, EWOULDBLOCK */
#include <math.h>                           /* for lround() */
#include <poll.h>                           /* for struct pollfd */
#include <stdio.h>                          /* for fprintf(), snprintf(), stdout */
#include <stdlib.h>                         /* for free() */
#include <string.h>                         /* for memset(), strerror() */
#include <sys/file.h>                       /* for flock() */

#include "alsa-helpers.h"                   /* ALSA card helpers */
#include "constants.h"                      /* shared constants */
#include "error-helpers.h"                  /* error codes */
#include "log-helpers.h"                    /* log helpers */
#include "rme-devices.h"                    /* RME device family helpers */
#include "string-helpers.h"                 /* string helpers */
#include "type-helpers.h"                   /* boolean values */


/* *************************************************************************
 * Static functions
 * ************************************************************************* */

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
 * (name and ID): return true if found, otherwise return false.
 *
 * If found, store the device ID of the family in *piDeviceID,
 * the card number in *piCardNumber, and the name of the family
 * in szDeviceName, which must be a buffer of DEVICE_NAME_MAX_LENGTH bytes;
 * otherwise, none of them is modified. */
static int find_card_for_device_family(
    const RMEDeviceFamily *pFamily,
    int *piDeviceID,
    int *piCardNumber,
    char *szDeviceName
) {
    int iCardNumber = find_card_by_name(pFamily->szDeviceName);
    if (iCardNumber < 0) {
        /* card not found */
        return BOOL_FALSE;
    }

    /* card found */
    *piDeviceID = pFamily->chDeviceID;
    *piCardNumber = iCardNumber;
    safe_strncpy(
        szDeviceName,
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

/* Determine the card number if the user did not specify it explicitly,
 * searching for a card whose name matches the device ID.
 *
 * On input, *piDeviceID is the device ID
 * and *piCardNumber is the card number or CARD_NUMBER_NOT_SET.
 * On output, if the card was searched for and found,
 * *piCardNumber is set to its number, and szDeviceName
 * to the name of the family of the device;
 * szDeviceName must be a buffer of DEVICE_NAME_MAX_LENGTH bytes.
 *
 * Return true if a matching card is found; otherwise return false. */
static int ensure_card_number_is_set(
    int *piDeviceID,
    int *piCardNumber,
    char *szDeviceName
) {
    const RMEDeviceFamily *pFamily = NULL;

    if (*piCardNumber != CARD_NUMBER_NOT_SET) {
        log_verbose(
            "ALSA card number '%d' explicitly specified by the user "
            "or already determined",
            *piCardNumber
        );
        return BOOL_TRUE;
    }

    pFamily = find_device_family_by_id(*piDeviceID);
    if (pFamily == NULL) {
        log_verbose(
            "Device ID has unsupported value '%d'",
            *piDeviceID
        );
        return BOOL_FALSE;
    }

    return find_card_for_device_family(
        pFamily,
        piDeviceID,
        piCardNumber,
        szDeviceName
    );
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
 * On input, *piDeviceID is the device ID or DEVICE_ID_NOT_SET,
 * *piCardNumber is the card number or CARD_NUMBER_NOT_SET,
 * and szDeviceName is the device name or DEVICE_NAME_AUTODETECT.
 * On output, *piDeviceID is set to the device ID determined,
 * *piCardNumber to the card number, if it was searched for,
 * and szDeviceName to the name of the family of the device;
 * szDeviceName must be a buffer of DEVICE_NAME_MAX_LENGTH bytes.
 *
 * Return true if a matching card is found; otherwise return false. */
static int ensure_device_id_is_set(
    int *piDeviceID,
    int *piCardNumber,
    char *szDeviceName
) {
    const RMEDeviceFamily *pFamily = NULL;
    const RMEDeviceFamily *pOnlyFamily = NULL;

    if (*piDeviceID != DEVICE_ID_NOT_SET) {
        log_verbose(
            "Device ID '0x%02X' explicitly specified by the user",
            *piDeviceID
        );
        return BOOL_TRUE;
    }

    if (*piCardNumber != CARD_NUMBER_NOT_SET) {
        /* card number explicitly specified by the user:
         * derive the device ID from that card,
         * instead of searching all cards */
        log_verbose(
            "Find device ID from ALSA card number '%d' and device name '%s'",
            *piCardNumber,
            szDeviceName
        );
        if (BOOL_IS_FALSE(device_name_is_autodetect(szDeviceName))) {
            pOnlyFamily = find_device_family_by_name(szDeviceName);
            if (pOnlyFamily == NULL) {
                return BOOL_FALSE;
            }
        }
        pFamily = find_device_family_for_card(
            *piCardNumber,
            pOnlyFamily
        );
        if (pFamily == NULL) {
            return BOOL_FALSE;
        }
        *piDeviceID = pFamily->chDeviceID;
        safe_strncpy(
            szDeviceName,
            pFamily->szDeviceName,
            DEVICE_NAME_MAX_LENGTH
        );
        log_verbose(
            "Device ID '0x%02X' (%s) determined from ALSA card number '%d'",
            pFamily->chDeviceID,
            pFamily->szDeviceName,
            *piCardNumber
        );
        return BOOL_TRUE;
    }

    log_verbose(
        "Find ALSA card number and device ID from device name '%s'",
        szDeviceName
    );

    if (BOOL_IS_FALSE(device_name_is_autodetect(szDeviceName))) {
        /* specific device name: try only the corresponding family */
        pFamily = find_device_family_by_name(szDeviceName);
        if (pFamily == NULL) {
            return BOOL_FALSE;
        }
        return find_card_for_device_family(
            pFamily,
            piDeviceID,
            piCardNumber,
            szDeviceName
        );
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
        if (BOOL_IS_TRUE(find_card_for_device_family(
            pFamily,
            piDeviceID,
            piCardNumber,
            szDeviceName
        ))) {
            return BOOL_TRUE;
        }
    }

    return BOOL_FALSE;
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


/* *************************************************************************
 * Non-static functions
 * ************************************************************************* */

int ensure_device_id_and_card_number(
    int *piDeviceID,
    int *piCardNumber,
    char *szDeviceName
) {
    int bCardFound = BOOL_FALSE;

    bCardFound = ensure_device_id_is_set(
        piDeviceID,
        piCardNumber,
        szDeviceName
    );
    if (BOOL_IS_FALSE(bCardFound)) {
        log_error("Cannot find an ALSA card matching the provided criteria");
        return ERR_ERROR_GENERIC;
    }

    bCardFound = ensure_card_number_is_set(
        piDeviceID,
        piCardNumber,
        szDeviceName
    );
    if (BOOL_IS_FALSE(bCardFound)) {
        log_error(
            "Cannot find an ALSA card matching device id '0x%02X'",
            *piDeviceID
        );
        return ERR_ERROR_GENERIC;
    }

    return ERR_OK;
}

int install_control_element(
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
    /* NOTE: iRet holds an ALSA error code here, which must not
     *       be returned as is, since it is not one of the ERR_ codes. */
    if (iRet == -ENODEV) {
        log_error("The ALSA card was disconnected at startup (control install: ENODEV)");
        return ERR_ERROR_CARD_DISCONNECTED_AT_STARTUP;
    }
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        return ERR_ERROR_GENERIC;
    }
    return ERR_OK;
}

int is_event_from_udce(snd_ctl_event_t *event, snd_ctl_elem_id_t *id) {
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

int lock_card(snd_ctl_t *ctl) {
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

void print_cards(void) {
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

int read_alsa_udce_boolean_value(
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

int read_alsa_udce_integer_value(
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

void set_card_hw_string(char *szCardHw, int iCardNumber) {
    snprintf(
        szCardHw,
        CARD_HW_MAX_LENGTH,
        "hw:%d",
        iCardNumber
    );
}

int set_volume_db_range(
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

void uninstall_all_alsa_udce_s(
    snd_ctl_t *ctl,
    const char *const *pszUDCENames,
    size_t cUDCENames
) {
    int iRemovedCount = 0;
    int iRet = ERR_OK;

    if (ctl == NULL) {
        return;
    }

    for (size_t i = 0; i < cUDCENames; i++) {
        iRet = uninstall_alsa_udce_by_name(ctl, pszUDCENames[i]);
        if (ERR_CODE_IS_OK(iRet)) {
            iRemovedCount += 1;
        }
    }
    log_verbose(
        "Removed %d out of %zu user-defined control element(s)",
        iRemovedCount,
        cUDCENames
    );
}

int write_alsa_udce_boolean_value(
    snd_ctl_t *ctl,
    snd_ctl_elem_id_t *id,
    int bValue
) {
    int iRet = ERR_OK;

    snd_ctl_elem_value_t *value = NULL;
    snd_ctl_elem_value_alloca(&value);
    snd_ctl_elem_value_set_id(value, id);
    /* idx=0 is the index of the value in the control element */
    snd_ctl_elem_value_set_boolean(value, 0, bValue);
    iRet = snd_ctl_elem_write(ctl, value);
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_error(
            "Unable to write ALSA user-defined control element boolean value: %s",
            snd_strerror(iRet)
        );
        return ERR_ERROR_GENERIC;
    }

    log_verbose("Written boolean value %d", bValue);
    return ERR_OK;
}

int write_alsa_udce_integer_value(
    snd_ctl_t *ctl,
    snd_ctl_elem_id_t *id,
    int iValue
) {
    int iRet = ERR_OK;

    snd_ctl_elem_value_t *value = NULL;
    snd_ctl_elem_value_alloca(&value);
    snd_ctl_elem_value_set_id(value, id);
    /* idx=0 is the index of the value in the control element */
    snd_ctl_elem_value_set_integer(value, 0, iValue);
    iRet = snd_ctl_elem_write(ctl, value);
    if (ERR_ALSA_CODE_IS_ERROR(iRet)) {
        log_error(
            "Unable to write ALSA user-defined control element integer value: %s",
            snd_strerror(iRet)
        );
        return ERR_ERROR_GENERIC;
    }

    log_verbose("Written integer value %d", iValue);
    return ERR_OK;
}
