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

#define _GNU_SOURCE                                         /* for strnlen() */

#include <stdlib.h>                                         /* for strtod, strtol */
#include <limits.h>                                         /* for INT_MAX, INT_MIN */
#include <ctype.h>                                          /* for isspace() */
#include <string.h>                                         /* for str*, memcpy() */
#include <errno.h>                                          /* for errno, ERANGE */
#include <math.h>                                           /* for isfinite() */

#include "alsa-rme-adi2-volume-control.h"                   /* BOOL_* constants */
#include "string_helpers.h"                                 /* string helpers */


/* *************************************************************************
 * String helpers
 * ************************************************************************* */

/* Copy at most (cbDest - 1) bytes of szSrc into szDest,
 * always setting the NUL terminator on the last byte of szDest.
 *
 * cbDest must be the full size, in bytes, of the destination buffer.
 * If szSrc is longer than (cbDest - 1) bytes, it is truncated.
 */
void safe_strncpy(char *szDest, const char *szSrc, size_t cbDest) {
    if ((szDest == NULL) || (szSrc == NULL) || (cbDest == 0)) {
        return;
    }
    /* strnlen() + memcpy() instead of strncpy(), since truncation
     * is intended here, and strncpy() makes GCC emit
     * -Wstringop-truncation when this function is inlined */
    size_t cbCopy = strnlen(szSrc, cbDest - 1);
    memcpy(szDest, szSrc, cbCopy);
    szDest[cbCopy] = '\0';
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
char *safe_strnstr(const char *haystack, const char *needle, size_t len) {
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
int parse_integer(const char *szValue, int iBase, int *piResult) {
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
int parse_finite_double(const char *szValue, double *pdResult) {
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
