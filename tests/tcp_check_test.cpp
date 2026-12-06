#include "tcp_check.h"
#include <lwip/sockets.h>
#include <cassert>
#include <cerrno>
#include <chrono>
#include <thread>

static bool inject_refusal;

int lwip_getsockopt(int fd, int level, int option, void* value, socklen_t* size) {
    if(!inject_refusal) return getsockopt(fd, level, option, value, size);
    assert(level == SOL_SOCKET && option == SO_ERROR && *size == sizeof(int));
    *static_cast<int*>(value) = ECONNREFUSED;
    inject_refusal = false;
    return 0;
}

static uint16_t bind_port(int socket) {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    assert(bind(socket, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0);
    socklen_t length = sizeof(address);
    assert(getsockname(socket, reinterpret_cast<sockaddr*>(&address), &length) == 0);
    return ntohs(address.sin_port);
}

static uint8_t await(uint8_t status) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while(status == WBLP_DIAG_RUNNING && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        status = tcp_check::poll();
    }
    return status;
}

int main() {
    uint8_t endpoint[WBLP_DIAG_ENDPOINT_LEN];
    auto parse = [&](const char* value) {
        return wblp_diag_parse_endpoint(reinterpret_cast<const uint8_t*>(value), strlen(value), endpoint);
    };
    assert(parse("192.168.1.10:65535"));
    assert(endpoint[0] == 192 && endpoint[3] == 10 && wblp_u16(endpoint + 4) == 65535);
    assert(!parse("192.168.1.10:65536"));
    assert(!parse("192.168.1.10:0"));
    assert(!parse("192.168.1.256:80"));
    assert(!parse("192.168.01.10:80"));
    assert(!parse("192.168.1.10:80:81"));
    assert(!parse("192.168.1:80"));
    assert(!parse("192.168.1.10:"));
    assert(!parse("224.0.0.1:80"));
    assert(!parse("127.0.0.1:80"));

    const uint8_t localhost[] = {127, 0, 0, 1};
    const int listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    assert(listener >= 0);
    const uint16_t open = bind_port(listener);
    assert(listen(listener, 3) == 0);
    assert(await(tcp_check::start(localhost, open)) == WBLP_DIAG_OK);
    assert(!tcp_check::active());
    const int accepted = accept(listener, nullptr, nullptr);
    assert(accepted >= 0);
    // The peer FIN can arrive after accept() returns. Wait for EOF without hanging.
    fd_set readable;
    FD_ZERO(&readable);
    FD_SET(accepted, &readable);
    timeval deadline{2, 0};
    assert(select(accepted + 1, &readable, nullptr, nullptr, &deadline) == 1);
    char unused;
    assert(recv(accepted, &unused, sizeof(unused), MSG_DONTWAIT) == 0);
    close(accepted);
    // Drive the SO_ERROR refusal path deterministically, including on platforms
    // that silently drop SYNs to a local port without a listener.
    inject_refusal = true;
    assert(await(tcp_check::start(localhost, open)) == WBLP_DIAG_REFUSED);
    assert(!inject_refusal && !tcp_check::active());
    close(listener);
    tcp_check::cancel();
    assert(!tcp_check::active() && tcp_check::poll() == WBLP_DIAG_IDLE);
}
