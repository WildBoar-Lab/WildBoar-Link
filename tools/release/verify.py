#!/usr/bin/env python3
"""Verify a WildBoar Link archive and its SHA-256 sidecar offline."""

import argparse
import hashlib
import hmac
import json
from pathlib import Path
import re
import zipfile
import zlib

from package import FLASH_CAPACITY, INSTALL_FILE, package_targets

DIGEST = re.compile(r"[0-9a-f]{64}")
VERSION = re.compile(r"[0-9]+\.[0-9]+\.[0-9]+(?:-[a-zA-Z0-9.-]+)?")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def compare_digest(actual, expected, filename):
    require(isinstance(expected, str) and DIGEST.fullmatch(expected), f"Invalid SHA-256 for {filename}")
    require(hmac.compare_digest(actual, expected), f"SHA-256 mismatch for {filename}")


def parse_checksums(data):
    checksums = {}
    for line in data.decode("ascii").splitlines():
        digest, separator, name = line.partition("  ")
        require(separator and name and DIGEST.fullmatch(digest), "Invalid SHA256SUMS line")
        require(name not in checksums, f"Duplicate checksum for {name}")
        checksums[name] = digest
    return checksums


def read_manifest(data):
    def unique_keys(pairs):
        result = {}
        for key, value in pairs:
            require(key not in result, f"Duplicate manifest field {key}")
            result[key] = value
        return result

    manifest = json.loads(data, object_pairs_hook=unique_keys)
    require(isinstance(manifest, dict), "Manifest must be a JSON object")
    return manifest


def verify(archive_path, checksum_path, expected_version=None):
    with checksum_path.open("rb") as source:
        sidecar = parse_checksums(source.read(1024))
        require(not source.read(1), "SHA-256 sidecar exceeds 1024 bytes")
    require(set(sidecar) == {archive_path.name}, "SHA-256 sidecar names a different archive")
    targets = package_targets()
    artifacts = {target["file"] for target in targets.values()}
    with archive_path.open("rb") as source:
        require(0 < source.seek(0, 2) <= 4 * FLASH_CAPACITY, "ZIP exceeds the archive size limit")
        source.seek(0)
        compare_digest(hashlib.file_digest(source, "sha256").hexdigest(),
                       sidecar[archive_path.name], archive_path.name)
        source.seek(0)
        with zipfile.ZipFile(source) as archive:
            return verify_members(archive, targets, artifacts, expected_version)


def verify_members(archive, targets, artifacts, expected_version):
    members = archive.infolist()
    if INSTALL_FILE in archive.namelist():
        artifacts.add(INSTALL_FILE)
    limits = {filename: FLASH_CAPACITY for filename in artifacts}
    if INSTALL_FILE in artifacts:
        limits[INSTALL_FILE] = 16 * 1024
    limits.update({"manifest.json": 16 * 1024, "SHA256SUMS": 4 * 1024})
    require(len(members) == len(limits) and {entry.filename for entry in members} == set(limits),
            "ZIP has missing, unexpected or duplicate files")
    for entry in members:
        require(0 < entry.file_size <= limits[entry.filename], f"Invalid size for {entry.filename}")
    manifest_bytes = archive.read("manifest.json")
    checksums = parse_checksums(archive.read("SHA256SUMS"))
    manifest = read_manifest(manifest_bytes)
    version = manifest.get("version")
    require(isinstance(version, str) and VERSION.fullmatch(version), "Manifest version is invalid")
    if expected_version is not None:
        require(version == expected_version, f"Manifest version {version} differs from {expected_version}")
    if "firmware_version" in manifest or "protocol_version" in manifest:
        require(manifest.get("firmware_version") == version, "Firmware version differs from package version")
        protocol = manifest.get("protocol_version")
        require(type(protocol) is int and protocol == 1, "Unsupported WBLP protocol version")
    revision = manifest.get("source_revision")
    if "source_revision" in manifest:
        require(isinstance(revision, str) and re.fullmatch(r"[0-9a-f]{40}", revision),
                "Invalid manifest source revision")
    require(manifest.get("hardware_verified") is False, "Unexpected hardware verification status")
    require(manifest.get("targets") == targets, "Unexpected manifest target metadata")
    manifest_hashes = manifest.get("sha256")
    require(isinstance(manifest_hashes, dict) and set(manifest_hashes) == artifacts,
            "Manifest SHA-256 file list does not match the package")
    require(set(checksums) == artifacts | {"manifest.json"}, "SHA256SUMS file list does not match the package")
    compare_digest(hashlib.sha256(manifest_bytes).hexdigest(), checksums["manifest.json"], "manifest.json")
    for filename in sorted(artifacts):
        with archive.open(filename) as stream:
            actual = hashlib.file_digest(stream, "sha256").hexdigest()
        compare_digest(actual, manifest_hashes[filename], filename)
        compare_digest(actual, checksums[filename], filename)
    return version


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     epilog="Obtain the expected SHA-256 sidecar from a trusted source.")
    parser.add_argument("archive", type=Path)
    parser.add_argument("--sha256", type=Path, help="sidecar path (defaults to ARCHIVE.sha256)")
    parser.add_argument("--expected-version")
    args = parser.parse_args()
    try:
        version = verify(args.archive, args.sha256 or Path(f"{args.archive}.sha256"), args.expected_version)
    except (OSError, ValueError, RuntimeError, EOFError, zipfile.BadZipFile, zlib.error) as error:
        parser.exit(1, f"Verification failed: {error}\n")
    print(f"Verified {args.archive.name}, version {version} (hardware unverified)")


if __name__ == "__main__":
    main()
