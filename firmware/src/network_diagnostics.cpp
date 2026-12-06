#include "network_diagnostics.h"
#include "network_station.h"
#include "dns_message.h"
#include "tcp_check.h"
#include "http_head.h"
#include <Arduino.h>
#include <atomic>
#include <cerrno>
#include <esp_system.h>
#include <lwip/sockets.h>
#include <ping/ping_sock.h>

namespace {
uint8_t result[WBLP_DIAG_HTTP_RESULT_LEN];
uint32_t started = 0;
esp_ping_handle_t ping = nullptr;
ip_addr_t pingTarget{};
std::atomic<bool> pingDone{false};
std::atomic<uint32_t> pingTime{0}, pingSent{0}, pingReceived{0};
int dnsSocket = -1;
uint8_t hostname[WBLP_DIAG_NAME_MAX];
size_t hostnameLength = 0;
uint16_t dnsId = 0;
uint8_t rangeState = WBLP_RANGE_IDLE, rangeProgress = 0;
uint8_t rangeFirst[4], rangeLocal[4], rangeMask[4];
uint32_t rangeFound = 0;
bool rangePing = false;

void stopDns() {
    if(dnsSocket >= 0) lwip_close(dnsSocket);
    dnsSocket = -1;
}

bool usable(const uint8_t* address) {
    return address[0] > 0 && address[0] != 127 && address[0] < 224;
}

void pingReply(esp_ping_handle_t handle, void*) {
    ip_addr_t source{};
    uint32_t time = 0;
    if(esp_ping_get_profile(handle, ESP_PING_PROF_IPADDR, &source, sizeof(source)) == ESP_OK &&
       ip_addr_cmp(&source, &pingTarget) &&
       esp_ping_get_profile(handle, ESP_PING_PROF_TIMEGAP, &time, sizeof(time)) == ESP_OK) {
        pingTime.fetch_add(time);
        pingReceived.fetch_add(1);
    }
}

void pingEnd(esp_ping_handle_t handle, void*) {
    uint32_t sent = 0;
    esp_ping_get_profile(handle, ESP_PING_PROF_REQUEST, &sent, sizeof(sent));
    pingSent.store(sent);
    pingDone.store(true);
}

bool startPing(const uint8_t* address, unsigned count, unsigned timeout) {
    esp_ping_config_t config = ESP_PING_DEFAULT_CONFIG();
    config.count = count;
    config.interval_ms = 450;
    config.timeout_ms = timeout;
    config.data_size = 16;
    IP_ADDR4(&pingTarget, address[0], address[1], address[2], address[3]);
    config.target_addr = pingTarget;
    esp_ping_callbacks_t callbacks{};
    callbacks.on_ping_success = pingReply;
    callbacks.on_ping_end = pingEnd;
    pingDone.store(false);
    pingTime.store(0);
    pingReceived.store(0);
    if(esp_ping_new_session(&config, &callbacks, &ping) != ESP_OK) {
        ping = nullptr;
        return false;
    }
    if(esp_ping_start(ping) != ESP_OK) {
        esp_ping_delete_session(ping);
        ping = nullptr;
        return false;
    }
    started = millis();
    return true;
}

void rangeNext() {
    for(; rangeProgress < WBLP_RANGE_WIDTH; ++rangeProgress) {
        uint8_t target[4];
        memcpy(target, rangeFirst, sizeof(target));
        target[3] += rangeProgress;
        if(!wblp_range_target(rangeLocal, rangeMask, target)) continue;
        rangePing = startPing(target, 1, 250);
        if(!rangePing) rangeState = WBLP_RANGE_FAILED;
        return;
    }
    rangeState = WBLP_RANGE_READY;
}

void init(uint8_t kind) {
    memset(result, 0, sizeof(result));
    result[0] = kind;
    result[1] = WBLP_DIAG_UNAVAILABLE;
}
}

