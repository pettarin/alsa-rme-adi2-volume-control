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

#ifndef TYPE_HELPERS_H
#define TYPE_HELPERS_H

/* Boolean values */
#define BOOL_FALSE                                          0
#define BOOL_TRUE                                           1
#define BOOL_IS_TRUE(x)                                     ((x) == BOOL_TRUE)
#define BOOL_IS_FALSE(x)                                    (! BOOL_IS_TRUE(x))
#define BOOL_IS_VALID(x)                                    (((x) == BOOL_TRUE) || ((x) == BOOL_FALSE))

#endif /* TYPE_HELPERS_H guard */
