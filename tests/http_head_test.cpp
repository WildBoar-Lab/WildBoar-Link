#include "http_head.h"
#include "tls_transport.h"
#include <lwip/sockets.h>
#include <cassert>
#include <chrono>
#include <csignal>
#include <string>
#include <thread>

int lwip_connect(int client, const sockaddr* address, socklen_t size) {
    assert(size == sizeof(sockaddr_in));
    sockaddr_in local = *reinterpret_cast<const sockaddr_in*>(address);
    local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return connect(client, reinterpret_cast<sockaddr*>(&local), sizeof(local));
}

int lwip_getsockopt(int fd, int level, int option, void* value, socklen_t* size) {
    return getsockopt(fd, level, option, value, size);
}

// A rejected TLS peer must not fall back to the underlying TCP/HTTP transport.
namespace tls_transport {
uint8_t start(const uint8_t*, uint16_t, const char*, uint32_t) { return WBLP_DIAG_RUNNING; }
bool accepted;
std::string request;
uint8_t poll() { return accepted ? WBLP_DIAG_OK : WBLP_DIAG_CERTIFICATE; }
ssize_t write(const void* data, size_t size) {
    assert(accepted);
    request.append(static_cast<const char*>(data), size);
    return size;
}
ssize_t read(void* out, size_t size) {
    assert(accepted);
    constexpr char redirect[] = "HTTP/1.1 302 Found\r\nLocation: https://other.test/\r\n\r\n";
    assert(size >= sizeof(redirect) - 1);
    memcpy(out, redirect, sizeof(redirect) - 1);
    return sizeof(redirect) - 1;
}
void close() {}
}

static void run(const std::string& response, uint8_t state, uint16_t expectedCode, bool get = false, const char* path = nullptr, int64_t expectedLength = -1, bool preview = false, const std::string& expectedPreview = {}) {
    const int listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    assert(listener >= 0);
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    assert(bind(listener, reinterpret_cast<sockaddr*>(&local), sizeof(local)) == 0);
    socklen_t size = sizeof(local);
    assert(getsockname(listener, reinterpret_cast<sockaddr*>(&local), &size) == 0);
    assert(listen(listener, 1) == 0);
    const uint16_t port = ntohs(local.sin_port);
    const uint8_t endpoint[] = {192, 0, 2, 1, static_cast<uint8_t>(port),
        static_cast<uint8_t>(port >> 8), 'l', 'a', 'b', '.', 't', 'e', 's', 't'};

    std::string payload(reinterpret_cast<const char*>(endpoint), sizeof(endpoint));
    if(path) {
        payload.push_back(0);
        payload.append(path);
    }
    std::thread server([&] {
        const int fd = accept(listener, nullptr, nullptr);
        assert(fd >= 0);
        std::string request;
        char buf[128];
        while(request.find("\r\n\r\n") == std::string::npos) {
            const auto n = recv(fd, buf, sizeof(buf), 0);
            assert(n > 0);
            request.append(buf, n);
        }
        assert(request == std::string(get ? "GET" : "HEAD") + " " + (path ? path : "/") + " HTTP/1.1\r\nHost: lab.test:" + std::to_string(port) +
                          "\r\nConnection: close\r\n\r\n");
        for(char byte : response) {
            if(send(fd, &byte, 1, 0) != 1) break;
        }
        close(fd);
    });
    uint8_t status = http_head::start(reinterpret_cast<const uint8_t*>(payload.data()), payload.size(), false, 0, get, preview);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while(status == WBLP_DIAG_RUNNING && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        status = http_head::poll();
    }
    assert(status == state && http_head::status_code() == expectedCode && !http_head::active());
    uint32_t length = 0;
    assert(http_head::content_length(length) == (expectedLength >= 0));
    if(expectedLength >= 0) assert(length == static_cast<uint32_t>(expectedLength));
    uint8_t text[WBLP_HTTP_PREVIEW_MAX];
    const size_t sizeRead = http_head::take_preview(text);
    assert(std::string(reinterpret_cast<const char*>(text), sizeRead) == expectedPreview);
    assert(http_head::take_preview(text) == 0);
    server.join();
    close(listener);
}

