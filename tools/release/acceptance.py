#!/usr/bin/env python3
"""Create or check an offline WildBoar Link hardware acceptance record."""

import argparse
from datetime import datetime
import json
from pathlib import Path
import zipfile
import zlib

from package import FAP_TARGETS, sha256
from verify import DIGEST, parse_checksums, read_manifest, verify

FAMILIES = {target: firmware for target, firmware, _ in FAP_TARGETS}
STANDALONE = ("esp32_uart_ping_selftest",)
FLIPPER = (
    "fap_lifecycle_uart_power_recovery",
    "identify_led_timeout_exit",
    "power_5v_confirm_measure_disable",
    "wifi_passive_open_wpa2_wpa3_hidden",
    "ble_gatt_discovery_and_radio_switching",
    "ble_gatt_read_and_access_refusal",
    "signal_tracker_and_csv",
    "network_lab_dhcp_auth_cancel_recovery",
    "gateway_dns_tcp_http_head_get_https",
    "http_declared_content_length",
    "http_text_preview_limits",
    "https_post_confirmation_and_tls",
    "local_icmp_range_progress_and_cancel",
    "mdns_local_discovery",
    "saved_profiles_history_favorites_settings",
    "wifi_saved_password_forget",
    "interrupted_storage_write_recovery",
    "repeat_launch_and_display_responsiveness",
)


def package_identity(archive, sidecar):
    sidecar = sidecar or Path(f"{archive}.sha256")
    version = verify(archive, sidecar)
    digest = sha256(archive)
    with sidecar.open("rb") as source:
        expected = parse_checksums(source.read(1024))
    if expected.get(archive.name) != digest:
        raise ValueError("Archive changed while it was being checked")
    return {"file": archive.name, "sha256": digest, "version": version}


def pending(names):
    return {name: {"status": "pending", "evidence": [], "notes": ""} for name in names}


def template(identity):
    return {
        "schema_version": 1,
        "package": identity,
        "operator": "",
        "tested_at": "",
        "esp32": {"board": "", "revision": "", "flash_bytes": None, "psram_bytes": None},
        "test_network": "",
        "ble_fixture": "",
        "standalone": pending(STANDALONE),
        "flipper": {
            family: {"device": "", "firmware": firmware, "scenarios": pending(FLIPPER)}
            for family, firmware in FAMILIES.items()
        },
    }


def text(value):
    return isinstance(value, str) and bool(value.strip())


def timestamp(value):
    if not text(value):
        return False
    try:
        parsed = datetime.fromisoformat(value)
        return parsed.utcoffset() is not None
    except ValueError:
        return False


def validate_evidence(items, folder, label, issues):
    if not isinstance(items, list) or not items:
        issues.append(f"{label}: missing evidence")
        return
    seen = set()
    for item in items:
        if not isinstance(item, dict) or not text(item.get("file")):
            issues.append(f"{label}: invalid evidence entry")
            continue
        name = item["file"]
        relative = Path(name)
        path = (folder / relative).resolve()
        if relative.is_absolute() or not path.is_relative_to(folder) or path == folder or path in seen:
            issues.append(f"{label}: invalid or duplicate evidence path {name!r}")
            continue
        seen.add(path)
        digest = item.get("sha256")
        if not isinstance(digest, str) or not DIGEST.fullmatch(digest):
            issues.append(f"{label}: missing or invalid evidence SHA-256 for {name!r}")
        elif not path.is_file() or not path.stat().st_size:
            issues.append(f"{label}: missing or empty evidence {name!r}")
        elif sha256(path) != digest:
            issues.append(f"{label}: evidence SHA-256 mismatch for {name!r}")


