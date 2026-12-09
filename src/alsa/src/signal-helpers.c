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

#include <errno.h>                          /* for errno, EINTR */
#include <poll.h>                           /* for ppoll(), struct pollfd */
#include <signal.h>                         /* for sig* */
#include <string.h>                         /* for memset(), strerror() */
#include <time.h>                           /* for struct timespec */

#include "error-helpers.h"                  /* error codes */
#include "log-helpers.h"                    /* log helpers */
#include "signal-helpers.h"                 /* termination signals and event wait */
#include "type-helpers.h"                   /* boolean values */


/* Flag tracking whether the service is running or not:
 * it is set to false by the handler of the termination signals */
static volatile sig_atomic_t gbServiceIsRunning = (sig_atomic_t)BOOL_TRUE;


/* *************************************************************************
 * Static functions
 * ************************************************************************* */

/* Handler of the termination signals (SIGINT and SIGTERM) */
static void termination_signal_handler(int iSignal) {
    (void)iSignal;
    gbServiceIsRunning = (sig_atomic_t)BOOL_FALSE;
}


/* *************************************************************************
 * Non-static functions
 * ************************************************************************* */

void install_termination_signal_handlers(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = termination_signal_handler;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
}

int is_service_running(void) {
    return BOOL_IS_TRUE(gbServiceIsRunning) ? BOOL_TRUE : BOOL_FALSE;
}

int wait_for_events(
    struct pollfd *pPollDescriptors,
    nfds_t cPollDescriptors,
    int iTimeoutMs
) {
    int iRet = ERR_OK;
    int iPollErrno = 0;
    sigset_t stSignalsToBlock;
    sigset_t stOriginalMask;
    struct timespec stTimeout;
    struct timespec *pTimeout = NULL;

    /* Signals that stop the service, see the signal handler */
    sigemptyset(&stSignalsToBlock);
    sigaddset(&stSignalsToBlock, SIGINT);
    sigaddset(&stSignalsToBlock, SIGTERM);

    if (iTimeoutMs >= 0) {
        stTimeout.tv_sec = iTimeoutMs / 1000;
        stTimeout.tv_nsec = (iTimeoutMs % 1000) * 1000000L;
        pTimeout = &stTimeout;
    }

    /* ppoll() does not touch the revents if it fails or is not called */
    for (nfds_t i = 0; i < cPollDescriptors; i++) {
        pPollDescriptors[i].revents = 0;
    }

    /* Block the termination signals while testing the flag:
     * a signal arriving from here on stays pending until ppoll(),
     * which unblocks it atomically as it starts waiting,
     * so it cannot be missed. */
    sigprocmask(SIG_BLOCK, &stSignalsToBlock, &stOriginalMask);
    if (BOOL_IS_FALSE(gbServiceIsRunning)) {
        sigprocmask(SIG_SETMASK, &stOriginalMask, NULL);
        return ERR_OK;
    }

    /* Wait for the next event, signal, or timeout,
     * then restore the signal mask, so that the caller
     * runs with the termination signals unblocked.
     * errno is saved first, since sigprocmask() might change it. */
    iRet = ppoll(
        pPollDescriptors,
        cPollDescriptors,
        pTimeout,
        &stOriginalMask
    );
    iPollErrno = errno;
    sigprocmask(SIG_SETMASK, &stOriginalMask, NULL);

    if (ERR_SYSCALL_CODE_IS_ERROR(iRet)) {
        /* ppoll returned an error: inspect its errno */
        if (iPollErrno == EINTR) {
            /* system call ppoll interrupted by a signal:
             * the caller tests the flag again */
            return ERR_OK;
        }
        /* in all other cases (EFAULT, EINVAL, ENOMEM), error out */
        log_error("Event wait error (ppoll): %s", strerror(iPollErrno));
        return ERR_ERROR_EVENT_WAIT;
    }

    return ERR_OK;
}
