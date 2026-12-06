#include "mdns_discovery.h"
#include "network_station.h"
#include <cassert>
#include <lwip/sockets.h>
#include <vector>

namespace {
uint32_t now;
bool online = true, opened = false, deliver = false, onLink = false;
unsigned sends = 0;
std::vector<uint8_t> response;
}

uint32_t millis() { return now; }
uint32_t esp_random() { return 0x1234; }

namespace network_station {
bool connected() { return online; }
bool local_network(uint8_t* address, uint8_t* mask) {
    const uint8_t ip[] = {192, 168, 10, 9}, subnet[] = {255, 255, 255, 0};
    memcpy(address, ip, 4);
    memcpy(mask, subnet, 4);
    return online;
}
}

int lwip_socket(int domain, int type, int protocol) {
    assert(!opened && domain == AF_INET && type == SOCK_DGRAM && protocol == IPPROTO_UDP);
    opened = true;
    return 4;
}
int lwip_close(int fd) {
    assert(opened && fd == 4);
    opened = false;
    return 0;
}
int lwip_ioctl(int, long option, void*) {
    assert(option == FIONBIO);
    return 0;
}
int lwip_bind(int, const sockaddr* address, socklen_t) {
    const auto* source = reinterpret_cast<const sockaddr_in*>(address);
    assert(source->sin_port == 0 && ntohl(source->sin_addr.s_addr) == 0xc0a80a09);
    return 0;
}
int lwip_setsockopt(int, int, int, const void*, socklen_t) { return 0; }
ssize_t lwip_sendto(int, const void* raw, size_t size, int, const sockaddr* address, socklen_t) {
    const auto* group = reinterpret_cast<const sockaddr_in*>(address);
    assert(ntohl(group->sin_addr.s_addr) == 0xe00000fb && ntohs(group->sin_port) == 5353);
    const uint8_t* query = static_cast<const uint8_t*>(raw);
    response.assign(query, query + size);
    response[2] = 0x84;
    response[7] = 1;
    const uint8_t ptr[] = {0xc0, 12, 0, 12, 0, 1, 0, 0, 0, 10, 0, 6,
                           3, 'L', 'a', 'b', 0xc0, 12};
    response.insert(response.end(), ptr, ptr + sizeof(ptr));
    ++sends;
    return static_cast<ssize_t>(size);
}
ssize_t lwip_recvfrom(int, void* data, size_t size, int, sockaddr* address, socklen_t*) {
    if(!deliver) return -1;
    deliver = false;
    assert(response.size() <= size);
    memcpy(data, response.data(), response.size());
    auto* peer = reinterpret_cast<sockaddr_in*>(address);
    peer->sin_family = AF_INET;
    peer->sin_port = htons(5353);
    peer->sin_addr.s_addr = htonl(onLink ? 0xc0a80a03 : 0x08080808);
    return static_cast<ssize_t>(response.size());
}

int main() {
    uint8_t status[3], record[WBLP_MDNS_RECORD_SIZE];
    mdns_discovery::start(0);
    assert(opened && sends == 1);
    deliver = true;
    mdns_discovery::update();
    now = 1800;
    mdns_discovery::update();
    mdns_discovery::snapshot(status);
    assert(!opened && status[0] == WBLP_WIFI_READY && status[2] == 0);

    mdns_discovery::start(0);
    onLink = deliver = true;
    mdns_discovery::update();
    now += 1800;
    mdns_discovery::update();
    mdns_discovery::snapshot(status);
    assert(status[0] == WBLP_WIFI_READY && status[2] == 1 && sends == 2);
    assert(mdns_discovery::record(0, record) && !strcmp((const char*)record + WBLP_MDNS_INSTANCE, "Lab"));
    online = false;
    mdns_discovery::update();
    assert(!mdns_discovery::record(0, record));
    online = true;
    mdns_discovery::start(2);
    assert(opened && sends == 3);
    mdns_discovery::stop();
    assert(!opened && !mdns_discovery::record(0, record));
}