int main() {
    std::signal(SIGPIPE, SIG_IGN);
    run("HTTP/1.1 405 Method Not Allowed\r\n\r\n", WBLP_DIAG_OK, 405, true);
    run("HTTP/1.1 103 Early Hints\r\nLink: </sample>; rel=preload\r\n\r\nHTTP/1.1 302 Found\r\n\r\n",
        WBLP_DIAG_OK, 302);
    run("HTTP/1.0 204 No Content\r\n\r\n", WBLP_DIAG_OK, 204);
    run("HTTP/1.1 2000 Invalid\r\n", WBLP_DIAG_FAILED, 0);
    run("HTTP/1.1 200 truncated", WBLP_DIAG_FAILED, 0);
    run("HTTP/1.1 200 OK\r\n\r\n", WBLP_DIAG_OK, 200, true, "/health?verbose=0");
    run("HTTP/1.0 204 No Content\r\n\r\n", WBLP_DIAG_OK, 204, false, "/status");
    run("HTTP/1.1 200 OK\r\ncOnTeNt-LeNgTh:\t4294967295 \r\n\r\n", WBLP_DIAG_OK, 200,
        false, nullptr, UINT32_MAX);
    run("HTTP/1.1 200 OK\r\nContent-Length: 0\r\nContent-Length: 0\r\n\r\n", WBLP_DIAG_OK, 200,
        true, "/health", 0);
    run("HTTP/1.1 103 Early Hints\r\nContent-Length: 42\r\n\r\nHTTP/1.1 200 OK\r\n\r\n",
        WBLP_DIAG_OK, 200);
    run("HTTP/1.1 200 OK\r\nContent-Length: 1\r\nContent-Length: 2\r\n\r\n", WBLP_DIAG_OK, 200);
    run("HTTP/1.1 200 OK\r\nContent-Length: 4294967296\r\n\r\n", WBLP_DIAG_OK, 200);
    run("HTTP/1.1 200 OK\r\nContent-Length: 7\r\nTransfer-Encoding: chunked\r\n\r\n",
        WBLP_DIAG_OK, 200);
    run("HTTP/1.1 200 OK\r\nContent-Length: 7\r\n", WBLP_DIAG_FAILED, 0);
    const std::string plain = "HTTP/1.1 200 OK\r\nContent-Type: Text/Plain; charset=utf-8\r\n"
                              "Content-Length: 6\r\n\r\nHi\r\nOK";
    run(plain, WBLP_DIAG_OK, 200, true, nullptr, 6, true, "Hi  OK");
    run(plain, WBLP_DIAG_OK, 200, true, nullptr, 6);
    run(plain, WBLP_DIAG_OK, 200, false, nullptr, 6, true);
    run("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 101\r\n\r\n" + std::string(101, 'x'),
        WBLP_DIAG_OK, 200, true, nullptr, 101, true, std::string(WBLP_HTTP_PREVIEW_MAX, 'x'));
    run("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nContent-Length: 1\r\n\r\nx",
        WBLP_DIAG_OK, 200, true, nullptr, 1, true);
    run("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 1\r\nContent-Encoding: gzip\r\n\r\nx",
        WBLP_DIAG_OK, 200, true, nullptr, 1, true);
    run("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 1\r\n\r\n\x1b",
        WBLP_DIAG_OK, 200, true, nullptr, 1, true);
    run("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 9\r\n\r\nshort",
        WBLP_DIAG_OK, 200, true, nullptr, 9, true);
    run("HTTP/1.1 302 Found\r\nContent-Type: text/plain\r\nContent-Length: 1\r\n\r\nx",
        WBLP_DIAG_OK, 302, true, nullptr, 1, true);
    const uint8_t badPath[] = {192, 0, 2, 1, 80, 0, 'a', 0, '/', '\r', '\n'};
    assert(http_head::start(badPath, sizeof(badPath)) == WBLP_DIAG_UNAVAILABLE);
    assert(!wblp_http_valid_path(reinterpret_cast<const uint8_t*>("//other"), 7));
    assert(!wblp_http_valid_path(reinterpret_cast<const uint8_t*>("/#fragment"), 10));
    const uint8_t bad[] = {192, 0, 2, 1, 80, 0, 'a', '\r', '\n', 'X'};
    assert(http_head::start(bad, sizeof(bad)) == WBLP_DIAG_UNAVAILABLE);
    const uint8_t tls[] = {192, 0, 2, 1, 187, 1, 'l', 'a', 'b', '.', 't', 'e', 's', 't'};
    assert(http_head::start(tls, sizeof(tls), true, 1735689600) == WBLP_DIAG_RUNNING);
    assert(http_head::poll() == WBLP_DIAG_CERTIFICATE && !http_head::active());
    assert(http_head::start(tls, sizeof(tls), false, 0, false, false, true) == WBLP_DIAG_UNAVAILABLE);
    assert(http_head::start(tls, sizeof(tls), true, 1735689600, false, false, true) == WBLP_DIAG_RUNNING);
    assert(http_head::poll() == WBLP_DIAG_CERTIFICATE && tls_transport::request.empty());
    const uint8_t unsafe[] = {192, 0, 2, 1, 187, 1, 'a', 0, '/', '?', 'a'};
    assert(http_head::start(unsafe, sizeof(unsafe), true, 1735689600, false, false, true) == WBLP_DIAG_UNAVAILABLE);
    tls_transport::accepted = true;
    assert(http_head::start(tls, sizeof(tls), true, 1735689600, false, false, true) == WBLP_DIAG_RUNNING);
    assert(http_head::poll() == WBLP_DIAG_OK && http_head::status_code() == 302 && !http_head::active());
    const std::string body = WBLP_HTTP_POST_BODY;
    const std::string expected = "POST / HTTP/1.1\r\nHost: lab.test:443\r\nConnection: close\r\n"
                                 "Content-Type: text/plain\r\nContent-Length: " +
                                 std::to_string(body.size()) + "\r\n\r\n" + body;
    assert(tls_transport::request == expected);
    assert(http_head::poll() == WBLP_DIAG_IDLE && tls_transport::request == expected);
}
