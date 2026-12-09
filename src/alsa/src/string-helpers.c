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

#define _GNU_SOURCE             /* for strnlen() */

#include <ctype.h>              /* for isspace() */
#include <errno.h>              /* for errno, ERANGE */
#include <limits.h>             /* for INT_MAX, INT_MIN */
#include <math.h>               /* for isfinite() */
#include <stdlib.h>             /* for strtod, strtol */
#include <string.h>             /* for str*, memcpy() */

#include "string-helpers.h"     /* string helpers */
#include "type-helpers.h"       /* boolean values */


/* *************************************************************************
 * Non-static functions
 * ************************************************************************* */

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
