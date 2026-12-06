#!/usr/bin/env python3
"""Assemble a WildBoar Link distribution from independently built inputs."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
import zipfile

ROOT = Path(__file__).resolve().parents[2]
FLASH_LAYOUT = (
    (0x0000, "bootloader.bin"),
    (0x8000, "partitions.bin"),
    (0xE000, "boot_app0.bin"),
    (0x10000, "firmware.bin"),
)
FLASH_CAPACITY = 8 * 1024 * 1024
ESP32S3_CHIP_ID = 9
ESP32_FILE = "wildboar_link_esp32s3_full_flash.bin"
INSTALL_FILE = "INSTALL.md"
FAP_TARGETS = (
    ("official", "1.5.1", "88.2"),
    ("momentum", "mntm-012", "87.1"),
)


def package_targets():
    targets = {
        target: {"file": f"wildboar_link_{target}_{firmware}.fap", "firmware": firmware, "sdk_api": api}
        for target, firmware, api in FAP_TARGETS
    }
    targets["esp32s3"] = {
        "file": ESP32_FILE,
        "board": "freenove-n8r8",
        "flash_offset": "0x0",
        "flash_size": "8MB",
        "layout": {name: hex(offset) for offset, name in FLASH_LAYOUT},
    }
    return targets


def sha256(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def check_fap(path, api, version):
    data = path.read_bytes()
    if len(data) < 52 or not data.startswith(b"\x7fELF\x01\x01"):
        raise ValueError(f"{path} is not a little-endian 32-bit ELF")
    if int.from_bytes(data[18:20], "little") != 40:
        raise ValueError(f"{path} is not an ARM ELF")
    section_offset = int.from_bytes(data[32:36], "little")
    stride = int.from_bytes(data[46:48], "little")
    count = int.from_bytes(data[48:50], "little")
    string_index = int.from_bytes(data[50:52], "little")
    if stride != 40 or string_index >= count or section_offset + stride * count > len(data):
        raise ValueError(f"{path} has an invalid ELF section table")
    section_table = data[section_offset:section_offset + stride * count]

    def field(section, offset):
        start = section * stride + offset
        return int.from_bytes(section_table[start:start + 4], "little")

    string_offset, string_size = field(string_index, 16), field(string_index, 20)
    if string_offset + string_size > len(data):
        raise ValueError(f"{path} has a truncated ELF section name table")
    strings = data[string_offset:string_offset + string_size]
    for section in range(count):
        start = field(section, 0)
        end = strings.find(b"\0", start)
        if strings[start:end] == b".fapmeta":
            offset = field(section, 16)
            size = field(section, 20)
            if size < 85 or offset + size > len(data):
                raise ValueError(f"{path} has truncated FAP metadata")
            metadata = data[offset:offset + size]
            magic, revision, sdk_api, target, _, app_version = struct.unpack_from("<IIIhhI", metadata)
            if magic != 0x52474448 or revision != 1:
                raise ValueError(f"{path} has an unsupported FAP manifest")
            expected_api = tuple(map(int, api.split(".")))
            if (sdk_api >> 16, sdk_api & 0xFFFF) != expected_api:
                raise ValueError(f"{path} does not have expected FAP API {api}")
            if target != 7:
                raise ValueError(f"{path} does not target Flipper Zero F7")
            expected_app = tuple(map(int, version.split(".")[:2]))
            if (app_version >> 16, app_version & 0xFFFF) != expected_app:
                raise ValueError(f"{path} does not match application version {version}")
            if metadata[20:52].split(b"\0", 1)[0] != b"WildBoar Link":
                raise ValueError(f"{path} does not identify the WildBoar Link app")
            return
    raise ValueError(f"{path} has no .fapmeta section")


def validate_flash_inputs(inputs):
    if len({path.resolve() for path in inputs}) != len(inputs):
        raise ValueError("ESP32 component files must be distinct")
    limits = [offset for offset, _ in FLASH_LAYOUT[1:]] + [FLASH_CAPACITY]
    for (offset, name), path, limit in zip(FLASH_LAYOUT, inputs, limits, strict=True):
        if not path.is_file() or path.stat().st_size == 0:
            raise ValueError(f"Missing or empty ESP32 component {name} at {hex(offset)}")
        if path.stat().st_size > limit - offset:
            raise ValueError(f"ESP32 component {name} exceeds the flash range at {hex(offset)}")

    bootloader, partitions, boot_app0, firmware = inputs
    for path in (bootloader, firmware):
        with path.open("rb") as source:
            header = source.read(24)
        if len(header) < 24 or header[0] != 0xE9 or header[1] == 0:
            raise ValueError(f"{path} has an invalid ESP image header")
        if int.from_bytes(header[12:14], "little") != ESP32S3_CHIP_ID:
            raise ValueError(f"{path} is not an ESP32-S3 image")

    table = partitions.read_bytes()
    required_partitions = {0xE000: (1, 0, boot_app0), 0x10000: (0, 0x10, firmware)}
    for index in range(0, len(table) - 31, 32):
        magic, kind, subtype, offset, size = struct.unpack_from("<HBBII", table, index)
        if magic in (0xEBEB, 0xFFFF):
            break
        if magic != 0x50AA:
            raise ValueError("ESP32 partition table contains an invalid entry")
        if offset in required_partitions:
            expected_kind, expected_subtype, path = required_partitions.pop(offset)
            if (kind, subtype) != (expected_kind, expected_subtype):
                raise ValueError(f"ESP32 partition at {hex(offset)} has an unexpected type")
            if size < path.stat().st_size or offset + size > FLASH_CAPACITY:
                raise ValueError(f"{path.name} does not fit its ESP32 partition")
    if required_partitions:
        raise ValueError("ESP32 partition table lacks the N8R8 OTA data or app0 partition")


def merge_esp32(inputs, destination):
    validate_flash_inputs(inputs)
    command = [
        sys.executable, "-m", "esptool", "--chip", "esp32s3", "merge_bin",
        "--flash_mode", "dio", "--flash_freq", "80m", "--flash_size", "8MB",
        "-o", str(destination),
    ]
    for (offset, _), path in zip(FLASH_LAYOUT, inputs, strict=True):
        command.extend([hex(offset), str(path)])
    subprocess.run(command, check=True)
    image = destination.read_bytes()
    if image[:1] != b"\xe9":
        raise ValueError("Combined ESP32 image is missing its header")
    for (offset, name), path in zip(FLASH_LAYOUT[1:], inputs[1:], strict=True):
        component = path.read_bytes()
        if image[offset:offset + len(component)] != component:
            raise ValueError(f"ESP32 component {name} is missing at {hex(offset)}")


def check_build_id(path, target, version):
    build_id = f"WBL:{target}:{version}".encode("ascii") + b"\0"
    if build_id not in path.read_bytes():
        raise ValueError(f"{path} lacks the expected {target} build ID {version}")


def package(args):
    version = (ROOT / "VERSION").read_text().strip()
    if not re.fullmatch(r"\d+\.\d+\.\d+(?:-[a-zA-Z0-9.-]+)?", version):
        raise ValueError("VERSION must contain a semantic version")
    if args.source_revision and not re.fullmatch(r"[0-9a-f]{40}", args.source_revision):
        raise ValueError("Source revision must be a full Git commit hash")
    protocol_header = (ROOT / "protocol/shared/wblp.h").read_text(encoding="utf-8")
    protocol_version = re.search(r"\bWBLP_VERSION\s*=\s*([0-9]+)\s*,", protocol_header)
    if protocol_version is None:
        raise ValueError("Could not determine the WBLP protocol version")
    published_version = version if "-" in version else f"{version}-unverified"
    archive_name = f"wildboar-link-{published_version}.zip"
    args.output_dir.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=args.output_dir) as temporary:
        stage = Path(temporary)
        manifest = {
            "version": version,
            "firmware_version": version,
            "protocol_version": int(protocol_version[1]),
            "hardware_verified": False,
            "targets": package_targets(),
        }
        if args.source_revision:
            manifest["source_revision"] = args.source_revision
        for (target, _, api), source in zip(
            FAP_TARGETS, (args.official_fap, args.momentum_fap), strict=True
        ):
            artifact = stage / manifest["targets"][target]["file"]
            artifact.write_bytes(source.read_bytes())
            check_fap(artifact, api, version)
            check_build_id(artifact, "flipper-f7", version)
        flash_inputs = [
            args.boot_app0 if name == "boot_app0.bin" else args.build_dir / name
            for _, name in FLASH_LAYOUT
        ]
        check_build_id(args.build_dir / "firmware.bin", "freenove-n8r8", version)
        merge_esp32(flash_inputs, stage / ESP32_FILE)
        (stage / INSTALL_FILE).write_bytes((ROOT / "docs/install.md").read_bytes())
        manifest["sha256"] = {
            path.name: sha256(path) for path in sorted(stage.iterdir())
        }
        (stage / "manifest.json").write_text(
            json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8"
        )
        (stage / "SHA256SUMS").write_text(
            "".join(f"{sha256(path)}  {path.name}\n" for path in sorted(stage.iterdir())),
            encoding="utf-8",
        )
        with zipfile.ZipFile(stage / archive_name, "w") as archive:
            for path in sorted(stage.iterdir()):
                if path.name == archive_name:
                    continue
                entry = zipfile.ZipInfo(path.name, date_time=(1980, 1, 1, 0, 0, 0))
                entry.create_system = 3
                entry.external_attr = 0o100644 << 16
                archive.writestr(entry, path.read_bytes())
        (stage / f"{archive_name}.sha256").write_text(
            f"{sha256(stage / archive_name)}  {archive_name}\n", encoding="utf-8"
        )
        for path in sorted(stage.iterdir()):
            path.replace(args.output_dir / path.name)
    print(args.output_dir / archive_name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("build-dir", "boot-app0", "official-fap", "momentum-fap", "output-dir"):
        parser.add_argument(f"--{option}", required=True, type=Path)
    parser.add_argument("--source-revision")
    args = parser.parse_args()
    try:
        package(args)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Packaging failed: {error}\n")


if __name__ == "__main__":
    main()
