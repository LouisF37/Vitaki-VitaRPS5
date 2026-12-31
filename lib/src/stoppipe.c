// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <chiaki/stoppipe.h>
#include <chiaki/sock.h>
#include <chiaki/log.h>

#include <fcntl.h>

#ifdef _WIN32
#include <ws2tcpip.h>
#elif defined(__PSVITA__)
#include <psp2/net/net.h>
#else
#include <unistd.h>
#include <sys/socket.h>
#include <sys/select.h>
#ifdef __linux__
#include <sys/epoll.h>
#endif
#endif

CHIAKI_EXPORT ChiakiErrorCode chiaki_stop_pipe_init(ChiakiStopPipe *stop_pipe)
{
#ifdef _WIN32
	stop_pipe->event = WSACreateEvent();
	if(stop_pipe->event == WSA_INVALID_EVENT)
		return CHIAKI_ERR_UNKNOWN;
#elif defined(__SWITCH__) || defined(__PSVITA__)
	// currently pipe or socketpare are not available on switch or vita
	// use a custom udp socket as pipe

	// struct sockaddr_in addr;
	int addr_size = sizeof(stop_pipe->addr);

	stop_pipe->fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if(stop_pipe->fd < 0)
		return CHIAKI_ERR_UNKNOWN;
	stop_pipe->addr.sin_family = AF_INET;
	// bind to localhost
	stop_pipe->addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	// use a random port (dedicate one socket per object)
	stop_pipe->addr.sin_port = htons(0);
	// bind on localhostcreate UDP socket
	// VitaPlay 0.1.31: a stop pipe without an address never wakes the thread that waits on it.
	if(bind(stop_pipe->fd, (struct sockaddr *) &stop_pipe->addr, addr_size) < 0
		|| getsockname(stop_pipe->fd, (struct sockaddr *) &stop_pipe->addr, &addr_size) < 0)
	{
		close(stop_pipe->fd);
		return CHIAKI_ERR_UNKNOWN;
	}
	#ifdef __PSVITA__
	int nbio = 1;
	int r = setsockopt(stop_pipe->fd, SOL_SOCKET, SO_NONBLOCK, &nbio, sizeof(int));
	#else
	int r = fcntl(stop_pipe->fd, F_SETFL, O_NONBLOCK);
	#endif
	if(r == -1)
	{
		close(stop_pipe->fd);
		return CHIAKI_ERR_UNKNOWN;
	}
// #elif defined(__PSVITA__)
// 	int addr_size = sizeof(stop_pipe->addr);
// 	stop_pipe->fd = sceNetSocket("", SCE_NET_AF_INET, SCE_NET_SOCK_DGRAM, SCE_NET_IPPROTO_UDP);
// 	if (stop_pipe->fd < 0)
// 		return CHIAKI_ERR_UNKNOWN;
// 	stop_pipe->addr.sin_family = AF_INET;
// 	stop_pipe->addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
// 	stop_pipe->addr.sin_port = htons(0);
// 	int r = sceNetBind(stop_pipe->fd, (SceNetSockaddr *) &stop_pipe->addr, (unsigned int) addr_size);
// 	if (r < 0) {
// 		return CHIAKI_ERR_UNKNOWN;
// 	}
// 	sceNetGetsockname(stop_pipe->fd, (SceNetSockaddr *) &stop_pipe->addr, (unsigned int*) &addr_size);
// 	int val = 1;
// 	r = sceNetSetsockopt(stop_pipe->fd, SCE_NET_SOL_SOCKET, SCE_NET_SO_NBIO, &val, sizeof(val));
// 	if(r < 0) {
// 		sceNetSocketClose(stop_pipe->fd);
// 		return CHIAKI_ERR_UNKNOWN;
// 	}

// 	stop_pipe->epoll_fd = sceNetEpollCreate("chiaki-epoll", 0);
// 	if (stop_pipe->epoll_fd < 0) {
// 		return CHIAKI_ERR_UNKNOWN;
// 	}
#else
	int r = pipe(stop_pipe->fds);
	if(r < 0)
		return CHIAKI_ERR_UNKNOWN;
	r = fcntl(stop_pipe->fds[0], F_SETFL, O_NONBLOCK);
	if(r == -1)
	{
		close(stop_pipe->fds[0]);
		close(stop_pipe->fds[1]);
		return CHIAKI_ERR_UNKNOWN;
	}
#endif
	return CHIAKI_ERR_SUCCESS;
}

