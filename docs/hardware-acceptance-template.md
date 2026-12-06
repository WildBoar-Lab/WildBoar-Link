# Hardware acceptance record

Complete one copy per release package. Use the [bench checklist](hardware-check.md) and [machine-readable record](release-readiness.md#hardware-acceptance). Attach logs or screenshots to each result. Remove passwords and unrelated network details from shared evidence.

## Package and bench

- Version, commit and build ID
- ZIP name and SHA-256
- SHA-256 for the ESP32 image, Official FAP and Momentum FAP
- Date, time zone and operator
- ESP32 board revision, flash and PSRAM
- Flipper model and Official/Momentum firmware versions
- Test AP security modes and authorized BLE test device

## Results

Record pass, fail or pending for Official and Momentum. The standalone ESP32 test needs one result.

- ESP32 USB–UART with 30 pings, counters and self-test JSON
- FAP startup, exit, repeated launches, responsiveness and UART/power recovery
- Identify LED timer and cleanup, pin 1 voltage and automatic release
- Wi-Fi scans with open, WPA2, WPA3 and hidden SSID fixtures
- BLE advertisements, GATT discovery/reads, cancellation and radio switching
- Signal Tracker gaps and CSV
- DHCP, wrong password, cancellation and link loss
- Gateway ping, DNS, TCP, HTTP HEAD/GET and HTTPS invalid-certificate handling
- Text preview limit and response content type
- HTTPS POST confirmation, cancellation and TLS failures
- IP Range results, progress and cancellation
- mDNS on the authorized local segment
- Saved profiles, log, favorites and settings after restart
- Wi-Fi Forget, password re-entry and interrupted storage recovery

## Decision

Record the overall result, evidence links, open defects, date and release owner. Mark the package accepted after all required scenarios pass on that exact build.
