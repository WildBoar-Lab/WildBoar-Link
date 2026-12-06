#include "mdns_message.h"

namespace {
constexpr size_t Header = 12, NameMax = 255;
constexpr uint16_t Ptr = 12, Srv = 33, Addr = 1, Internet = 1;
struct Name { uint8_t bytes[NameMax]; size_t size; };
struct Resource {
    Name owner;
    size_t data, end;
    uint16_t type, group;
};

uint16_t u16(const uint8_t* p) { return (uint16_t)((p[0] << 8) | p[1]); }

uint8_t fold(uint8_t byte) {
    return byte >= 'A' && byte <= 'Z' ? byte + ('a' - 'A') : byte;
}

bool equal(const Name& a, const Name& b) {
    if(a.size != b.size) return false;
    for(size_t i = 0; i < a.size; ++i) if(fold(a.bytes[i]) != fold(b.bytes[i])) return false;
    return true;
}

bool name(const uint8_t* data, size_t size, size_t& pos, Name& out) {
    size_t cursor = pos;
    bool indirect = false;
    unsigned hops = 0;
    out.size = 0;
    while(cursor < size) {
        const size_t labelPos = cursor;
        const uint8_t length = data[cursor++];
        if((length & 0xc0) == 0xc0) {
            if(cursor >= size || ++hops > 32) return false;
            const size_t pointer = ((length & 0x3fu) << 8) | data[cursor++];
            if(pointer < Header || pointer >= labelPos) return false;
            if(!indirect) pos = cursor;
            indirect = true;
            cursor = pointer;
        } else {
            if(length > 63 || length > size - cursor || 1 + size_t(length) > NameMax - out.size)
                return false;
            out.bytes[out.size++] = length;
            if(!length) {
                if(!indirect) pos = cursor;
                return true;
            }
            memcpy(out.bytes + out.size, data + cursor, length);
            out.size += length;
            cursor += length;
        }
    }
    return false;
}

bool resource(const uint8_t* data, size_t len, size_t& pos, Resource& out) {
    if(!name(data, len, pos, out.owner) || len - pos < 10) return false;
    out.type = u16(data + pos);
    out.group = u16(data + pos + 2) & 0x7fff;
    const uint16_t bytes = u16(data + pos + 8);
    pos += 10;
    if(bytes > len - pos) return false;
    out.data = pos;
    out.end = pos += bytes;
    return true;
}

void label(uint8_t* out, const Name& in) {
    const size_t size = in.bytes[0] < (size_t)WBLP_MDNS_LABEL_SIZE - 1 ?
                           in.bytes[0] : (size_t)WBLP_MDNS_LABEL_SIZE - 1;
    for(size_t i = 0; i < size; ++i) {
        const uint8_t c = in.bytes[i + 1];
        out[i] = c >= 32 && c < 127 ? c : '?';
    }
    out[size] = 0;
}

void hostname(uint8_t* out, const Name& in) {
    size_t used = 0, pos = 0;
    while(pos < in.size && in.bytes[pos]) {
        const uint8_t count = in.bytes[pos++];
        if(used && used < WBLP_MDNS_LABEL_SIZE - 1) out[used++] = '.';
        for(unsigned i = 0; i < count && used < WBLP_MDNS_LABEL_SIZE - 1; ++i) {
            const uint8_t c = in.bytes[pos + i];
            out[used++] = c >= 33 && c < 127 && c != '.' ? c : '?';
        }
        pos += count;
    }
    out[used] = 0;
}

void details(const uint8_t* data, size_t len, size_t first, uint16_t records,
             const Name& instance, uint8_t* row) {
    Name target;
    bool haveTarget = false;
    size_t pos = first;
    Resource rr;
    for(uint16_t i = 0; i < records; ++i) {
        if(!resource(data, len, pos, rr)) return;
        if(rr.type != Srv || rr.group != Internet || !equal(rr.owner, instance) ||
           rr.end - rr.data < 7 || !(data[rr.data + 4] || data[rr.data + 5])) continue;
        size_t offset = rr.data + 6;
        if(!name(data, len, offset, target) || offset != rr.end || !target.bytes[0]) continue;
        row[2] = data[rr.data + 5];
        row[3] = data[rr.data + 4];
        hostname(row + WBLP_MDNS_HOST, target);
        haveTarget = true;
        break;
    }
    if(!haveTarget) return;
    pos = first;
    for(uint16_t i = 0; i < records; ++i) {
        if(!resource(data, len, pos, rr)) return;
        if(rr.type == Addr && rr.group == Internet && rr.end - rr.data == 4 &&
           equal(rr.owner, target)) {
            memcpy(row + 4, data + rr.data, 4);
            return;
        }
    }
}
}