CHIAKI_EXPORT void chiaki_stop_pipe_fini(ChiakiStopPipe *stop_pipe)
{
#ifdef _WIN32
	WSACloseEvent(stop_pipe->event);
#elif defined(__SWITCH__)
	close(stop_pipe->fd);
#elif defined(__PSVITA__)
	close(stop_pipe->fd);
	// sceNetEpollDestroy(stop_pipe->epoll_fd);
#else
	close(stop_pipe->fds[0]);
	close(stop_pipe->fds[1]);
#endif
}

CHIAKI_EXPORT void chiaki_stop_pipe_stop(ChiakiStopPipe *stop_pipe)
{
#ifdef _WIN32
	WSASetEvent(stop_pipe->event);
#elif defined(__SWITCH__) || defined(__PSVITA__)
	// send to local socket (FIXME MSG_CONFIRM)
	sendto(stop_pipe->fd, "\x00", 1, 0,
		(struct sockaddr*)&stop_pipe->addr, sizeof(struct sockaddr_in));
// #elif defined(__PSVITA__)
// 	int r = sceNetSendto(stop_pipe->fd, "\x00", 1, 0, (SceNetSockaddr*)&stop_pipe->addr, sizeof(stop_pipe->addr));
// 	if (r < 0) {
// 	}
#else
	write(stop_pipe->fds[1], "\x00", 1);
#endif
}

