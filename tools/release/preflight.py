#!/usr/bin/env python3
"""Check an archive and its saved release evidence offline."""

import argparse
from pathlib import Path
import zipfile
import zlib

from acceptance import package_identity, read_record, validate
from software_signoff import GITHUB_REPO, check_approval, check_ci, package_revision, read_json_file

INPUT_ERRORS = (OSError, ValueError, RuntimeError, EOFError, zipfile.BadZipFile, zlib.error)


def hardware_issues(record_path, identity):
    if record_path is None:
        return ["Missing hardware acceptance JSON (--hardware-record)"]
    if identity is None:
        return ["Archive verification must succeed before checking hardware records"]
    try:
        return validate(read_record(record_path), identity, record_path.resolve().parent)
    except INPUT_ERRORS as error:
        return [str(error)]


def software_issues(args, identity):
    missing = {
        "--repository": args.repository,
        "--ci": args.ci,
        "--approval": args.approval,
    }
    issues = [f"Missing software sign-off input {flag}" for flag, value in missing.items() if value is None]
    if issues:
        return issues
    if identity is None:
        return ["Archive verification must succeed before checking software records"]
    if not GITHUB_REPO.fullmatch(args.repository):
        return ["--repository must be GitHub.com OWNER/REPO"]
    try:
        revision = package_revision(args.archive)
        run = read_json_file(args.ci)
        issues = check_ci(run, args.repository, revision)
    except INPUT_ERRORS as error:
        return [str(error)]
    try:
        issues.extend(check_approval(read_json_file(args.approval), identity, revision, run.get("url")))
    except INPUT_ERRORS as error:
        issues.append(str(error))
    return issues


def preflight(args):
    package_issues = []
    identity = None
    try:
        identity = package_identity(args.archive, args.sha256)
        if args.expected_version and identity["version"] != args.expected_version:
            package_issues.append(
                f"Archive version {identity['version']} differs from {args.expected_version}"
            )
    except INPUT_ERRORS as error:
        package_issues.append(str(error))

    results = {
        "Archive": package_issues,
        "Hardware record": hardware_issues(args.hardware_record, identity),
        "CI and owner records": software_issues(args, identity),
    }
    return identity, results


def main():
    parser = argparse.ArgumentParser(
        description=__doc__,
        epilog="A successful check means the supplied records are consistent. Review the physical "
               "test evidence, CI provenance and owner approval before release.",
    )
    parser.add_argument("archive", type=Path)
    parser.add_argument("--sha256", type=Path, help="override the archive SHA-256 sidecar")
    parser.add_argument("--expected-version")
    parser.add_argument("--hardware-record", type=Path)
    parser.add_argument("--repository", help="expected GitHub.com OWNER/REPO")
    parser.add_argument("--ci", type=Path, help="saved workflow run JSON")
    parser.add_argument("--approval", type=Path, help="saved owner approval JSON")
    args = parser.parse_args()
    identity, results = preflight(args)
    for section, issues in results.items():
        if issues:
            print(f"{section} — requirements unmet")
            for issue in issues:
                print(f"  - {issue}")
        elif section == "Archive":
            print(f"{section} — integrity verified for {identity['version']}")
        else:
            print(f"{section} — supplied records consistent")
    if any(results.values()):
        parser.exit(1)
    print("Review the evidence and recorded owner approval before any release.")


if __name__ == "__main__":
    main()
