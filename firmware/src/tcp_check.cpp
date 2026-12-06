#include "tcp_check.h"
#include <cerrno>
#include <lwip/sockets.h>

namespace {
int connection = -1;
bool keepConnected = false, readySocket = false;

uint8_t finish(int error) {
    if(!error && keepConnected) {
        readySocket = true;
        return WBLP_DIAG_OK;
    }
    tcp_check::cancel();
    switch(error) {
    case 0: return WBLP_DIAG_OK;
    case ECONNREFUSED: return WBLP_DIAG_REFUSED;
    case ETIMEDOUT: return WBLP_DIAG_TIMEOUT;
    case ENETUNREACH:
    case EHOSTUNREACH: return WBLP_DIAG_UNREACHABLE;
    default: return WBLP_DIAG_FAILED;
    }
}
}

namespace tcp_check {
bool active() { return connection >= 0; }

void cancel() {
    if(active()) lwip_close(connection);
    connection = -1;
    readySocket = false;
}

int take() {
    if(!readySocket) return -1;
    const int socket = connection;
    connection = -1;
    readySocket = false;
    return socket;
}

uint8_t start(const uint8_t* address, uint16_t port, bool retain) {
    if(active()) return WBLP_DIAG_RUNNING;
    keepConnected = retain;
    connection = lwip_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if(!active()) return WBLP_DIAG_FAILED;
    if(connection >= LWIP_SELECT_MAXNFDS) return finish(EINVAL);
    int nonblocking = 1;
    if(lwip_ioctl(connection, FIONBIO, &nonblocking) < 0) return finish(errno);

    sockaddr_in peer{};
    peer.sin_family = AF_INET;
    peer.sin_port = htons(port);
    memcpy(&peer.sin_addr.s_addr, address, 4);
    if(lwip_connect(connection, reinterpret_cast<sockaddr*>(&peer), sizeof(peer)) == 0) return finish(0);
    const int error = errno;
    return error == EINPROGRESS || error == EALREADY || error == EWOULDBLOCK ?
               WBLP_DIAG_RUNNING : finish(error);
}

uint8_t poll() {
    if(!active()) return WBLP_DIAG_IDLE;
    if(readySocket) return WBLP_DIAG_OK;
    fd_set writes, exceptions;
    FD_ZERO(&writes);
    FD_ZERO(&exceptions);
    FD_SET(connection, &writes);
    FD_SET(connection, &exceptions);
    timeval immediate{};
    const int ready = lwip_select(connection + 1, nullptr, &writes, &exceptions, &immediate);
    if(!ready || (ready < 0 && errno == EINTR)) return WBLP_DIAG_RUNNING;
    if(ready < 0) return finish(errno);
    int error = 0;
    socklen_t length = sizeof(error);
    if(lwip_getsockopt(connection, SOL_SOCKET, SO_ERROR, &error, &length) < 0) return finish(errno);
    return finish(error);
}
}
