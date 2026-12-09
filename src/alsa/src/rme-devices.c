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

#include <stddef.h>                                         /* for size_t, NULL */
#include <string.h>                                         /* for strncmp() */

#include "rme-adi2.h"                                       /* RME ADI-2 specific constants */
#include "type-helpers.h"                                   /* boolean values */
#include "alsa-rme-adi2-volume-control.h"                   /* DEVICE_NAME_* constants */
#include "rme-devices.h"                                    /* RME device family helpers */


/* *************************************************************************
 * RME device family helpers
 * ************************************************************************* */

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
const RMEDeviceFamily DEVICE_FAMILIES[] = {
    { DEVICE_NAME_RME_ADI2_DAC,  RME_DEVICE_FAMILY_ADI2_DAC,  2 },
    { DEVICE_NAME_RME_ADI2_PRO,  RME_DEVICE_FAMILY_ADI2_PRO,  1 },
    { DEVICE_NAME_RME_ADI24_PRO, RME_DEVICE_FAMILY_ADI24_PRO, 0 },
};

/* Number of entries in the DEVICE_FAMILIES table. */
const size_t DEVICE_FAMILIES_COUNT = sizeof(DEVICE_FAMILIES) / sizeof(DEVICE_FAMILIES[0]);

/* Return true if the given device name is "autodetect",
 * and false otherwise. */
int device_name_is_autodetect(const char *szDeviceName) {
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
const RMEDeviceFamily *find_device_family_by_name(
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
const RMEDeviceFamily *find_device_family_by_id(int iDeviceID) {
    for (size_t i = 0; i < DEVICE_FAMILIES_COUNT; i++) {
        if (iDeviceID == (int)DEVICE_FAMILIES[i].chDeviceID) {
            return &DEVICE_FAMILIES[i];
        }
    }
    return NULL;
}

/* Return the device family with the given probe order,
 * or NULL if no such family exists. */
const RMEDeviceFamily *find_device_family_by_probe_order(int iProbeOrder) {
    for (size_t i = 0; i < DEVICE_FAMILIES_COUNT; i++) {
        if (iProbeOrder == DEVICE_FAMILIES[i].iProbeOrder) {
            return &DEVICE_FAMILIES[i];
        }
    }
    return NULL;
}
