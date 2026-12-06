"""Expose a test-only WildBoar Link module over a Linux/macOS pseudo-terminal."""
import argparse
import errno
import os
import sys
import time

from wblp import (
    EXTRA_HARDWARE, HARDWARE, INFO, SELF_TEST, SELF_TESTS, VERSION, Command, Decoder, Frame, encode,
)


class Module:
    def __init__(self, mode):
        self.mode = mode
        self.started = time.monotonic()
        self.expires = self.started
        self.hello_count = 0

    def reply(self, request):
        now = time.monotonic()
        if request.payload or request.version != VERSION:
            return None
        if request.kind == Command.HELLO:
            self.hello_count += 1
            self.expires = now + 4
            return Frame(Command.HELLO_ACK, request.sequence)
        if now >= self.expires:
            return None
        if request.kind == Command.PING:
            self.expires = now + 4
            return Frame(Command.PONG, request.sequence)
        if request.kind == Command.GET_INFO:
            self.expires = now + 4
            metrics = INFO.pack(8 * 1024**2, 8 * 1024**2, 240 * 1024, int(now - self.started))
            return Frame(Command.INFO, request.sequence, metrics)
        if request.kind == Command.GET_EXTRA_CAPS:
            self.expires = now + 4
            caps = 0 if self.mode == "legacy" else EXTRA_HARDWARE
            return Frame(Command.EXTRA_CAPS, request.sequence, bytes([caps]))
        if request.kind == Command.HW_STATUS:
            self.expires = now + 4
            metrics = HARDWARE.pack(
                int(now - self.started), 1, 1, 0, 0, 0,
                240 * 1024, 220 * 1024, 7 * 1024**2, 512, 256, 8, 0, 0, self.hello_count,
            )
            return Frame(Command.HW_STATUS_RESULT, request.sequence, metrics)
        if request.kind == Command.HW_TEST:
            self.expires = now + 4
            known = sum(SELF_TESTS.values())
            passed = known & ~SELF_TESTS["ram"] if self.mode == "self-test-fail" else known
            return Frame(Command.HW_TEST_RESULT, request.sequence, SELF_TEST.pack(known, passed))
        if request.kind == Command.SHUTDOWN:
            self.expires = now
            return Frame(Command.BYE, request.sequence)
        return None


def serve(fd, mode, delay):
    module = Module(mode)
    decoder = Decoder()
    while True:
        try:
            chunk = os.read(fd, 1024)
        except OSError as exc:
            if exc.errno == errno.EIO:
                return
            raise
        if not chunk:
            return
        for request in decoder.feed(chunk):
            reply = module.reply(request)
            if reply is None or mode == "timeout":
                continue
            if mode == "disconnect":
                return
            if delay:
                time.sleep(delay)
            if mode == "unsupported-version":
                reply = Frame(reply.kind, reply.sequence, reply.payload, VERSION + 1)
            packet = encode(reply)
            if mode == "bad-crc":
                packet = packet[:4] + bytes([packet[4] ^ 0x10]) + packet[5:]
            elif mode == "malformed":
                packet = b"~WB\x01\x7d\x00~"
            while packet:
                packet = packet[os.write(fd, packet):]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mode", default="normal", choices=(
        "normal", "legacy", "self-test-fail", "timeout", "malformed", "bad-crc", "unsupported-version", "disconnect"))
    parser.add_argument("--delay", type=float, default=0, metavar="SECONDS")
    args = parser.parse_args()
    if not 0 <= args.delay <= 60:
        parser.error("--delay must be between 0 and 60 seconds")
    if os.name != "posix":
        parser.error("The pseudo-terminal simulator requires macOS or Linux")
    import pty
    import tty

    master, slave = pty.openpty()
    try:
        tty.setraw(slave)
        print(os.ttyname(slave), flush=True)
        serve(master, args.mode, args.delay)
    except KeyboardInterrupt:
        return 0
    finally:
        os.close(slave)
        os.close(master)
    return 0


if __name__ == "__main__":
    sys.exit(main())
