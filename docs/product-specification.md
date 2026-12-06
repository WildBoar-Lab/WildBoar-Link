# WildBoar Link product specification

WildBoar Link is a Flipper Zero interface for an external ESP32-S3 module. The ESP32 owns the radios and network stack. Flipper owns the display, controls, local data and UART client. The app provides visibility into nearby radio activity and tools for troubleshooting networks and devices the operator is authorized to use.

## Hardware and safety

The primary module is **Freenove FNK0085 N8R8**, with 8 MB flash and 8 MB PSRAM. The experimental DevKitC-1 v1.0 N8 profile uses 8 MB flash and no PSRAM. Use a verified target profile for any other board. UART is 3.3 V at 115200, 8N1. Flipper TX 13 maps to GPIO21 RX, Flipper RX 14 maps to GPIO47 TX, and Flipper GND 8 maps to module ground. See [hardware assembly](hardware/assembly.md) for the optional 5 V circuit and adapter files.

## Components and interfaces

- `flipper/` contains the FAP, UART dispatcher, tab navigation, network views, signal history and microSD stores. UI operations can be cancelled without blocking the render loop.
- `firmware/` contains UART transport, session management, radio ownership, scanning, Wi-Fi station mode, network checks and board-specific diagnostics. Radio transitions and shutdown should free active resources even if an operation fails.
- `protocol/` contains the implemented [WBLP wire specification](../protocol/specification.md) and shared codecs. Use the wire specification for actual commands, framing, capabilities and validation rules.
- `tools/` provides a UART client, fault simulator, archive packager and release checks. `tests/` provides host and integration coverage independently of the hardware bench.

A session starts with HELLO and capability discovery. The Flipper shows an explicit waiting or incompatible state when the handshake fails and clears stale capabilities on reconnect. Commands carry sequence and version information, and decoders validate lengths and CRC before dispatch. Shutdown, timeout and link loss cancel operations and release resources.

## User workflows

- **Home and Hardware.** Home shows UART connection, memory and uptime. Hardware exposes UART counters, firmware, reset reason, CRC/WBLP/RAM self-test and LED identification. With a verified harness, a confirmed power action controls the battery-powered 5 V output. A USB-powered Flipper supplies pin 1 directly.
- **Wi-Fi Networks.** Passively scan 2.4 GHz APs, display security, BSSID, channel and RSSI, and summarize channels. Keep loaded scan records when returning from subviews. Support cancellation, partial-result reporting and reconnecting to a saved network. Only attempt a connection after operator selection and with the required credentials.
- **Bluetooth LE.** Passively inspect advertisement details. Allow confirmed discovery and reads on the selected device when the module supports them. Validate current device identity using the live scan and clear transient read data when leaving the workflow.
- **Signal Tracker.** Track a selected Wi-Fi BSSID or BLE address over time, distinguish missed samples, show recent history and session statistics, and export CSV on request.
- **Network Tools.** Display IPv4, gateway and DNS after DHCP. Support gateway ping, a bounded range within the connected subnet, DNS A lookups, one TCP endpoint, HTTP and HTTPS checks, mDNS and saved server profiles. HTTPS must validate hostname and certificate before sending requests. The explicit POST screen previews the selected endpoint and requires confirmation.
- **Saved Data.** Retain credentials, profiles, log, favorites and settings on microSD across FAP updates. Scope Wi-Fi credentials to AP identity and document the storage format and its security implications. Use versioned records, CRC and recovery copies for supported stores, and confirm deletion actions.

## Validation and distribution

Host tests cover codec compatibility, storage recovery, scan lifecycle, radio availability, request dispatch, diagnostics and local socket fixtures. Integration checks verify the packaged image and SDK API compatibility. Bench acceptance covers both Flipper firmware targets and the exact ESP32 image, including repeated sessions, link interruption, power, radio and storage. Follow [release readiness](release-readiness.md) before stable publication.

Distribution includes standalone FAP/BIN files, a complete Freenove ZIP, checksums, and optional Web Serial installers. USB installation verifies the exact Flipper firmware/API or the supported ESP32 chip and memory profile. The ESP32 workflow requires explicit consent before a full erase. The English installation and wiring guides are the default public documentation.

## Release sequence

Foundation established UART and WBLP. Versions 0.2–0.4 added passive Wi-Fi/BLE, signal tracking and channel analysis. Versions 0.5–0.7 added network diagnostics, persistence, hardware and power controls. Versions 0.8–0.9 expanded GATT, HTTP/HTTPS, usability and release checks. The 1.0 gate is documented hardware acceptance and owner approval for the exact release candidate.

The [original development brief](https://github.com/WildBoar-Lab/WildBoar-Link/blob/062776f/docs/product-specification.md) remains in Git history for historical design and roadmap detail.
