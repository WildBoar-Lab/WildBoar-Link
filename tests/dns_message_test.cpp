#include "dns_message.h"
#include <cassert>
#include <vector>

using dns_message::Response;

int main() {
    constexpr uint16_t id = 0x7891;
    const uint8_t name[] = "Example.test";
    constexpr size_t length = sizeof(name) - 1;
    uint8_t query[WBLP_DIAG_NAME_MAX + 18];
    const size_t querySize = dns_message::query(query, id, name, length);
    assert(querySize == 12 + length + 6);
    assert(query[0] == 0x78 && query[1] == 0x91 && query[12] == 7);
    assert(!dns_message::query(query, id, (const uint8_t*)"-bad.example", 12));
    assert(!dns_message::query(query, id, (const uint8_t*)"bad..example", 12));
    std::vector<uint8_t> msg(query, query + querySize);
    msg[2] = 0x81;
    msg[3] = 0x80;
    msg[7] = 1;
    const uint8_t a[] = {0xc0, 0x0c, 0, 1, 0, 1, 0, 0, 0, 10, 0, 4, 192, 0, 2, 19};
    msg.insert(msg.end(), a, a + sizeof(a));
    uint8_t result[4] = {};
    auto decode = [&](const std::vector<uint8_t>& packet) {
        return dns_message::response(packet.data(), packet.size(), id, name, length, result);
    };
    assert(decode(msg) == Response::Address && result[0] == 192 && result[3] == 19);
    auto bad = msg;
    bad[1] ^= 1;
    assert(decode(bad) == Response::Ignore);
    bad = msg;
    bad[13] = 'z';
    assert(decode(bad) == Response::Ignore);
    bad = msg;
    bad.pop_back();
    assert(decode(bad) == Response::Failed);
    bad = msg;
    bad[querySize + 1] = static_cast<uint8_t>(querySize);
    assert(decode(bad) == Response::Failed);
    bad = msg;
    bad[2] |= 2;
    assert(decode(bad) == Response::Failed);
    bad = msg;
    bad[3] = 0x83;
    assert(decode(bad) == Response::NoAddress);

    // CNAME points to alias.test, followed by its A record.
    std::vector<uint8_t> cname(msg.begin(), msg.begin() + querySize);
    cname[7] = 2;
    const uint8_t alias[] = {0xc0, 0x0c, 0, 5, 0, 1, 0, 0, 0, 10, 0, 8,
                             5, 'a', 'l', 'i', 'a', 's', 0xc0, 20};
    cname.insert(cname.end(), alias, alias + sizeof(alias));
    uint8_t aliasA[sizeof(a)];
    memcpy(aliasA, a, sizeof(a));
    aliasA[1] = static_cast<uint8_t>(querySize + 12);
    cname.insert(cname.end(), aliasA, aliasA + sizeof(aliasA));
    assert(decode(cname) == Response::Address && result[3] == 19);
    for(size_t i = 0; i < cname.size(); ++i) {
        auto truncated = cname;
        truncated.resize(i);
        assert(decode(truncated) != Response::Address);
    }
    for(size_t i = 0; i < cname.size(); ++i) {
        for(unsigned byte = 0; byte < 256; ++byte) {
            auto mutated = cname;
            mutated[i] = static_cast<uint8_t>(byte);
            (void)decode(mutated);
        }
    }
}
