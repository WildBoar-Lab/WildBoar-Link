#include "http_head.h"
#include "tcp_check.h"
#include "tls_transport.h"
#include <cerrno>
#include <cstdio>
#include <lwip/sockets.h>

namespace {
enum class Phase { Idle, Connecting, Sending, Reading, Body };
Phase phase = Phase::Idle;
int connection = -1;
char request[288];
size_t requestLength = 0, sent = 0;
char line[192];
size_t used = 0, total = 0;
bool informationalHeaders = false, tls = false;
uint16_t code = 0, finalCode = 0;
uint32_t declaredLength = 0;
bool hasLength = false, invalidLength = false, hasTransferEncoding = false;
bool wantsPreview = false, sawType = false, plainText = false, hasContentEncoding = false;
uint8_t preview[WBLP_HTTP_PREVIEW_MAX];
size_t previewSize = 0, previewLimit = 0;

bool headerName(const char* name) {
    size_t i = 0;
    for(; name[i] && i < used; ++i) {
        char c = line[i];
        if(c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if(c != name[i]) return false;
    }
    return !name[i] && i < used && line[i] == ':';
}

bool plainType() {
    constexpr char mime[] = "text/plain";
    size_t i = sizeof("content-type");
    while(i < used && (line[i] == ' ' || line[i] == '\t')) ++i;
    for(size_t n = 0; mime[n]; ++n) {
        if(i == used) return false;
        char c = line[i++];
        if(c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if(c != mime[n]) return false;
    }
    while(i < used && (line[i] == ' ' || line[i] == '\t')) ++i;
    return i == used || line[i] == ';';
}

void parseLength() {
    size_t i = sizeof("content-length");
    while(i < used && (line[i] == ' ' || line[i] == '\t')) ++i;
    const size_t first = i;
    uint32_t value = 0;
    while(i < used && line[i] >= '0' && line[i] <= '9') {
        const uint32_t digit = line[i++] - '0';
        if(value > (UINT32_MAX - digit) / 10) {
            invalidLength = true;
            return;
        }
        value = value * 10 + digit;
    }
    const bool digits = i != first;
    while(i < used && (line[i] == ' ' || line[i] == '\t')) ++i;
    if(!digits || i != used || (hasLength && value != declaredLength)) {
        invalidLength = true;
        return;
    }
    declaredLength = value;
    hasLength = true;
}

uint8_t finish(uint8_t status) {
    http_head::cancel();
    return status;
}

bool retryable() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }

uint8_t parseLine() {
    if(!used || line[used - 1] != '\r') return WBLP_DIAG_FAILED;
    --used;
    if(informationalHeaders) {
        if(!used) informationalHeaders = false;
        return WBLP_DIAG_RUNNING;
    }
    if(finalCode) {
        if(!used) {
            code = finalCode;
            if(wantsPreview && code == 200 && plainText && !hasContentEncoding &&
               hasLength && !invalidLength && !hasTransferEncoding && declaredLength) {
                previewLimit = declaredLength < sizeof(preview) ? declaredLength : sizeof(preview);
                phase = Phase::Body;
                return WBLP_DIAG_RUNNING;
            }
            return WBLP_DIAG_OK;
        }
        if(headerName("content-length")) parseLength();
        if(headerName("transfer-encoding")) hasTransferEncoding = true;
        if(wantsPreview && headerName("content-encoding")) hasContentEncoding = true;
        if(wantsPreview && headerName("content-type")) {
            plainText = !sawType && plainType();
            sawType = true;
        }
        if(line[0] == ' ' || line[0] == '\t') invalidLength = true;
        return WBLP_DIAG_RUNNING;
    }
    if(used < 12 || memcmp(line, "HTTP/1.", 7) ||
       (line[7] != '0' && line[7] != '1') ||
       line[8] != ' ' || line[9] < '1' || line[9] > '5' ||
       line[10] < '0' || line[10] > '9' || line[11] < '0' || line[11] > '9' ||
       (used > 12 && line[12] != ' ')) return WBLP_DIAG_FAILED;
    const uint16_t status = (line[9] - '0') * 100 + (line[10] - '0') * 10 + line[11] - '0';
    if(status < 200 && status != 101) {
        informationalHeaders = true;
        return WBLP_DIAG_RUNNING;
    }
    finalCode = status;
    return WBLP_DIAG_RUNNING;
}
}

namespace http_head {
bool active() { return phase != Phase::Idle; }
uint16_t status_code() { return code; }
bool content_length(uint32_t& out) {
    if(!code || !hasLength || invalidLength || hasTransferEncoding) return false;
    out = declaredLength;
    return true;
}

void clear_preview() {
    wblp_clear_secret(preview, sizeof(preview));
    previewSize = previewLimit = 0;
}

size_t take_preview(uint8_t* out) {
    const size_t count = !active() && previewSize == previewLimit ? previewSize : 0;
    memcpy(out, preview, count);
    clear_preview();
    return count;
}

void cancel() {
    if(tls) tls_transport::close();
    else if(phase == Phase::Connecting) tcp_check::cancel();
    if(connection >= 0) lwip_close(connection);
    connection = -1;
    phase = Phase::Idle;
}

uint8_t start(const uint8_t* endpoint, size_t size, bool secure, uint32_t epoch, bool get, bool showPreview, bool post) {
    if(active()) return WBLP_DIAG_RUNNING;
    clear_preview();
    wantsPreview = get && showPreview && !post;
    sawType = plainText = hasContentEncoding = false;
    code = finalCode = 0;
    declaredLength = 0;
    hasLength = invalidLength = hasTransferEncoding = false;
    if(size < WBLP_DIAG_ENDPOINT_LEN || !wblp_diag_valid_endpoint(endpoint, WBLP_DIAG_ENDPOINT_LEN))
        return WBLP_DIAG_UNAVAILABLE;
    const uint8_t* hostname = endpoint + WBLP_DIAG_ENDPOINT_LEN;
    size_t hostLength = size - WBLP_DIAG_ENDPOINT_LEN;
    const uint8_t* delimiter = static_cast<const uint8_t*>(memchr(hostname, 0, hostLength));
    const char* path = "/";
    size_t pathLength = 1;
    if(delimiter) {
        const size_t prefix = delimiter - endpoint + 1;
        if(!wblp_http_valid_path(endpoint + prefix, size - prefix)) return WBLP_DIAG_UNAVAILABLE;
        path = reinterpret_cast<const char*>(endpoint + prefix);
        pathLength = size - prefix;
        hostLength = delimiter - hostname;
    }
    if(post && (!secure || !wblp_http_valid_post_path(reinterpret_cast<const uint8_t*>(path), pathLength)))
        return WBLP_DIAG_UNAVAILABLE;
    if(secure && !hostLength) return WBLP_DIAG_UNAVAILABLE;
    char host[WBLP_DIAG_NAME_MAX + 1];
    if(hostLength) {
        if(!wblp_diag_valid_name(hostname, hostLength)) return WBLP_DIAG_UNAVAILABLE;
        memcpy(host, hostname, hostLength);
        host[hostLength] = 0;
    } else {
        snprintf(host, sizeof(host), "%u.%u.%u.%u", endpoint[0], endpoint[1], endpoint[2], endpoint[3]);
    }
    const uint16_t port = wblp_u16(endpoint + 4);
    const int length = snprintf(request, sizeof(request),
                                "%s %.*s HTTP/1.1\r\nHost: %s:%u\r\nConnection: close\r\n",
                                post ? "POST" : get ? "GET" : "HEAD", (int)pathLength, path, host, (unsigned)port);
    if(length < 0 || (size_t)length >= sizeof(request)) return WBLP_DIAG_FAILED;
    const size_t remaining = sizeof(request) - length;
    const int tail = post ? snprintf(request + length, remaining,
                                    "Content-Type: text/plain\r\nContent-Length: %u\r\n\r\n%s",
                                    (unsigned)(sizeof(WBLP_HTTP_POST_BODY) - 1), WBLP_HTTP_POST_BODY) :
                            snprintf(request + length, remaining, "\r\n");
    if(tail < 0 || (size_t)tail >= remaining) return WBLP_DIAG_FAILED;
    requestLength = length + tail;
    used = sent = total = 0;
    informationalHeaders = false;
    tls = secure;
    const uint8_t status = tls ? tls_transport::start(endpoint, port, host, epoch) :
                                 tcp_check::start(endpoint, port, true);
    if(status == WBLP_DIAG_RUNNING) {
        phase = Phase::Connecting;
    } else if(status == WBLP_DIAG_OK) {
        if(!tls) {
            connection = tcp_check::take();
            if(connection < 0) return WBLP_DIAG_FAILED;
        }
        phase = Phase::Sending;
    } else {
        return status;
    }
    return WBLP_DIAG_RUNNING;
}

uint8_t poll() {
    if(phase == Phase::Idle) return WBLP_DIAG_IDLE;
    if(phase == Phase::Connecting) {
        const uint8_t status = tls ? tls_transport::poll() : tcp_check::poll();
        if(status == WBLP_DIAG_RUNNING) return status;
        if(status != WBLP_DIAG_OK) return finish(status);
        if(!tls) {
            connection = tcp_check::take();
            if(connection < 0) return finish(WBLP_DIAG_FAILED);
        }
        phase = Phase::Sending;
    }
    if(phase == Phase::Sending) {
        const ssize_t count = tls ? tls_transport::write(request + sent, requestLength - sent) :
                                    lwip_send(connection, request + sent, requestLength - sent, 0);
        if(tls ? count == tls_transport::Retry : count < 0 && retryable()) return WBLP_DIAG_RUNNING;
        if(count <= 0) return finish(tls ? WBLP_DIAG_TLS_FAILED : WBLP_DIAG_FAILED);
        sent += count;
        if(sent < requestLength) return WBLP_DIAG_RUNNING;
        phase = Phase::Reading;
    }
    char chunk[160];
    const ssize_t count = tls ? tls_transport::read(chunk, sizeof(chunk)) :
                                lwip_recv(connection, chunk, sizeof(chunk), 0);
    if(tls ? count == tls_transport::Retry : count < 0 && retryable()) return WBLP_DIAG_RUNNING;
    if(count <= 0) {
        if(phase == Phase::Body) {
            clear_preview();
            return finish(WBLP_DIAG_OK);
        }
        return finish(tls && count < 0 ? WBLP_DIAG_TLS_FAILED : WBLP_DIAG_FAILED);
    }
    for(ssize_t i = 0; i < count; ++i) {
        const uint8_t byte = chunk[i];
        if(phase == Phase::Body) {
            if(byte >= 32 && byte <= 126) preview[previewSize++] = byte;
            else if(byte == '\r' || byte == '\n' || byte == '\t') preview[previewSize++] = ' ';
            else {
                clear_preview();
                return finish(WBLP_DIAG_OK);
            }
            if(previewSize == previewLimit) return finish(WBLP_DIAG_OK);
            continue;
        }
        if(++total > 2048) return finish(WBLP_DIAG_FAILED);
        if(byte == '\n') {
            const uint8_t status = parseLine();
            if(status != WBLP_DIAG_RUNNING) return finish(status);
            used = 0;
        } else {
            if(!byte || used == sizeof(line)) return finish(WBLP_DIAG_FAILED);
            line[used++] = byte;
        }
    }
    return WBLP_DIAG_RUNNING;
}
}