CHIAKI_EXPORT ChiakiErrorCode chiaki_stop_pipe_select_single(ChiakiStopPipe *stop_pipe, chiaki_socket_t fd, bool write, uint64_t timeout_ms)
{
#ifdef _WIN32
	WSAEVENT events[2];
	DWORD events_count = 1;
	events[0] = stop_pipe->event;

	if(!CHIAKI_SOCKET_IS_INVALID(fd))
	{
		events_count = 2;
		events[1] = WSACreateEvent();
		if(events[1] == WSA_INVALID_EVENT)
			return CHIAKI_ERR_UNKNOWN;
		WSAEventSelect(fd, events[1], write ? FD_WRITE : FD_READ);
	}

	DWORD r = WSAWaitForMultipleEvents(events_count, events, FALSE, timeout_ms == UINT64_MAX ? WSA_INFINITE : (DWORD)timeout_ms, FALSE);

	if(events_count == 2)
		WSACloseEvent(events[1]);

	switch(r)
	{
		case WSA_WAIT_EVENT_0:
			return CHIAKI_ERR_CANCELED;
		case WSA_WAIT_EVENT_0+1:
			return CHIAKI_ERR_SUCCESS;
		case WSA_WAIT_TIMEOUT:
			return CHIAKI_ERR_TIMEOUT;
		default:
			return CHIAKI_ERR_UNKNOWN;
	}
// #elif defined(__PSVITA__)
// 	SceNetEpollEvent ev = {0};
// 	ev.events = SCE_NET_EPOLLIN | SCE_NET_EPOLLHUP;
// 	ev.data.fd = stop_pipe->fd;
// 	int r = sceNetEpollControl(stop_pipe->epoll_fd, SCE_NET_EPOLL_CTL_ADD, stop_pipe->fd, &ev);
// 	if (r < 0) {
// 		return CHIAKI_ERR_UNKNOWN;
// 	}

// 	if (!CHIAKI_SOCKET_IS_INVALID(fd)) {
// 		ev.events = (write ? SCE_NET_EPOLLOUT : SCE_NET_EPOLLIN) | SCE_NET_EPOLLHUP;
// 		ev.data.fd = fd;
// 		r = sceNetEpollControl(stop_pipe->epoll_fd, SCE_NET_EPOLL_CTL_ADD, fd, &ev);
// 		if (r < 0) {
// 			return CHIAKI_ERR_UNKNOWN;
// 		}
// 	}

// 	if (r == 0) {
// 		r = sceNetEpollWait(stop_pipe->epoll_fd, &ev, 1, timeout_ms * 1000);
// 	}

// 	sceNetEpollControl(stop_pipe->epoll_fd, SCE_NET_EPOLL_CTL_DEL, stop_pipe->fd, NULL);
// 	if (!CHIAKI_SOCKET_IS_INVALID(fd)) {
// 		sceNetEpollControl(stop_pipe->epoll_fd, SCE_NET_EPOLL_CTL_DEL, fd, NULL);
// 	}

// 	if(r < 0) {
// 		return CHIAKI_ERR_UNKNOWN;
// 	}

// 	if (ev.data.fd == stop_pipe->fd) {
// 		return CHIAKI_ERR_CANCELED;
// 	} else if (ev.data.fd == fd) {
// 		return CHIAKI_ERR_SUCCESS;
// 	}

// 	return CHIAKI_ERR_TIMEOUT;
#else
	fd_set rfds;
	FD_ZERO(&rfds);
#if defined(__SWITCH__) || defined(__PSVITA__)
	// push udp local socket as fd
	int stop_fd = stop_pipe->fd;
#else
	int stop_fd = stop_pipe->fds[0];
#endif
	FD_SET(stop_fd, &rfds);
	int nfds = stop_fd;


	fd_set wfds;
	FD_ZERO(&wfds);
	if(!CHIAKI_SOCKET_IS_INVALID(fd))
	{
		FD_SET(fd, write ? &wfds : &rfds);
		if(fd > nfds)
			nfds = fd;
	}
	nfds++;

	struct timeval timeout_s;
	struct timeval *timeout = NULL;
	if(timeout_ms != UINT64_MAX)
	{
		timeout_s.tv_sec = timeout_ms / 1000;
		timeout_s.tv_usec = (timeout_ms % 1000) * 1000;
		timeout = &timeout_s;
	}
	#ifdef __PSVITA__
	// workaround crash in newlib
	else {
		timeout_s.tv_sec = 999999999;
		timeout_s.tv_usec = 0;
		timeout = &timeout_s;
	}
	#endif
	
	int r;
	do
	{
		r = select(nfds, &rfds, write ? &wfds : NULL, NULL, timeout);
#ifdef _WIN32
	} while(r < 0 && WSAGetLastError() == WSAEINTR);
#else
	} while(r < 0 && errno == EINTR);
#endif

	if(r < 0)
	{
		// select() can fail on a transient kernel-side condition (ENOBUFS)
		// rather than a dead socket/link -- the same class of error
		// CHIAKI_SOCKET_RECV_ERR_TRANSIENT already classifies for recv().
		// Report it as a distinct code so the caller can retry with backoff
		// instead of tearing the connection down on the first hiccup. This
		// helper only classifies the errno; retry/backoff policy belongs to
		// the caller (see takion_recv() in takion.c). POSIX-only: this
		// select()-based branch is the `#else` of the outer `#ifdef _WIN32`
		// above (line 128) and never compiles on Windows, which instead takes
		// the WSAWaitForMultipleEvents() path and is intentionally left
		// unchanged here -- it still returns CHIAKI_ERR_UNKNOWN for every
		// non-timeout/non-cancel failure, including WSAENOBUFS. Scoped out of
		// this fix; wire it into that switch's `default:` case if Windows
		// needs the same transient-retry treatment later.
		if(CHIAKI_SOCKET_RECV_ERR_TRANSIENT)
			return CHIAKI_ERR_NETWORK_TRANSIENT;
		return CHIAKI_ERR_UNKNOWN;
	}

	if(FD_ISSET(stop_fd, &rfds))
		return CHIAKI_ERR_CANCELED;

	if(!CHIAKI_SOCKET_IS_INVALID(fd) && FD_ISSET(fd, write ? &wfds : &rfds))
		return CHIAKI_ERR_SUCCESS;

	return CHIAKI_ERR_TIMEOUT;
