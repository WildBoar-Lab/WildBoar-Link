#!/usr/bin/env python3
"""Check saved CI and owner sign-off records for a WildBoar Link package."""

import argparse
import json
from pathlib import Path
import re
import zipfile
import zlib

from acceptance import package_identity, text, timestamp
from verify import read_manifest

GITHUB_REPO = re.compile(r"[A-Za-z0-9-]+/[A-Za-z0-9_.-]+")
COMMIT = re.compile(r"[0-9a-f]{40}")
CI_WORKFLOW = "WildBoar Link CI"
REQUIRED_JOBS = ("host", "esp32", "flipper (official)", "flipper (momentum)", "package")


def read_json_file(path):
    with path.open("rb") as source:
        data = source.read(512 * 1024 + 1)
    if len(data) > 512 * 1024:
        raise ValueError(f"{path}: JSON exceeds 512 KiB")
    return read_manifest(data)


def package_revision(archive):
    with zipfile.ZipFile(archive) as package:
        manifest = read_manifest(package.read("manifest.json"))
    revision = manifest.get("source_revision")
    if not isinstance(revision, str) or not COMMIT.fullmatch(revision):
        raise ValueError("Package has no source revision. Use the ZIP from the project's CI artifact.")
    return revision


def approval_template(identity, revision, ci_url):
    return {
        "package": identity,
        "source_revision": revision,
        "ci_run": ci_url,
        "owner": "",
        "approved_at": "",
        "publication_approved": False,
    }


def job_name(raw):
    if not isinstance(raw, str):
        return ""
    # The default matrix display name may include SDK release, URL and checksum.
    matrix = re.match(r"flipper \((official|momentum)(?:,|\))", raw)
    return f"flipper ({matrix[1]})" if matrix else raw


def check_ci(run, repository, revision):
    issues = []
    url = run.get("url")
    expected_url = rf"https://github\.com/{re.escape(repository)}/actions/runs/[1-9][0-9]*"
    if not isinstance(url, str) or not re.fullmatch(expected_url, url, re.IGNORECASE):
        issues.append(f"CI run URL does not identify a run in {repository}")
    if run.get("workflowName") != CI_WORKFLOW:
        issues.append(f"CI workflow must be {CI_WORKFLOW}")
    if run.get("headSha") != revision:
        issues.append("CI commit differs from the package source revision")
    if run.get("event") not in ("push", "workflow_dispatch"):
        issues.append("CI run must be triggered by push or workflow_dispatch")
    if run.get("status") != "completed" or run.get("conclusion") != "success":
        issues.append("CI run did not complete successfully")
    jobs = run.get("jobs")
    jobs = jobs if isinstance(jobs, list) else []
    results = {}
    for job in jobs:
        if isinstance(job, dict):
            name = job_name(job.get("name"))
            if name in REQUIRED_JOBS:
                results.setdefault(name, []).append(job)
    for name in REQUIRED_JOBS:
        records = results.get(name, [])
        if len(records) != 1:
            issues.append(f"CI job {name}: expected one result, found {len(records)}")
        elif records[0].get("status") != "completed" or records[0].get("conclusion") != "success":
            issues.append(f"CI job {name}: did not complete successfully")
    return issues


def check_approval(record, identity, revision, ci_url):
    issues = []
    if record.get("package") != identity:
        issues.append("Owner approval refers to a different package")
    if record.get("source_revision") != revision:
        issues.append("Owner approval refers to a different source revision")
    if record.get("ci_run") != ci_url:
        issues.append("Owner approval refers to a different CI run")
    if not text(record.get("owner")):
        issues.append("Owner approval must name the approver")
    if not timestamp(record.get("approved_at")):
        issues.append("Owner approval must include a timestamp with an offset")
    if record.get("publication_approved") is not True:
        issues.append("Owner approval for publication is pending")
    return issues


def main():
    parser = argparse.ArgumentParser(
        description=__doc__,
        epilog="Use CI data from GitHub and approval from the project owner. This offline check "
               "checks record consistency and does not authenticate the records or check hardware.",
    )
    commands = parser.add_subparsers(dest="command", required=True)
    init = commands.add_parser("init", help="write a pending owner approval record to stdout")
    check = commands.add_parser("check", help="check CI and approval records")
    for command in (init, check):
        command.add_argument("archive", type=Path)
        command.add_argument("--sha256", type=Path, help="override the archive SHA-256 sidecar")
        command.add_argument("--repository", required=True, help="expected GitHub.com OWNER/REPO")
        command.add_argument("--ci", required=True, type=Path, help="saved GitHub workflow run JSON")
    check.add_argument("--approval", required=True, type=Path, help="owner approval JSON")
    args = parser.parse_args()
    try:
        if not GITHUB_REPO.fullmatch(args.repository):
            raise ValueError("--repository must be GitHub.com OWNER/REPO")
        identity = package_identity(args.archive, args.sha256)
        revision = package_revision(args.archive)
        run = read_json_file(args.ci)
        issues = check_ci(run, args.repository, revision)
        if args.command == "check":
            issues.extend(check_approval(read_json_file(args.approval), identity, revision, run.get("url")))
    except (OSError, ValueError, RuntimeError, EOFError, zipfile.BadZipFile, zlib.error) as error:
        parser.exit(1, f"Software sign-off check failed: {error}\n")
    if issues:
        parser.exit(1, "\n".join(issues) + "\n")
    if args.command == "init":
        print(json.dumps(approval_template(identity, revision, run["url"]), indent=2))
        return
    print("CI and owner records are consistent. Confirm their provenance and review hardware acceptance before release.")


if __name__ == "__main__":
    main()
