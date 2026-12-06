# Build and release readiness

CI builds ESP32 separately from the two Flipper FAPs. The SDKs are Official 1.5.1 (API 88.2) and Momentum mntm-012 (API 87.1). CI verifies each SDK download by SHA-256 before passing it to uFBT.

## Host checks

Use Python 3.11, pyserial 3.5 and C/C++ compilers.

```sh
python3 -m pip install pyserial==3.5
bash tools/release/host-tests.sh
WILDBOAR_LOOPBACK_TESTS=1 bash tools/release/host-tests.sh
```

The loopback suite requires local sockets and adds TCP/HTTP integration coverage.

## Build the package

Use PlatformIO 6.1.18, uFBT 0.2.6 and esptool 4.9.0. Build each FAP with a separate SDK, retaining both output files.

```sh
pio run --project-dir firmware --environment freenove-n8r8
python3 -m pip install esptool==4.9.0
python3 tools/release/package.py \
  --build-dir firmware/.pio/build/freenove-n8r8 \
  --boot-app0 "/path/to/boot_app0.bin" \
  --official-fap /path/to/official/wildboar_link.fap \
  --momentum-fap /path/to/momentum/wildboar_link.fap \
  --source-revision "$(git rev-parse HEAD)" \
  --output-dir builds/1.0.0-rc.1
```

The archive contains both FAPs, the complete Freenove image at 0x0, INSTALL.md, a manifest and SHA-256 sums. The packager validates ELF metadata, target/API/version headers, ESP32 image segments and partition bounds. ZIP timestamps and file ordering are deterministic. Update `VERSION`, `protocol/shared/link_build.h` and the changelog together. If major/minor changes, update `flipper/application.fam` too.

Keep ZIP and .zip.sha256 from a trusted source in the same directory. Verify offline with:

```sh
python3 tools/release/verify.py "$ARCHIVE" --expected-version 1.0.0-rc.1
```

## CI and owner approval

Use the ZIP and checksum from the successful **WildBoar Link CI** artifact `wildboar-link-package`. Record the same run and review the package, hardware evidence and CI before signing off.

```sh
gh run view "$RUN_ID" --repo "$REPOSITORY" \
  --json url,workflowName,headSha,event,status,conclusion,jobs > ci-run.json
python3 tools/release/software_signoff.py init "$ARCHIVE" \
  --repository "$REPOSITORY" --ci ci-run.json > owner-approval.json
python3 tools/release/software_signoff.py check "$ARCHIVE" \
  --repository "$REPOSITORY" --ci ci-run.json --approval owner-approval.json
```

Set `owner`, `approved_at` with its time zone, and `publication_approved` after review. Software signoff checks the archive, CI commit, required jobs and recorded decision. The operator confirms the evidence source.

## Hardware acceptance

Run the [hardware checklist](hardware-check.md) on the exact release artifacts. Attach logs or screenshots with their SHA-256 digests. The [bench record](hardware-acceptance-template.md) describes required evidence.

```sh
python3 tools/release/acceptance.py init "$ARCHIVE" > acceptance.json
python3 tools/release/acceptance.py check "$ARCHIVE" acceptance.json
```

Complete ESP32, Official and Momentum results. Evidence paths are relative to the JSON form. The default package manifest records `hardware_verified: false`. Unsuffixed versions such as 1.0.0 are packaged with an `-unverified` archive suffix until stable publication is approved separately.

## Preflight

```sh
python3 tools/release/preflight.py "$ARCHIVE" --expected-version 1.0.0-rc.1 \
  --hardware-record acceptance.json --repository OWNER/REPO \
  --ci ci-run.json --approval owner-approval.json
```

Without complete evidence, preflight reports which items remain. See the [draft Apps Catalog submission](catalog-submission.md) for distribution requirements.
