from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from acceptance import FLIPPER, STANDALONE, template, validate
from package import sha256


class AcceptanceTests(unittest.TestCase):
    def setUp(self):
        directory = TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.folder = Path(directory.name).resolve()
        self.identity = {"file": "fixture.zip", "version": "0.9.1-dev", "sha256": "a" * 64}
        self.record = template(self.identity)
        self.evidence = self.folder / "fixture.txt"
        self.evidence.write_text("Synthetic test fixture")
        self.proof = {"file": self.evidence.name, "sha256": sha256(self.evidence)}

    def completed_fixture(self):
        self.record.update(
            operator="Test runner",
            tested_at="2026-12-06T17:00:00+00:00",
            test_network="Synthetic Wi-Fi fixture",
            ble_fixture="Synthetic BLE fixture",
            esp32={"board": "Freenove N8R8", "revision": "Fixture", "flash_bytes": 8388608, "psram_bytes": 8388608},
        )
        tables = [self.record["standalone"]]
        for setup in self.record["flipper"].values():
            setup["device"] = "Test Flipper Zero fixture"
            tables.append(setup["scenarios"])
        for table in tables:
            for trial in table.values():
                trial.update(status="passed", evidence=[self.proof.copy()])

    def check(self):
        return validate(self.record, self.identity, self.folder)

    def test_blank_form_is_pending_for_every_scenario(self):
        self.assertEqual(sum(issue.endswith(": pending") for issue in self.check()), len(STANDALONE) + 2 * len(FLIPPER))

    def test_complete_synthetic_form(self):
        self.completed_fixture()
        self.assertEqual(self.check(), [])

    def test_different_archive_is_rejected(self):
        self.completed_fixture()
        self.record["package"] = {**self.identity, "sha256": "b" * 64}
        self.assertIn("package: version, filename or SHA-256 differs from the verified ZIP", self.check())

    def test_detect_failed_scenario(self):
        self.completed_fixture()
        self.record["flipper"]["momentum"]["scenarios"][FLIPPER[1]].update(status="failed", notes="Fixture failure")
        self.assertEqual(self.check(), [f"flipper.momentum.{FLIPPER[1]}: failed (Fixture failure)"])

    def test_requires_both_flipper_families(self):
        self.completed_fixture()
        del self.record["flipper"]["official"]
        self.assertEqual(sum(issue.startswith("flipper.official.") for issue in self.check()), len(FLIPPER) + 2)

    def test_detect_altered_evidence(self):
        self.completed_fixture()
        self.evidence.write_text("Altered fixture")
        self.assertTrue(all("SHA-256 mismatch" in issue for issue in self.check()))

    def test_detect_absent_evidence(self):
        self.completed_fixture()
        self.evidence.unlink()
        self.assertTrue(all("missing or empty evidence" in issue for issue in self.check()))

    def test_evidence_path_must_stay_inside_record_directory(self):
        self.completed_fixture()
        self.record["standalone"][STANDALONE[0]]["evidence"][0]["file"] = "../outside.txt"
        self.assertEqual(self.check(), [f"standalone.{STANDALONE[0]}: invalid or duplicate evidence path '../outside.txt'"])


if __name__ == "__main__":
    unittest.main()
