"""Check a WildBoar Link module through a USB-to-UART adapter."""
import argparse
import json
import logging
import math
from statistics import median
import sys
import time

from wblp import (
    BAUD, EXTRA_HARDWARE, HARDWARE, INFO, SELF_TEST, SELF_TESTS, VERSION,
    Command, Decoder, Frame, encode,
)


class LinkError(Exception):
    pass


class Client:
    def __init__(self, port, timeout):
        self.port = port
        self.timeout = timeout
        self.sequence = 0
        self.decoder = Decoder()

    def request(self, kind, reply, size=0):
        self.sequence = (self.sequence + 1) & 0xFFFF
        packet = encode(Frame(kind, self.sequence))
        logging.debug("TX %s", packet.hex(" "))
        if self.port.write(packet) != len(packet):
            raise LinkError(f"Incomplete UART write for {kind.name}")
        deadline = time.monotonic() + self.timeout
        while time.monotonic() < deadline:
            self.port.timeout = min(0.05, max(0, deadline - time.monotonic()))
            data = self.port.read(min(1024, self.port.in_waiting or 1))
            if data:
                logging.debug("RX %s", data.hex(" "))
            for frame in self.decoder.feed(data):
                if frame.sequence != self.sequence or frame.kind != reply:
                    continue
                if frame.version != VERSION:
                    raise LinkError(f"Unsupported WBLP version {frame.version}")
                if len(frame.payload) != size:
                    raise LinkError(f"Invalid {reply.name} payload")
                return frame.payload
        raise LinkError(f"Timed out waiting for {reply.name}")

    def hardware(self, self_test):
        caps, = self.request(Command.GET_EXTRA_CAPS, Command.EXTRA_CAPS, 1)
        if not caps & EXTRA_HARDWARE:
            raise LinkError("Module does not advertise hardware diagnostics")
        payload = self.request(Command.HW_STATUS, Command.HW_STATUS_RESULT, HARDWARE.size)
        uptime, reset, major, minor, patch, active, *counters = HARDWARE.unpack(payload)
        metrics = dict(zip((
            "free_heap_bytes", "min_heap_bytes", "free_psram_bytes", "uart_rx_bytes",
            "uart_tx_bytes", "uart_rx_frames", "uart_crc_errors", "expired_sessions", "hello_count",
        ), counters, strict=True))
        hardware = dict(
            firmware=f"{major}.{minor}.{patch}", uptime_seconds=uptime,
            reset_reason_code=reset, activity_flags=active, **metrics,
        )
        if self_test:
            mask, passed = SELF_TEST.unpack(
                self.request(Command.HW_TEST, Command.HW_TEST_RESULT, SELF_TEST.size)
            )
            known = sum(SELF_TESTS.values())
            if mask != known or passed & ~mask:
                raise LinkError("Invalid module self-test result")
            hardware["self_test"] = {name: bool(passed & bit) for name, bit in SELF_TESTS.items()}
        return hardware

    def probe(self, samples=1, hardware=False, self_test=False):
        self.request(Command.HELLO, Command.HELLO_ACK)
        try:
            timings = []
            for _ in range(samples):
                started = time.monotonic()
                self.request(Command.PING, Command.PONG)
                timings.append((time.monotonic() - started) * 1000)
            info = self.request(Command.GET_INFO, Command.INFO, INFO.size)
            flash, psram, heap, uptime = INFO.unpack(info)
            result = dict(protocol=VERSION, ping_ms=round(median(timings), 2),
                          flash_bytes=flash, psram_bytes=psram, free_heap_bytes=heap,
                          uptime_seconds=uptime)
            if samples > 1:
                result.update(ping_samples=samples, ping_min_ms=round(min(timings), 2),
                              ping_max_ms=round(max(timings), 2))
            if hardware or self_test:
                result["hardware"] = self.hardware(self_test)
        except LinkError:
            try:
                self.request(Command.SHUTDOWN, Command.BYE)
            except LinkError as exc:
                logging.debug("Cleanup also failed: %s", exc)
            raise
        self.request(Command.SHUTDOWN, Command.BYE)
        return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="Adapter port, e.g. /dev/cu.usbserial-1234 or COM4")
    parser.add_argument("--timeout", type=float, default=1.0, help="Seconds to wait per reply")
    parser.add_argument("--samples", type=int, default=1, help="Collect 1–100 UART PING samples")
    parser.add_argument("--cycles", type=int, default=1, help="Run 1–20 complete UART sessions")
    parser.add_argument("--hardware", action="store_true", help="Read ESP32 diagnostics")
    parser.add_argument("--self-test", action="store_true", help="Read diagnostics and run module tests")
    parser.add_argument("--debug", action="store_true", help="Print UART bytes to stderr")
    args = parser.parse_args()
    if not math.isfinite(args.timeout) or args.timeout <= 0:
        parser.error("--timeout must be a positive, finite number")
    if not 1 <= args.samples <= 100:
        parser.error("--samples must be between 1 and 100")
    if not 1 <= args.cycles <= 20:
        parser.error("--cycles must be between 1 and 20")
    logging.basicConfig(level=logging.DEBUG if args.debug else logging.WARNING)
    try:
        import serial
    except ImportError:
        parser.exit(2, "Install the UART dependency with python3 -m pip install -r tools/requirements.txt\n")
    try:
        with serial.Serial(args.port, BAUD, timeout=args.timeout, write_timeout=args.timeout) as port:
            client = Client(port, args.timeout)
            reports = []
            for _ in range(args.cycles):
                reports.append(client.probe(args.samples, args.hardware, args.self_test))
            report = reports[0] if args.cycles == 1 else {"cycles": args.cycles, "reports": reports}
            print(json.dumps(report, indent=2))
    except (LinkError, serial.SerialException, OSError) as exc:
        print(f"WildBoar Link: {exc}", file=sys.stderr)
        return 1
    if args.self_test and any(not all(run["hardware"]["self_test"].values()) for run in reports):
        print("WildBoar Link: module self-test failed", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
