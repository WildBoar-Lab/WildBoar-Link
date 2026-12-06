#pragma once
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>

int lwip_socket(int, int, int);
int lwip_close(int);
int lwip_ioctl(int, long, void*);
int lwip_bind(int, const sockaddr*, socklen_t);
int lwip_setsockopt(int, int, int, const void*, socklen_t);
ssize_t lwip_sendto(int, const void*, size_t, int, const sockaddr*, socklen_t);
ssize_t lwip_recvfrom(int, void*, size_t, int, sockaddr*, socklen_t*);
