"""WBLP 1 helpers for desktop UART diagnostics."""
from binascii import crc_hqx
from dataclasses import dataclass
from enum import IntEnum
from struct import Struct

VERSION = 1
BAUD = 115200
MAX_PAYLOAD = 512
DELIMITER = 0x7E
ESCAPE = 0x7D
HEADER = Struct("<2sBBBHH")
CRC = Struct("<H")
INFO = Struct("<IIII")
HARDWARE = Struct("<I5B3x9I")
SELF_TEST = Struct("<BB")
EXTRA_HARDWARE = 0x02
SELF_TESTS = {"crc": 1, "codec": 2, "ram": 4}
MAX_BODY = HEADER.size + MAX_PAYLOAD + CRC.size


class Command(IntEnum):
    HELLO = 1
    HELLO_ACK = 2
    PING = 3
    PONG = 4
    GET_INFO = 5
    INFO = 6
    SHUTDOWN = 7
    BYE = 8
    GET_EXTRA_CAPS = 11
    EXTRA_CAPS = 12
    HW_STATUS = 0x60
    HW_STATUS_RESULT = 0x61
    HW_TEST = 0x62
    HW_TEST_RESULT = 0x63


@dataclass(frozen=True)
class Frame:
    kind: int
    sequence: int
    payload: bytes = b""
    version: int = VERSION


def encode(frame):
    if len(frame.payload) > MAX_PAYLOAD:
        raise ValueError("WBLP payload exceeds 512 bytes")
    body = HEADER.pack(b"WB", frame.version, frame.kind, 0, frame.sequence, len(frame.payload))
    body += frame.payload
    body += CRC.pack(crc_hqx(body, 0xFFFF))
    return b"~" + body.replace(b"}", b"}]").replace(b"~", b"}^") + b"~"


class Decoder:
    def __init__(self):
        self.body = bytearray()
        self.active = False
        self.escaped = False

    def feed(self, chunk):
        for byte in chunk:
            if byte == DELIMITER:
                frame = self._finish()
                self.body.clear()
                self.active = True
                self.escaped = False
                if frame is not None:
                    yield frame
            elif self.active:
                if self.escaped:
                    self.escaped = False
                    if byte not in (0x5D, 0x5E):
                        self.active = False
                        continue
                    byte ^= 0x20
                elif byte == ESCAPE:
                    self.escaped = True
                    continue
                if len(self.body) == MAX_BODY:
                    self.active = False
                else:
                    self.body.append(byte)

    def _finish(self):
        body = self.body
        if not self.active or self.escaped or len(body) < HEADER.size + CRC.size:
            return None
        magic, version, kind, flags, sequence, size = HEADER.unpack_from(body)
        if magic != b"WB" or flags or size > MAX_PAYLOAD:
            return None
        end = HEADER.size + size
        if len(body) != end + CRC.size or crc_hqx(body[:end], 0xFFFF) != CRC.unpack_from(body, end)[0]:
            return None
        return Frame(kind, sequence, bytes(body[HEADER.size:end]), version)
