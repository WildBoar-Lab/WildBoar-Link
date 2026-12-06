import json
import os
from pathlib import Path
import selectors
import subprocess
import sys
import unittest

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))

from wblp import Command, Decoder, Frame, encode


class ProtocolTest(unittest.TestCase):
    def test_wire_vectors(self):
        hello = Frame(Command.HELLO, 0x1234)
        info = Frame(Command.INFO, 0x7E7D, b"}~")
        for frame, wire in (
            (hello, bytes.fromhex("7e57420101003412000052ea7e")),
            (info, bytes.fromhex("7e57420106007d5d7d5e02007d5d7d5ee7fe7e")),
        ):
            with self.subTest(frame=frame):
                self.assertEqual(encode(frame), wire)
                self.assertEqual(list(Decoder().feed(wire)), [frame])

    def test_corruption_overflow_and_recovery(self):
        frame = Frame(Command.PONG, 7)
        wire = encode(frame)
        damaged = bytearray(wire)
        damaged[4] ^= 0x10
        stream = bytes(damaged) + b"~" + b"x" * 600 + wire[:5] + wire
        decoder = Decoder()
        received = []
        for byte in stream:
            received.extend(decoder.feed(bytes([byte])))
        self.assertEqual(received, [frame])


@unittest.skipUnless(os.name == "posix", "PTY integration requires macOS or Linux")
class SerialIntegrationTest(unittest.TestCase):
    def run_probe(self, mode, *options, probe_options=()):
        simulator = subprocess.Popen(
            [sys.executable, str(TOOLS / "link_simulator.py"), "--mode", mode, *options],
            stdout=subprocess.PIPE, text=True,
        )
        try:
            with selectors.DefaultSelector() as selector:
                selector.register(simulator.stdout, selectors.EVENT_READ)
                self.assertTrue(selector.select(3), "Simulator did not announce its UART port")
            port = simulator.stdout.readline().strip()
            self.assertTrue(port)
            return subprocess.run(
                [sys.executable, str(TOOLS / "link_uart.py"), port, "--timeout", "0.25", *probe_options],
                capture_output=True, text=True, timeout=5,
            )
        finally:
            simulator.terminate()
            simulator.communicate(timeout=3)

    def test_probe_reports_module_data(self):
        result = self.run_probe("normal", "--delay", "0.03")
        self.assertEqual(result.returncode, 0, result.stderr)
        report = json.loads(result.stdout)
        self.assertEqual(report["flash_bytes"], 8 * 1024**2)
        self.assertEqual(report["psram_bytes"], 8 * 1024**2)
        self.assertEqual(report["protocol"], 1)

    def test_hardware_report_and_sampling(self):
        result = self.run_probe("normal", probe_options=("--samples", "4", "--self-test"))
        self.assertEqual(result.returncode, 0, result.stderr)
        report = json.loads(result.stdout)
        self.assertEqual(report["ping_samples"], 4)
        self.assertLessEqual(report["ping_min_ms"], report["ping_ms"])
        self.assertLessEqual(report["ping_ms"], report["ping_max_ms"])
        hardware = report["hardware"]
        self.assertEqual(hardware["firmware"], "1.0.0")
        self.assertEqual(hardware["uart_crc_errors"], 0)
        self.assertEqual(hardware["self_test"], {"crc": True, "codec": True, "ram": True})

    def test_repeated_sessions(self):
        result = self.run_probe("normal", probe_options=("--cycles", "3", "--hardware"))
        self.assertEqual(result.returncode, 0, result.stderr)
        report = json.loads(result.stdout)
        self.assertEqual(report["cycles"], 3)
        self.assertEqual([run["hardware"]["hello_count"] for run in report["reports"]], [1, 2, 3])

    def test_hardware_requires_capability(self):
        result = self.run_probe("legacy", probe_options=("--hardware",))
        self.assertEqual(result.returncode, 1)
        self.assertIn("does not advertise hardware diagnostics", result.stderr)

    def test_self_test_failure_preserves_report(self):
        result = self.run_probe("self-test-fail", probe_options=("--self-test",))
        self.assertEqual(result.returncode, 1)
        self.assertFalse(json.loads(result.stdout)["hardware"]["self_test"]["ram"])
        self.assertIn("module self-test failed", result.stderr)

    def test_failures_report_errors(self):
        cases = {
            "timeout": "Timed out waiting for HELLO_ACK",
            "bad-crc": "Timed out waiting for HELLO_ACK",
            "malformed": "Timed out waiting for HELLO_ACK",
            "unsupported-version": "Unsupported WBLP version 2",
            "disconnect": "WildBoar Link:",
        }
        for mode, expected in cases.items():
            with self.subTest(mode=mode):
                result = self.run_probe(mode)
                self.assertEqual(result.returncode, 1)
                self.assertIn(expected, result.stderr)
                self.assertEqual(result.stdout, "")


if __name__ == "__main__":
    unittest.main()
