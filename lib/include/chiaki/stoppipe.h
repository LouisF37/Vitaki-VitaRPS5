// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_STOPPIPE_H
#define CHIAKI_STOPPIPE_H

#include "sock.h"

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct chiaki_stop_pipe_t
{
#ifdef _WIN32
	WSAEVENT event;
#elif defined(__SWITCH__) || defined(__PSVITA__)
	// due to a lack pipe/event/socketpair
	// on switch env, we use a physical socket
	// to send/trigger the cancel signal
	struct sockaddr_in addr;
	// local stop socket file descriptor
	// this fd is audited by 'select' as
	// fd_set *readfds
	int fd;
#else
	int fds[2];
#endif
// #ifdef __PSVITA__
//   int epoll_fd;
// #endif
} ChiakiStopPipe;

struct sockaddr;

CHIAKI_EXPORT ChiakiErrorCode chiaki_stop_pipe_init(ChiakiStopPipe *stop_pipe);
CHIAKI_EXPORT void chiaki_stop_pipe_fini(ChiakiStopPipe *stop_pipe);
CHIAKI_EXPORT void chiaki_stop_pipe_stop(ChiakiStopPipe *stop_pipe);
CHIAKI_EXPORT ChiakiErrorCode chiaki_stop_pipe_select_single(ChiakiStopPipe *stop_pipe, chiaki_socket_t fd, bool write, uint64_t timeout_ms);
/**
 * Like connect(), but can be canceled by the stop pipe. Only makes sense with a non-blocking socket.
 */
CHIAKI_EXPORT ChiakiErrorCode chiaki_stop_pipe_connect(ChiakiStopPipe *stop_pipe, chiaki_socket_t fd, struct sockaddr *addr, size_t addrlen);
static inline ChiakiErrorCode chiaki_stop_pipe_sleep(ChiakiStopPipe *stop_pipe, uint64_t timeout_ms) { return chiaki_stop_pipe_select_single(stop_pipe, CHIAKI_INVALID_SOCKET, false, timeout_ms); }
CHIAKI_EXPORT ChiakiErrorCode chiaki_stop_pipe_reset(ChiakiStopPipe *stop_pipe);

/**
 * VitaPlay 0.1.37 (docs/design/streaming.md 22.1): a wait for one socket and the stop pipe that stays open.
 *
 * On the Vita select() is made of an epoll that is created, given both sockets, waited on and destroyed at each
 * call: 115 us of processor time at 333 MHz (logs of December 2026). Here the epoll is made once. Only for one
 * thread, and closed before the socket and the stop pipe are.
 */
typedef struct chiaki_stop_pipe_wait_t
{
	int epoll_fd; // -1: closed
} ChiakiStopPipeWait;

#define CHIAKI_STOP_PIPE_WAIT_CLOSED { -1 }

/** Opens the wait for fd to be readable. Not CHIAKI_ERR_SUCCESS: not possible here, use chiaki_stop_pipe_select_single(). */
CHIAKI_EXPORT ChiakiErrorCode chiaki_stop_pipe_wait_open(ChiakiStopPipeWait *wait, ChiakiStopPipe *stop_pipe, chiaki_socket_t fd);
/**
 * CHIAKI_ERR_SUCCESS: fd has something to say (a packet or an error, recv() tells). CHIAKI_ERR_CANCELED,
 * CHIAKI_ERR_TIMEOUT: as chiaki_stop_pipe_select_single(). Anything else: the wait is of no more use, close it.
 */
CHIAKI_EXPORT ChiakiErrorCode chiaki_stop_pipe_wait(ChiakiStopPipeWait *wait, uint64_t timeout_ms);
/** Any number of times. */
CHIAKI_EXPORT void chiaki_stop_pipe_wait_close(ChiakiStopPipeWait *wait);
static inline bool chiaki_stop_pipe_wait_is_open(const ChiakiStopPipeWait *wait) { return wait->epoll_fd >= 0; }

#ifdef __cplusplus
}
#endif

#endif // CHIAKI_STOPPIPE_H