def validate_scenarios(report, names, folder, label, issues):
    report = report if isinstance(report, dict) else {}
    for name in sorted(report.keys() - set(names)):
        issues.append(f"{label}.{name}: unknown scenario")
    for name in names:
        scenario_label = f"{label}.{name}"
        result = report.get(name)
        if not isinstance(result, dict):
            issues.append(f"{scenario_label}: missing")
            continue
        if result.get("status") == "pending":
            issues.append(f"{scenario_label}: pending")
            continue
        status = result.get("status")
        if status == "failed":
            notes = result.get("notes")
            issues.append(f"{scenario_label}: failed" + (f" ({notes.strip()})" if text(notes) else ""))
        elif status != "passed":
            issues.append(f"{scenario_label}: invalid status")
            continue
        validate_evidence(result.get("evidence"), folder, scenario_label, issues)


def validate(record, identity, folder):
    issues = []
    if type(record.get("schema_version")) is not int or record["schema_version"] != 1:
        issues.append("schema_version: expected 1")
    if record.get("package") != identity:
        issues.append("package: version, filename or SHA-256 differs from the verified ZIP")
    for field in ("operator", "test_network", "ble_fixture"):
        if not text(record.get(field)):
            issues.append(f"{field}: missing")
    if not timestamp(record.get("tested_at")):
        issues.append("tested_at: enter an ISO 8601 date and time with offset")
    esp32 = record.get("esp32")
    esp32 = esp32 if isinstance(esp32, dict) else {}
    for field in ("board", "revision"):
        if not text(esp32.get(field)):
            issues.append(f"esp32.{field}: missing")
    for field in ("flash_bytes", "psram_bytes"):
        if type(esp32.get(field)) is not int or esp32[field] != 8 * 1024 * 1024:
            issues.append(f"esp32.{field}: expected 8388608 (N8R8)")
    validate_scenarios(record.get("standalone"), STANDALONE, folder, "standalone", issues)
    flipper = record.get("flipper")
    flipper = flipper if isinstance(flipper, dict) else {}
    for family in sorted(flipper.keys() - FAMILIES.keys()):
        issues.append(f"flipper.{family}: unknown firmware family")
    for family, firmware in FAMILIES.items():
        setup = flipper.get(family)
        setup = setup if isinstance(setup, dict) else {}
        if not text(setup.get("device")):
            issues.append(f"flipper.{family}.device: missing")
        if setup.get("firmware") != firmware:
            issues.append(f"flipper.{family}.firmware: expected {firmware}")
        validate_scenarios(setup.get("scenarios"), FLIPPER, folder, f"flipper.{family}", issues)
    return issues


def read_record(path):
    with path.open("rb") as source:
        data = source.read(256 * 1024 + 1)
    if len(data) > 256 * 1024:
        raise ValueError("Acceptance record exceeds 256 KiB")
    return read_manifest(data)


def main():
    parser = argparse.ArgumentParser(
        description=__doc__,
        epilog='Use status "pending", "passed" or "failed"; add evidence entries '
               '{"file": "relative/path", "sha256": "..."} alongside the record.',
    )
    commands = parser.add_subparsers(dest="command", required=True)
    init = commands.add_parser("init", help="write a blank JSON record to stdout")
    check = commands.add_parser("check", help="check a completed JSON record and local evidence")
    for command in (init, check):
        command.add_argument("archive", type=Path)
        command.add_argument("--sha256", type=Path, help="override the archive SHA-256 sidecar")
    check.add_argument("record", type=Path)
    args = parser.parse_args()
    try:
        identity = package_identity(args.archive, args.sha256)
        if args.command == "init":
            print(json.dumps(template(identity), indent=2))
            return
        issues = validate(read_record(args.record), identity, args.record.resolve().parent)
    except (OSError, ValueError, RuntimeError, EOFError, zipfile.BadZipFile, zlib.error) as error:
        parser.exit(1, f"Acceptance check failed: {error}\n")
    if issues:
        parser.exit(1, "\n".join(issues) + "\n")
    print("Record and evidence hashes are complete. Check the evidence before approving the release.")


if __name__ == "__main__":
    main()
