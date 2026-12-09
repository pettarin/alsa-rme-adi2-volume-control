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

#ifndef STRING_HELPERS_H
#define STRING_HELPERS_H

#include <stddef.h>                                         /* for size_t */

/* Copy at most (cbDest - 1) bytes of szSrc into szDest,
 * always setting the NUL terminator on the last byte of szDest.
 *
 * cbDest must be the full size, in bytes, of the destination buffer.
 * If szSrc is longer than (cbDest - 1) bytes, it is truncated.
 */
void safe_strncpy(char *szDest, const char *szSrc, size_t cbDest);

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
char *safe_strnstr(const char *haystack, const char *needle, size_t len);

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
int parse_integer(const char *szValue, int iBase, int *piResult);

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
int parse_finite_double(const char *szValue, double *pdResult);

#endif /* STRING_HELPERS_H guard */