namespace mdns_message {
size_t query(uint8_t (&out)[QueryMax], uint16_t id, uint8_t service) {
    const char* type = wblp_mdns_type(service);
    if(!type) return 0;
    memset(out, 0, sizeof(out));
    out[0] = id >> 8;
    out[1] = id;
    out[5] = 1;
    const size_t count = strlen(type);
    out[12] = count;
    memcpy(out + 13, type, count);
    static const uint8_t tail[] = {4, '_', 't', 'c', 'p', 5, 'l', 'o', 'c', 'a', 'l', 0,
                                   0, Ptr, 0, Internet};
    memcpy(out + 13 + count, tail, sizeof(tail));
    return 13 + count + sizeof(tail);
}

void collect(const uint8_t* data, size_t size, uint16_t id, uint8_t service,
             Entry (&records)[WBLP_MDNS_MAX], uint8_t& count) {
    if(size < Header || u16(data) != id || (data[2] & 0xfa) != 0x80 ||
       (data[3] & 0x0f) || u16(data + 4) != 1) return;
    uint8_t queryBytes[QueryMax];
    const size_t querySize = query(queryBytes, id, service);
    if(!querySize) return;
    Name wanted, received;
    size_t original = Header, pos = Header;
    if(!name(queryBytes, querySize, original, wanted) || !name(data, size, pos, received) ||
       !equal(wanted, received) || size - pos < 4 ||
       u16(data + pos) != Ptr || u16(data + pos + 2) != Internet) return;
    pos += 4;
    const size_t first = pos;
    const uint16_t answers = u16(data + 6);
    const unsigned total = answers + (unsigned)u16(data + 8) + u16(data + 10);
    if(!answers || total > 64) return;

    // Validate framing before retaining any results, then resolve PTR/SRV/A within the packet.
    Resource rr;
    for(unsigned i = 0; i < total; ++i) if(!resource(data, size, pos, rr)) return;
    pos = first;
    for(uint16_t i = 0; i < answers; ++i) {
        if(!resource(data, size, pos, rr)) return;
        if(rr.type != Ptr || rr.group != Internet || !equal(rr.owner, wanted)) continue;
        size_t offset = rr.data;
        Name instance;
        if(!name(data, size, offset, instance) || offset != rr.end || !instance.bytes[0]) continue;
        const size_t prefix = instance.bytes[0] + 1;
        if(prefix + wanted.size != instance.size) continue;
        Name suffix;
        suffix.size = wanted.size;
        memcpy(suffix.bytes, instance.bytes + prefix, suffix.size);
        if(!equal(suffix, wanted)) continue;
        uint8_t row[WBLP_MDNS_RECORD_SIZE] = {};
        row[1] = service;
        label(row + WBLP_MDNS_INSTANCE, instance);
        details(data, size, first, total, instance, row);
        unsigned slot = 0;
        for(; slot < count; ++slot) {
            const uint8_t* identity = records[slot].identity;
            if(identity[0] != instance.bytes[0]) continue;
            size_t j = 1;
            while(j < prefix && fold(identity[j]) == fold(instance.bytes[j])) ++j;
            if(j == prefix) break;
        }
        if(slot < count) {
            const uint8_t* prior = records[slot].data;
            const bool priorAddress = prior[4] || prior[5] || prior[6] || prior[7];
            const bool newAddress = row[4] || row[5] || row[6] || row[7];
            if(wblp_u16(prior + 2) && (!wblp_u16(row + 2) || (priorAddress && !newAddress))) continue;
        }
        if(slot == WBLP_MDNS_MAX) continue;
        if(slot == count) ++count;
        row[0] = slot;
        memcpy(records[slot].data, row, sizeof(row));
        memcpy(records[slot].identity, instance.bytes, prefix);
    }
}
}
