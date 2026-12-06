import hashlib
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
import warnings
import zipfile

from package import INSTALL_FILE, package_targets
from verify import verify


def digest(data):
    return hashlib.sha256(data).hexdigest()


class VerifyTests(unittest.TestCase):
    def setUp(self):
        directory = TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.archive = Path(directory.name) / "wildboar-link.zip"
        self.sidecar = Path(f"{self.archive}.sha256")
        targets = package_targets()
        self.artifacts = {target["file"]: b"build data" for target in targets.values()}
        self.artifacts[INSTALL_FILE] = b"Installation"
        self.manifest = {
            "version": "0.9.0-dev",
            "firmware_version": "0.9.0-dev",
            "protocol_version": 1,
            "hardware_verified": False,
            "targets": targets,
        }

    def build(self, mutation=lambda files: None, duplicate=None):
        files = self.artifacts.copy()
        self.manifest["sha256"] = {name: digest(data) for name, data in files.items()}
        files["manifest.json"] = json.dumps(self.manifest).encode()
        files["SHA256SUMS"] = "".join(f"{digest(data)}  {name}\n" for name, data in files.items()).encode()
        mutation(files)
        with zipfile.ZipFile(self.archive, "w") as output:
            for name, data in files.items():
                output.writestr(name, data)
            if duplicate:
                with warnings.catch_warnings():
                    warnings.simplefilter("ignore", UserWarning)
                    output.writestr(duplicate, files[duplicate])
        self.sidecar.write_text(f"{digest(self.archive.read_bytes())}  {self.archive.name}\n")

    def test_current_package(self):
        self.build()
        self.assertEqual(verify(self.archive, self.sidecar, "0.9.0-dev"), "0.9.0-dev")

    def test_legacy_package(self):
        del self.manifest["firmware_version"]
        del self.manifest["protocol_version"]
        del self.artifacts[INSTALL_FILE]
        self.build()
        self.assertEqual(verify(self.archive, self.sidecar), "0.9.0-dev")

    def test_wrong_outer_checksum(self):
        self.build()
        self.sidecar.write_text(f"{'0' * 64}  {self.archive.name}\n")
        with self.assertRaisesRegex(ValueError, "SHA-256 mismatch"):
            verify(self.archive, self.sidecar)

    def test_tampered_artifact_with_recomputed_outer_checksum(self):
        self.build(lambda files: files.update({INSTALL_FILE: b"Changed"}))
        with self.assertRaisesRegex(ValueError, "SHA-256 mismatch.*INSTALL.md"):
            verify(self.archive, self.sidecar)

    def test_duplicate_archive_members(self):
        self.build(duplicate="manifest.json")
        with self.assertRaisesRegex(ValueError, "duplicate files"):
            verify(self.archive, self.sidecar)

    def test_unexpected_archive_members(self):
        self.build(lambda files: files.update({"../unexpected": b"Extra"}))
        with self.assertRaisesRegex(ValueError, "unexpected"):
            verify(self.archive, self.sidecar)

    def test_version_mismatch(self):
        self.build()
        with self.assertRaisesRegex(ValueError, "differs from"):
            verify(self.archive, self.sidecar, "1.0.0")

    def test_unsupported_protocol(self):
        self.manifest["protocol_version"] = 2
        self.build()
        with self.assertRaisesRegex(ValueError, "protocol version"):
            verify(self.archive, self.sidecar)


if __name__ == "__main__":
    unittest.main()
