#include "dns_message.h"

namespace {
constexpr size_t header = 12;
constexpr unsigned nameSize = 254;
constexpr uint16_t recordA = 1, recordCname = 5, classInternet = 1;
uint16_t u16(const uint8_t* p) { return (uint16_t)((p[0] << 8) | p[1]); }

uint8_t lowercase(uint8_t byte) {
    return byte >= 'A' && byte <= 'Z' ? byte + ('a' - 'A') : byte;
}

bool readName(const uint8_t* message, size_t length, size_t& pos, char* text) {
    size_t cursor = pos, used = 0;
    bool indirect = false;
    unsigned hops = 0;
    while(cursor < length) {
        const size_t labelPos = cursor;
        const uint8_t label = message[cursor++];
        if((label & 0xc0) == 0xc0) {
            if(cursor == length || ++hops > 32) return false;
            const size_t pointer = ((label & 0x3fu) << 8) | message[cursor++];
            if(pointer < header || pointer >= labelPos) return false;
            if(!indirect) pos = cursor;
            indirect = true;
            cursor = pointer;
        } else if(!label) {
            if(!indirect) pos = cursor;
            text[used] = 0;
            return true;
        } else {
            if(label > 63 || label > length - cursor || used + (used != 0) + label >= nameSize)
                return false;
            if(used) text[used++] = '.';
            for(unsigned i = 0; i < label; ++i) {
                const uint8_t byte = message[cursor++];
                if(!byte || byte == '.') return false;
                text[used++] = (char)lowercase(byte);
            }
        }
    }
    return false;
}
}

namespace dns_message {
size_t query(uint8_t* out, uint16_t id, const uint8_t* name, size_t length) {
    if(!wblp_diag_valid_name(name, length)) return 0;
    memset(out, 0, header);
    out[0] = id >> 8;
    out[1] = id;
    out[2] = 1;  // Recursion desired.
    out[5] = 1;  // One question.
    size_t pos = header;
    for(size_t start = 0; start < length;) {
        size_t end = start;
        while(end < length && name[end] != '.') ++end;
        out[pos++] = end - start;
        memcpy(out + pos, name + start, end - start);
        pos += end - start;
        start = end + 1;
    }
    const uint8_t trailer[] = {0, 0, recordA, 0, classInternet};
    memcpy(out + pos, trailer, sizeof(trailer));
    return pos + sizeof(trailer);
}

Response response(const uint8_t* message, size_t length, uint16_t id,
                  const uint8_t* name, size_t name_length, uint8_t* address) {
    if(length < header || u16(message) != id || (message[2] & 0xf8) != 0x80 ||
       u16(message + 4) != 1 || !wblp_diag_valid_name(name, name_length)) return Response::Ignore;
    char wanted[nameSize], owner[nameSize], alias[nameSize];
    for(size_t i = 0; i < name_length; ++i) wanted[i] = (char)lowercase(name[i]);
    wanted[name_length] = 0;
    size_t pos = header;
    if(!readName(message, length, pos, owner) || strcmp(owner, wanted) ||
       length - pos < 4 || u16(message + pos) != recordA ||
       u16(message + pos + 2) != classInternet) return Response::Ignore;
    if(message[2] & 0x02) return Response::Failed;  // Server indicates truncation.
    const uint8_t code = message[3] & 0x0f;
    if(code == 3) return Response::NoAddress;
    if(code) return Response::Failed;
    const size_t first = pos + 4;
    const uint16_t answers = u16(message + 6);
    for(unsigned depth = 0; depth <= 8; ++depth) {
        alias[0] = 0;
        pos = first;
        for(uint16_t i = 0; i < answers; ++i) {
            if(!readName(message, length, pos, owner) || length - pos < 10) return Response::Failed;
            const uint16_t type = u16(message + pos), cls = u16(message + pos + 2);
            const uint16_t bytes = u16(message + pos + 8);
            pos += 10;
            if(bytes > length - pos) return Response::Failed;
            if(cls == classInternet && !strcmp(owner, wanted)) {
                if(type == recordA && bytes == 4) {
                    memcpy(address, message + pos, 4);
                    return Response::Address;
                }
                if(type == recordCname && !alias[0]) {
                    size_t cname = pos;
                    if(!readName(message, length, cname, alias) || cname != pos + bytes || !alias[0])
                        return Response::Failed;
                }
            }
            pos += bytes;
        }
        if(!alias[0]) return Response::NoAddress;
        if(!strcmp(alias, wanted)) return Response::Failed;
        memcpy(wanted, alias, strlen(alias) + 1);
    }
    return Response::Failed;
}
}
