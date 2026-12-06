#include "mdns_message.h"
#include <cassert>
#include <vector>

namespace {
constexpr uint16_t id = 0x7891;
using Bytes = std::vector<uint8_t>;

void append(Bytes& target, const Bytes& bytes) {
    target.insert(target.end(), bytes.begin(), bytes.end());
}

Bytes pointer(size_t pos) {
    return {static_cast<uint8_t>(0xc0u | (pos >> 8)), static_cast<uint8_t>(pos)};
}

void rr(Bytes& packet, const Bytes& owner, uint8_t type, const Bytes& value) {
    append(packet, owner);
    append(packet, {0, type, 0, 1, 0, 0, 0, 10, 0, static_cast<uint8_t>(value.size())});
    append(packet, value);
}

Bytes response(bool includeDetails) {
    uint8_t query[mdns_message::QueryMax];
    const size_t length = mdns_message::query(query, id, 0);
    assert(length && query[0] == 0x78 && query[length - 3] == 12);
    Bytes packet(query, query + length);
    packet[2] = 0x84;
    packet[7] = 1;
    packet[11] = includeDetails ? 2 : 0;
    const size_t instance = packet.size() + 12;
    Bytes instanceName{7, 'L', 'a', 'b', '.', 'W', 'e', 'b'};
    append(instanceName, pointer(12));
    rr(packet, pointer(12), 12, instanceName);
    if(includeDetails) {
        const size_t host = packet.size() + 18;
        rr(packet, pointer(instance), 33,
           {0, 0, 0, 0, 0x1f, 0x90, 3, 'l', 'a', 'b', 5, 'l', 'o', 'c', 'a', 'l', 0});
        rr(packet, pointer(host), 1, {192, 168, 10, 2});
    }
    return packet;
}
}

int main() {
    mdns_message::Entry records[WBLP_MDNS_MAX]{};
    uint8_t count = 0;
    const auto partial = response(false), full = response(true);
    auto collect = [&](const Bytes& packet, uint16_t query = id, uint8_t service = 0) {
        mdns_message::collect(packet.data(), packet.size(), query, service, records, count);
    };
    collect(full, id + 1);
    collect(full, id, 3);
    assert(!count);
    collect(partial);
    assert(count == 1 && !wblp_u16(records[0].data + 2));
    assert(!strcmp((const char*)records[0].data + WBLP_MDNS_INSTANCE, "Lab.Web"));
    collect(full);
    assert(count == 1 && wblp_mdns_valid_record(records[0].data, sizeof(records[0].data)));
    assert(wblp_u16(records[0].data + 2) == 8080);
    assert(records[0].data[4] == 192 && records[0].data[7] == 2);
    assert(!strcmp((const char*)records[0].data + WBLP_MDNS_HOST, "lab.local"));
    collect(partial);
    assert(count == 1 && wblp_u16(records[0].data + 2) == 8080);
    for(size_t i = 0; i < full.size(); ++i) {
        auto damaged = full;
        damaged.resize(i);
        count = 0;
        collect(damaged);
        assert(!count);
    }
    for(size_t i = 0; i < full.size(); ++i) {
        auto damaged = full;
        damaged[i] ^= 0xff;
        count = 0;
        collect(damaged);
        assert(count <= WBLP_MDNS_MAX);
    }
}