namespace network_diagnostics {
void gateway(const uint8_t* address) {
    if(ping || dnsSocket >= 0 || tcp_check::active() || http_head::active()) {
        if(result[1] != WBLP_DIAG_RUNNING) init(WBLP_DIAG_PING);
        return;
    }
    init(WBLP_DIAG_PING);
    if(!usable(address)) return;
    if(!startPing(address, WBLP_DIAG_PING_COUNT, 650)) {
        result[1] = WBLP_DIAG_FAILED;
        return;
    }
    result[1] = WBLP_DIAG_RUNNING;
    started = millis();
}

void lookup(const uint8_t* server, const uint8_t* name, size_t size) {
    if(ping || dnsSocket >= 0 || tcp_check::active() || http_head::active()) {
        if(result[1] != WBLP_DIAG_RUNNING) init(WBLP_DIAG_DNS);
        return;
    }
    init(WBLP_DIAG_DNS);
    if(!usable(server) || !wblp_diag_valid_name(name, size)) return;
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = htons(53);
    memcpy(&to.sin_addr.s_addr, server, 4);
    dnsSocket = lwip_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    dnsId = static_cast<uint16_t>(esp_random());
    uint8_t query[WBLP_DIAG_NAME_MAX + 18];
    const size_t length = dns_message::query(query, dnsId, name, size);
    int nonblock = 1;
    if(dnsSocket < 0 || !length || lwip_ioctl(dnsSocket, FIONBIO, &nonblock) < 0 ||
       lwip_connect(dnsSocket, reinterpret_cast<sockaddr*>(&to), sizeof(to)) < 0 ||
       lwip_send(dnsSocket, query, length, 0) != static_cast<ssize_t>(length)) {
        stopDns();
        result[1] = WBLP_DIAG_FAILED;
        return;
    }
    memcpy(hostname, name, size);
    hostnameLength = size;
    started = millis();
    result[1] = WBLP_DIAG_RUNNING;
}

void tcp(const uint8_t* endpoint, size_t size) {
    if(ping || dnsSocket >= 0 || tcp_check::active() || http_head::active()) {
        if(result[1] != WBLP_DIAG_RUNNING) init(WBLP_DIAG_TCP);
        return;
    }
    init(WBLP_DIAG_TCP);
    if(!wblp_diag_valid_endpoint(endpoint, size)) return;
    result[2] = endpoint[4];
    result[3] = endpoint[5];
    memcpy(result + 6, endpoint, 4);
    started = millis();
    result[1] = tcp_check::start(endpoint, wblp_u16(endpoint + 4));
}

void head(const uint8_t* endpoint, size_t size, bool secure, bool get, bool preview, bool post) {
    const uint8_t kind = secure ? WBLP_DIAG_HTTPS : WBLP_DIAG_HTTP;
    if(ping || dnsSocket >= 0 || tcp_check::active() || http_head::active()) {
        if(result[1] != WBLP_DIAG_RUNNING) init(kind);
        return;
    }
    init(kind);
    if(size < WBLP_DIAG_ENDPOINT_LEN || !wblp_diag_valid_endpoint(endpoint, WBLP_DIAG_ENDPOINT_LEN))
        return;
    result[2] = endpoint[4];
    result[3] = endpoint[5];
    memcpy(result + 6, endpoint, 4);
    started = millis();
    if(secure) {
        const size_t prefix = WBLP_DIAG_ENDPOINT_LEN + WBLP_DIAG_TLS_EPOCH_LEN;
        if(size <= prefix || size - prefix > WBLP_DIAG_NAME_MAX + 1 + WBLP_HTTP_PATH_MAX) return;
        uint8_t target[WBLP_DIAG_ENDPOINT_LEN + WBLP_DIAG_NAME_MAX + 1 + WBLP_HTTP_PATH_MAX];
        memcpy(target, endpoint, WBLP_DIAG_ENDPOINT_LEN);
        memcpy(target + WBLP_DIAG_ENDPOINT_LEN, endpoint + prefix, size - prefix);
        result[1] = http_head::start(target, WBLP_DIAG_ENDPOINT_LEN + size - prefix,
                                    true, wblp_u32(endpoint + WBLP_DIAG_ENDPOINT_LEN), get, preview, post);
    } else {
        result[1] = http_head::start(endpoint, size, false, 0, get, preview, post);
    }
}

void range_start(uint8_t block) {
    if(rangeState == WBLP_RANGE_RUNNING) return;
    rangeState = WBLP_RANGE_FAILED;
    rangeProgress = 0;
    rangeFound = 0;
    if(block >= WBLP_RANGE_BLOCKS || ping || dnsSocket >= 0 ||
       tcp_check::active() || http_head::active() ||
       !network_station::local_network(rangeLocal, rangeMask)) return;
    memcpy(rangeFirst, rangeLocal, sizeof(rangeFirst));
    rangeFirst[3] = block * WBLP_RANGE_WIDTH;
    rangeState = WBLP_RANGE_RUNNING;
    rangeNext();
}

void range_stop() {
    if(rangePing) esp_ping_stop(ping);
    rangeState = WBLP_RANGE_IDLE;
    rangeProgress = 0;
    rangeFound = 0;
}

void range_snapshot(uint8_t (&out)[WBLP_RANGE_SIZE]) {
    out[0] = rangeState;
    out[1] = rangeProgress;
    memcpy(out + WBLP_RANGE_FIRST, rangeFirst, sizeof(rangeFirst));
    wblp_put32(out + WBLP_RANGE_FOUND, rangeFound);
}

void cancel() {
    range_stop();
    if(ping) esp_ping_stop(ping);
    stopDns();
    http_head::cancel();
    http_head::clear_preview();
    tcp_check::cancel();
    memset(result, 0, sizeof(result));
}

void update() {
    if(rangeState == WBLP_RANGE_RUNNING) {
        uint8_t local[4], mask[4];
        if(!network_station::local_network(local, mask) ||
           memcmp(local, rangeLocal, sizeof(local)) || memcmp(mask, rangeMask, sizeof(mask))) {
            range_stop();
            rangeState = WBLP_RANGE_FAILED;
        }
    }
    if(ping && pingDone.load()) {
        if(result[0] == WBLP_DIAG_PING && result[1] == WBLP_DIAG_RUNNING) {
            const uint32_t sent = pingSent.load(), replies = pingReceived.load();
            const uint32_t average = replies ? pingTime.load() / replies : 0;
            result[1] = replies ? WBLP_DIAG_OK : sent ? WBLP_DIAG_TIMEOUT : WBLP_DIAG_FAILED;
            result[2] = static_cast<uint8_t>(sent);
            result[3] = static_cast<uint8_t>(replies);
            result[4] = static_cast<uint8_t>(average);
            result[5] = static_cast<uint8_t>(average >> 8);
        }
        esp_ping_delete_session(ping);
        ping = nullptr;
        if(rangePing) {
            rangePing = false;
            if(rangeState == WBLP_RANGE_RUNNING) {
                if(pingReceived.load()) rangeFound |= UINT32_C(1) << rangeProgress;
                ++rangeProgress;
                rangeNext();
            }
        }
    } else if(rangePing && rangeState == WBLP_RANGE_RUNNING && millis() - started >= 1500) {
        range_stop();
        rangeState = WBLP_RANGE_FAILED;
    } else if(ping && result[1] == WBLP_DIAG_RUNNING && millis() - started >= 4000) {
        esp_ping_stop(ping);
        result[1] = WBLP_DIAG_TIMEOUT;
    }
    if(http_head::active()) {
        const uint32_t elapsed = millis() - started;
        result[1] = http_head::poll();
        const uint32_t limit = result[0] == WBLP_DIAG_HTTPS ? 8000 : 5000;
        if(result[1] == WBLP_DIAG_RUNNING && elapsed >= limit) {
            http_head::cancel();
            http_head::clear_preview();
            result[1] = http_head::status_code() ? WBLP_DIAG_OK : WBLP_DIAG_TIMEOUT;
        }
        if(result[1] != WBLP_DIAG_RUNNING) {
            result[4] = static_cast<uint8_t>(elapsed);
            result[5] = static_cast<uint8_t>(elapsed >> 8);
            const uint16_t code = http_head::status_code();
            result[10] = static_cast<uint8_t>(code);
            result[11] = static_cast<uint8_t>(code >> 8);
        }
    }
    if(tcp_check::active()) {
        const uint32_t elapsed = millis() - started;
        result[1] = tcp_check::poll();
        if(result[1] == WBLP_DIAG_RUNNING && elapsed >= 4000) {
            tcp_check::cancel();
            result[1] = WBLP_DIAG_TIMEOUT;
        }
        if(result[1] != WBLP_DIAG_RUNNING) {
            result[4] = static_cast<uint8_t>(elapsed);
            result[5] = static_cast<uint8_t>(elapsed >> 8);
        }
    }
    if(dnsSocket < 0) return;
    uint8_t response[512];
    const ssize_t size = lwip_recv(dnsSocket, response, sizeof(response), MSG_TRUNC);
    if(size > 0 && size <= static_cast<ssize_t>(sizeof(response))) {
        const auto reply = dns_message::response(
            response, size, dnsId, hostname, hostnameLength, result + 6);
        if(reply != dns_message::Response::Ignore) {
            result[1] = reply == dns_message::Response::Address ? WBLP_DIAG_OK :
                        reply == dns_message::Response::NoAddress ? WBLP_DIAG_NO_ADDRESS :
                                                                  WBLP_DIAG_FAILED;
            stopDns();
        }
    } else if(size > static_cast<ssize_t>(sizeof(response)) ||
              (size < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
        result[1] = WBLP_DIAG_FAILED;
        stopDns();
    }
    if(dnsSocket >= 0 && millis() - started >= 4000) {
        result[1] = WBLP_DIAG_TIMEOUT;
        stopDns();
    }
}

size_t take_preview(uint8_t* out) {
    if((result[0] != WBLP_DIAG_HTTP && result[0] != WBLP_DIAG_HTTPS) ||
       result[1] != WBLP_DIAG_OK) return 0;
    return http_head::take_preview(out);
}

bool content_length(uint32_t& length) {
    return (result[0] == WBLP_DIAG_HTTP || result[0] == WBLP_DIAG_HTTPS) &&
           result[1] == WBLP_DIAG_OK && http_head::content_length(length);
}

size_t snapshot(uint8_t (&out)[WBLP_DIAG_HTTP_RESULT_LEN]) {
    const size_t size = result[0] == WBLP_DIAG_HTTP || result[0] == WBLP_DIAG_HTTPS ?
                            WBLP_DIAG_HTTP_RESULT_LEN : WBLP_DIAG_RESULT_LEN;
    memcpy(out, result, size);
    return size;
}
}