#endif
}

CHIAKI_EXPORT ChiakiErrorCode chiaki_stop_pipe_connect(ChiakiStopPipe *stop_pipe, chiaki_socket_t fd, struct sockaddr *addr, size_t addrlen)
{
	// #ifdef __PSVITA__
	// int r = sceNetConnect(fd, (SceNetSockaddr*) addr, addrlen);
	// int errno = r;
	// #else
	int r = connect(fd, addr, (socklen_t)addrlen);
	// #endif
	if(r >= 0)
		return CHIAKI_ERR_SUCCESS;

	if(CHIAKI_SOCKET_EINPROGRESS)
	{
		ChiakiErrorCode err = chiaki_stop_pipe_select_single(stop_pipe, fd, true, UINT64_MAX);
		if(err != CHIAKI_ERR_SUCCESS)
			return err;
	}
	else
	{
#ifdef _WIN32
		int err = WSAGetLastError();
		if(err == WSAECONNREFUSED)
			return CHIAKI_ERR_CONNECTION_REFUSED;
		else
			return CHIAKI_ERR_NETWORK;
// #elif defined(__PSVITA__)
// 	if (r == SCE_NET_ERROR_ECONNREFUSED)
// 			return CHIAKI_ERR_CONNECTION_REFUSED;
// 	else {
// 		return CHIAKI_ERR_NETWORK;
// 	}
#else
		if(errno == ECONNREFUSED)
			return CHIAKI_ERR_CONNECTION_REFUSED;
		else
			return CHIAKI_ERR_NETWORK;
#endif
	}

	struct sockaddr peer;
	socklen_t peerlen = sizeof(peer);
	if(getpeername(fd, &peer, &peerlen) == 0)
		return CHIAKI_ERR_SUCCESS;

	// #ifdef __PSVITA__
	// if (errno == SCE_NET_ERROR_ENOTCONN) {
	// #else
	if(errno != ENOTCONN) {
	// #endif
		return CHIAKI_ERR_UNKNOWN;
	}

#ifdef _WIN32
	int sockerr;
	socklen_t sockerr_sz = sizeof(sockerr);
	if(getsockopt(fd, SOL_SOCKET, SO_ERROR, (char*)(&sockerr), &sockerr_sz) < 0)
		return CHIAKI_ERR_UNKNOWN;
// #elif defined(__PSVITA__)
//	int sockerr;
// 	socklen_t sockerr_sz = sizeof(sockerr);
// 	if(sceNetGetsockopt(fd, SCE_NET_SOL_SOCKET, SCE_NET_SO_ERROR, &sockerr, &sockerr_sz) < 0)
// 		return CHIAKI_ERR_UNKNOWN;
#else
	int sockerr;
	socklen_t sockerr_sz = sizeof(sockerr);
	if(getsockopt(fd, SOL_SOCKET, SO_ERROR, &sockerr, &sockerr_sz) < 0)
		return CHIAKI_ERR_UNKNOWN;
#endif

#ifdef _WIN32
	switch(sockerr)
	{
		case WSAETIMEDOUT:
			return CHIAKI_ERR_TIMEOUT;
		case WSAECONNREFUSED:
			return CHIAKI_ERR_CONNECTION_REFUSED;
		case WSAEHOSTDOWN:
			return CHIAKI_ERR_HOST_DOWN;
		case WSAEHOSTUNREACH:
			return CHIAKI_ERR_HOST_UNREACH;
		default:
			return CHIAKI_ERR_UNKNOWN;
	}
// #elif defined(__PSVITA__)
// 	switch (sockerr) {
// 		case 0:
// 			return CHIAKI_ERR_SUCCESS; // I have no idea.
// 		case SCE_NET_ERROR_ETIMEDOUT:
// 			return CHIAKI_ERR_TIMEOUT;
// 		case SCE_NET_ERROR_ECONNREFUSED:
// 			return CHIAKI_ERR_CONNECTION_REFUSED;
// 		case SCE_NET_ERROR_EHOSTDOWN:
// 			return CHIAKI_ERR_HOST_DOWN;
// 		case SCE_NET_ERROR_EHOSTUNREACH:
// 			return CHIAKI_ERR_HOST_UNREACH;
// 		default:
// 			return CHIAKI_ERR_UNKNOWN;
// 	}
#else
	switch(sockerr)
	{
		case ETIMEDOUT:
			return CHIAKI_ERR_TIMEOUT;
		case ECONNREFUSED:
			return CHIAKI_ERR_CONNECTION_REFUSED;
		case EHOSTDOWN:
			return CHIAKI_ERR_HOST_DOWN;
		case EHOSTUNREACH:
			return CHIAKI_ERR_HOST_UNREACH;
		default:
			return CHIAKI_ERR_UNKNOWN;
	}
#endif
}

