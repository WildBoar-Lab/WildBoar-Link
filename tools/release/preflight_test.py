from argparse import Namespace
from pathlib import Path
import unittest
from unittest.mock import patch

from preflight import preflight


class PreflightTests(unittest.TestCase):
    def setUp(self):
        self.args = Namespace(
            archive=Path("fixture.zip"), sha256=None, expected_version=None,
            hardware_record=None, repository=None, ci=None, approval=None,
        )
        self.identity = {"version": "0.9.6-dev", "file": "fixture.zip", "sha256": "a" * 64}
        identity_patch = patch("preflight.package_identity", return_value=self.identity)
        self.verify_identity = identity_patch.start()
        self.addCleanup(identity_patch.stop)

    def supply_records(self):
        self.args.hardware_record = Path("hardware.json")
        self.args.repository = "example/repo"
        self.args.ci = Path("ci.json")
        self.args.approval = Path("owner.json")

    def test_archive_only_reports_all_missing_inputs(self):
        identity, results = preflight(self.args)
        self.assertEqual(identity, self.identity)
        self.assertEqual(results["Archive"], [])
        self.assertEqual(len(results["Hardware record"]), 1)
        self.assertEqual(len(results["CI and owner records"]), 3)

    def test_expected_version_mismatch(self):
        self.args.expected_version = "1.0.0-rc.1"
        _, results = preflight(self.args)
        self.assertEqual(results["Archive"], ["Archive version 0.9.6-dev differs from 1.0.0-rc.1"])

    def test_bad_archive_prevents_evidence_checks(self):
        self.supply_records()
        self.verify_identity.side_effect = ValueError("fixture hash mismatch")
        identity, results = preflight(self.args)
        self.assertIsNone(identity)
        self.assertEqual(results["Archive"], ["fixture hash mismatch"])
        for section in ("Hardware record", "CI and owner records"):
            self.assertIn("Archive verification must succeed", results[section][0])

    def test_each_record_check_runs(self):
        self.supply_records()
        run = {"url": "https://github.com/example/repo/actions/runs/123"}
        revision = "a" * 40
        with (patch("preflight.read_record", return_value={"hardware": "fixture"}),
              patch("preflight.validate", return_value=["hardware failure"]) as hardware,
              patch("preflight.package_revision", return_value=revision),
              patch("preflight.read_json_file", side_effect=[run, {"owner": "fixture"}]),
              patch("preflight.check_ci", return_value=["CI failure"]) as ci,
              patch("preflight.check_approval", return_value=["owner failure"]) as owner):
            _, results = preflight(self.args)
        self.assertEqual(results["Hardware record"], ["hardware failure"])
        self.assertEqual(results["CI and owner records"], ["CI failure", "owner failure"])
        hardware.assert_called_once_with({"hardware": "fixture"}, self.identity, Path.cwd())
        ci.assert_called_once_with(run, "example/repo", revision)
        owner.assert_called_once_with({"owner": "fixture"}, self.identity, revision, run["url"])


if __name__ == "__main__":
    unittest.main()
