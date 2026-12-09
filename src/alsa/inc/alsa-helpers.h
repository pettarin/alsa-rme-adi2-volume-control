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

#ifndef ALSA_HELPERS_H
#define ALSA_HELPERS_H

#include <alsa/asoundlib.h>                                 /* for snd_ctl_t */

/* Print the list of cards as a table with colums (Index, ID, Name). */
void print_cards(void);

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
 * On input, *piDeviceID is the device ID or DEVICE_ID_NOT_SET,
 * *piCardNumber is the card number or CARD_NUMBER_NOT_SET,
 * and szDeviceName is the device name or DEVICE_NAME_AUTODETECT.
 * On output, those not set are replaced by the values determined,
 * and szDeviceName by the name of the family of the device found;
 * szDeviceName must be a buffer of DEVICE_NAME_MAX_LENGTH bytes.
 *
 * Return ERR_OK if both the device ID and the card number
 * could be determined, otherwise return an error. */
int ensure_device_id_and_card_number(
    int *piDeviceID,
    int *piCardNumber,
    char *szDeviceName
);

/* Set the card hw string szCardHw (e.g., "hw:1")
 * from the card number iCardNumber.
 *
 * szCardHw must be a buffer of CARD_HW_MAX_LENGTH bytes. */
void set_card_hw_string(char *szCardHw, int iCardNumber);

/* Acquire an exclusive lock on the control device of the card,
 * so that only one instance at a time works on its control elements.
 * The lock is advisory: it does not affect other programs using the card.
 * It is released when ctl is closed or when the process ends.
 *
 * Return ERR_OK if the lock was acquired, or if it could not be attempted
 * (in the latter case a message is logged and the program runs without the lock);
 * return ERR_ERROR_CARD_LOCKED if another instance holds the lock. */
int lock_card(snd_ctl_t *ctl);

#endif /* ALSA_HELPERS_H guard */