CHIAKI_EXPORT ChiakiErrorCode chiaki_stop_pipe_reset(ChiakiStopPipe *stop_pipe)
{
#ifdef _WIN32
	BOOL r = WSAResetEvent(stop_pipe->event);
	return r ? CHIAKI_ERR_SUCCESS : CHIAKI_ERR_UNKNOWN;
#elif defined(__SWITCH__) || defined(__PSVITA__)
	//FIXME
	uint8_t v;
	int r;
	while((r = read(stop_pipe->fd, &v, sizeof(v))) > 0);
	return r < 0 ? CHIAKI_ERR_UNKNOWN : CHIAKI_ERR_SUCCESS;
// #elif defined(__PSVITA__)
// 	int r;
// 	uint8_t v;
// 	while((r = /*sceNetRecv*/read(stop_pipe->fd, &v, sizeof(v)/*, 0*/)) > 0);
// 	return r < 0 ? CHIAKI_ERR_UNKNOWN : CHIAKI_ERR_SUCCESS;
#else
	uint8_t v;
	int r;
	while((r = read(stop_pipe->fds[0], &v, sizeof(v))) > 0);
	return r < 0 ? CHIAKI_ERR_UNKNOWN : CHIAKI_ERR_SUCCESS;
#endif
}

/* ---- VitaPlay 0.1.37 (docs/design/streaming.md 22.1): the wait that stays open ---- */

#define WAIT_FD 1
#define WAIT_STOP 2
/* Without a time limit: long enough to cost nothing, short enough that the sum fits an int. */
#define WAIT_SLICE_MS 60000

#if defined(__PSVITA__)

/* newlib's own table: the system's number of a socket, which select() looks up the same way
 * (libc/sys/vita/select.c). Only the first field is read, while the entry is held. */
typedef struct { int sce_uid; } VitaDescriptor;
extern VitaDescriptor *__vita_fd_grab(int fd);
extern int __vita_fd_drop(VitaDescriptor *descriptor);

static bool wait_add(int epoll_fd, int fd, uint32_t what)
{
	VitaDescriptor *descriptor = __vita_fd_grab(fd);
	if(!descriptor)
		return false;
	SceNetEpollEvent event = { 0 };
	event.events = SCE_NET_EPOLLIN;
	event.data.u32 = what;
	int r = sceNetEpollControl(epoll_fd, SCE_NET_EPOLL_CTL_ADD, descriptor->sce_uid, &event);
	__vita_fd_drop(descriptor);
	return r >= 0;
}

/* The events that came as WAIT_FD | WAIT_STOP, 0 after timeout_ms, negative: the wait is broken. */
static int wait_once(int epoll_fd, int timeout_ms)
{
	SceNetEpollEvent events[2] = { 0 };
	int n = sceNetEpollWait(epoll_fd, events, 2, timeout_ms * 1000);
	if(n == (int)SCE_NET_ERROR_EINTR)
		return 0;
	int came = n < 0 ? -1 : 0;
	for(int i = 0; i < n; i++)
		came |= (int)events[i].data.u32;
	return came;
}

