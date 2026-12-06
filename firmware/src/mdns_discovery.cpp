#include "mdns_discovery.h"
#include "mdns_message.h"
#include "network_station.h"
#include <Arduino.h>
#include <esp_system.h>
#include <lwip/sockets.h>

namespace {
int socketFd = -1;
uint8_t state = WBLP_WIFI_IDLE, service = 0, count = 0;
uint16_t id = 0;
uint32_t started = 0;
uint8_t local[4], mask[4];
mdns_message::Entry entries[WBLP_MDNS_MAX];

void closeSocket() {
    if(socketFd >= 0) lwip_close(socketFd);
    socketFd = -1;
}

bool localPeer(const sockaddr_in& source) {
    if(source.sin_family != AF_INET || source.sin_port != htons(5353)) return false;
    uint8_t address[4];
    memcpy(address, &source.sin_addr.s_addr, sizeof(address));
    if(!address[0] || address[0] == 127 || address[0] >= 224) return false;
    for(size_t i = 0; i < sizeof(address); ++i)
        if((local[i] & mask[i]) != (address[i] & mask[i])) return false;
    return true;
}
}

namespace mdns_discovery {
void start(uint8_t kind) {
    if(socketFd >= 0) return;
    count = 0;
    state = WBLP_WIFI_FAILED;
    if(!wblp_mdns_type(kind)) return;
    service = kind;
    if(!network_station::local_network(local, mask)) return;

    sockaddr_in source{}, group{};
    source.sin_family = group.sin_family = AF_INET;
    memcpy(&source.sin_addr.s_addr, local, 4);
    group.sin_port = htons(5353);
    group.sin_addr.s_addr = htonl(0xe00000fbu);  // IPv4 mDNS.
    uint8_t request[mdns_message::QueryMax];
    id = static_cast<uint16_t>(esp_random());
    const size_t bytes = mdns_message::query(request, id, service);
    const uint8_t ttl = 1;
    int nonblock = 1;

    socketFd = lwip_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if(socketFd < 0 || !bytes ||
       lwip_ioctl(socketFd, FIONBIO, &nonblock) < 0 ||
       lwip_bind(socketFd, reinterpret_cast<sockaddr*>(&source), sizeof(source)) < 0 ||
       lwip_setsockopt(socketFd, IPPROTO_IP, IP_MULTICAST_IF, &source.sin_addr, sizeof(source.sin_addr)) < 0 ||
       lwip_setsockopt(socketFd, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof(ttl)) < 0 ||
       lwip_sendto(socketFd, request, bytes, 0, reinterpret_cast<sockaddr*>(&group), sizeof(group)) !=
           static_cast<ssize_t>(bytes)) {
        closeSocket();
        return;
    }
    started = millis();
    state = WBLP_WIFI_RUNNING;
}

void stop() {
    closeSocket();
    count = 0;
    state = WBLP_WIFI_IDLE;
}

void update() {
    if((state == WBLP_WIFI_RUNNING || state == WBLP_WIFI_READY) &&
       !network_station::connected()) {
        stop();
        return;
    }
    if(socketFd < 0) return;
    uint8_t buffer[1200];
    for(unsigned i = 0; i < 2; ++i) {
        sockaddr_in source{};
        socklen_t sourceLength = sizeof(source);
        const ssize_t length = lwip_recvfrom(socketFd, buffer, sizeof(buffer), MSG_TRUNC,
                                            reinterpret_cast<sockaddr*>(&source), &sourceLength);
        if(length <= 0) break;
        if(length <= static_cast<ssize_t>(sizeof(buffer)) && localPeer(source)) {
            mdns_message::collect(buffer, length, id, service, entries, count);
        }
    }
    if(millis() - started >= 1800 || count == WBLP_MDNS_MAX) {
        closeSocket();
        state = WBLP_WIFI_READY;
    }
}

void snapshot(uint8_t (&out)[3]) {
    out[0] = state;
    out[1] = service;
    out[2] = state == WBLP_WIFI_READY ? count : 0;
}

bool record(uint8_t index, uint8_t (&out)[WBLP_MDNS_RECORD_SIZE]) {
    if(state != WBLP_WIFI_READY || index >= count) return false;
    memcpy(out, entries[index].data, sizeof(out));
    return true;
}
}
