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

#ifndef RME_DEVICES_H
#define RME_DEVICES_H

#include <stddef.h>                                         /* for size_t */

/* One supported family of RME ADI-2 devices,
 * see the DEVICE_FAMILIES table */
typedef struct {
    const char *szDeviceName;                               /* name of the family, matched against the ALSA card names */
    unsigned char chDeviceID;                               /* RME device ID of the family */
    int iProbeOrder;                                        /* position of the family in the autodetection (lower first) */
} RMEDeviceFamily;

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
extern const RMEDeviceFamily DEVICE_FAMILIES[];

/* Number of entries in the DEVICE_FAMILIES table. */
extern const size_t DEVICE_FAMILIES_COUNT;

/* Return true if the given device name is "autodetect",
 * and false otherwise. */
int device_name_is_autodetect(const char *szDeviceName);

/* Return the device family with the given (exact) name,
 * or NULL if no such family exists. */
const RMEDeviceFamily *find_device_family_by_name(
    const char *szDeviceName
);

/* Return the device family with the given device ID,
 * or NULL if no such family exists. */
const RMEDeviceFamily *find_device_family_by_id(int iDeviceID);

/* Return the device family with the given probe order,
 * or NULL if no such family exists. */
const RMEDeviceFamily *find_device_family_by_probe_order(int iProbeOrder);

#endif /* RME_DEVICES_H guard */
