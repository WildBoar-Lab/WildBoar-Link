#pragma once
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#define LWIP_SELECT_MAXNFDS FD_SETSIZE
#define lwip_socket socket
#define lwip_ioctl ioctl
#ifdef TEST_HTTP_LOOPBACK
int lwip_connect(int, const sockaddr*, socklen_t);
#else
#define lwip_connect connect
#endif
#define lwip_select select
int lwip_getsockopt(int, int, int, void*, socklen_t*);
#define lwip_close close
#define lwip_send send
#define lwip_recv recv
