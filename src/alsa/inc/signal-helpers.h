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

#ifndef SIGNAL_HELPERS_H
#define SIGNAL_HELPERS_H

#include <poll.h>       /* for struct pollfd, nfds_t */

/* Install the handler of the termination signals (SIGINT and SIGTERM),
 * which makes is_service_running() return false from then on.
 *
 * The handler is installed without SA_RESTART,
 * so that ppoll() returns EINTR when interrupted. */
void install_termination_signal_handlers(void);

/* Return true until a termination signal (SIGINT or SIGTERM) arrives,
 * and false afterwards. */
int is_service_running(void);

/* Wait until at least one of the given poll descriptors is ready,
 * a termination signal arrives, or iTimeoutMs milliseconds have passed
 * (a negative iTimeoutMs means no timeout).
 *
 * Return ERR_OK in all these cases: the caller must test
 * is_service_running() first, and then the revents of the descriptors,
 * which are all zero unless a descriptor is ready.
 * Return ERR_ERROR_EVENT_WAIT if the wait itself (ppoll) failed,
 * whatever the poll descriptors are.
 *
 * NOTE: this is the only place where the service waits. */
int wait_for_events(
    struct pollfd *pPollDescriptors,
    nfds_t cPollDescriptors,
    int iTimeoutMs
);

#endif /* SIGNAL_HELPERS_H guard */