#define WAIT_CREATE() sceNetEpollCreate("chiaki", 0)
#define WAIT_DESTROY(epoll_fd) sceNetEpollDestroy(epoll_fd)
#define WAIT_STOP_FD(stop_pipe) (stop_pipe)->fd

#elif defined(__linux__)

/* For the tests: the same events, the same answers. */
static bool wait_add(int epoll_fd, int fd, uint32_t what)
{
	struct epoll_event event = { 0 };
	event.events = EPOLLIN;
	event.data.u32 = what;
	return epoll_ctl(epoll_fd, EPOLL_CTL_ADD, fd, &event) == 0;
}

static int wait_once(int epoll_fd, int timeout_ms)
{
	struct epoll_event events[2];
	int n = epoll_wait(epoll_fd, events, 2, timeout_ms);
	if(n < 0 && errno == EINTR)
		return 0;
	int came = n < 0 ? -1 : 0;
	for(int i = 0; i < n; i++)
		came |= (int)events[i].data.u32;
	return came;
}

#define WAIT_CREATE() epoll_create1(0)
#define WAIT_DESTROY(epoll_fd) close(epoll_fd)
#define WAIT_STOP_FD(stop_pipe) (stop_pipe)->fds[0]

#endif

CHIAKI_EXPORT ChiakiErrorCode chiaki_stop_pipe_wait_open(ChiakiStopPipeWait *wait, ChiakiStopPipe *stop_pipe, chiaki_socket_t fd)
{
	wait->epoll_fd = -1;
#ifdef WAIT_CREATE
	if(CHIAKI_SOCKET_IS_INVALID(fd))
		return CHIAKI_ERR_INVALID_DATA;
	int epoll_fd = WAIT_CREATE();
	if(epoll_fd < 0)
		return CHIAKI_ERR_UNKNOWN;
	if(!wait_add(epoll_fd, WAIT_STOP_FD(stop_pipe), WAIT_STOP) || !wait_add(epoll_fd, fd, WAIT_FD))
	{
		WAIT_DESTROY(epoll_fd);
		return CHIAKI_ERR_UNKNOWN;
	}
	wait->epoll_fd = epoll_fd;
	return CHIAKI_ERR_SUCCESS;
#else
	(void)stop_pipe;
	(void)fd;
	return CHIAKI_ERR_UNKNOWN;
#endif
}

CHIAKI_EXPORT ChiakiErrorCode chiaki_stop_pipe_wait(ChiakiStopPipeWait *wait, uint64_t timeout_ms)
{
#ifdef WAIT_CREATE
	if(wait->epoll_fd < 0)
		return CHIAKI_ERR_UNINITIALIZED;
	while(true)
	{
		int slice_ms = timeout_ms < WAIT_SLICE_MS ? (int)timeout_ms : WAIT_SLICE_MS;
		int came = wait_once(wait->epoll_fd, slice_ms);
		if(came < 0)
			return CHIAKI_ERR_UNKNOWN;
		if(came & WAIT_STOP)
			return CHIAKI_ERR_CANCELED;
		if(came & WAIT_FD)
			return CHIAKI_ERR_SUCCESS;
		if(timeout_ms != UINT64_MAX)
		{
			timeout_ms -= (uint64_t)slice_ms;
			if(timeout_ms == 0)
				return CHIAKI_ERR_TIMEOUT;
		}
	}
#else
	(void)wait;
	(void)timeout_ms;
	return CHIAKI_ERR_UNINITIALIZED;
#endif
}

CHIAKI_EXPORT void chiaki_stop_pipe_wait_close(ChiakiStopPipeWait *wait)
{
#ifdef WAIT_CREATE
	if(wait->epoll_fd >= 0)
		WAIT_DESTROY(wait->epoll_fd);
#endif
	wait->epoll_fd = -1;
}
