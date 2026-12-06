# Hardware checklist

Run the same package on Official and Momentum. Record measurements in the [hardware acceptance record](hardware-acceptance-template.md) and identify every tested artifact by SHA-256.

## UART and power

1. Verify the [wiring](hardware/assembly.md) with power disconnected. For the first run use ESP32 USB and leave Flipper pin 1 disconnected.
2. Open Link and verify flash, PSRAM and uptime. Freenove N8R8 should report 8,388,608 bytes each for flash and PSRAM.
3. Ping from **Hardware → Flipper UART → OK**. Power-cycle ESP32 during an operation. Verify link loss, recovery, repeated launches and UART release at exit.
4. Check UART counters, reset cause, CRC/WBLP/RAM self-tests and the two-second Identify LED timer.
5. Test 5 V on battery power with a verified harness and meter before connecting ESP32. Verify enable, disable and automatic release when Link enabled it. Verify documented USB supply behavior separately.

For the standalone test, disconnect Flipper. Use a 3.3 V USB–UART adapter wired TX to GPIO21, RX to GPIO47, and common ground. Power ESP32 independently. Leave the adapter power lead disconnected.

```sh
python3 -m pip install -r tools/requirements.txt
python3 tools/link_uart.py PORT --samples 30 --self-test
python3 tools/link_uart.py PORT --cycles 20 --samples 3 --hardware
```

Save JSON. Compare median/max ping, uptime, reset cause, memory, UART errors and the HELLO counter. Check that the counter grows once per session and that CRC errors do not increase.

## Radio and connection

- **Wi-Fi.** Compare SSID/BSSID, channel, RSSI and advertised security against your open, WPA2, WPA3, mixed and hidden test APs. Test an empty scan, cancellation, repeated scanning, more than 24 results, navigation and channel summary.
- **Bluetooth LE.** Check name, address/type, RSSI, flags, company ID and service UUID on your beacon. Test unnamed devices, private address changes, switching Wi-Fi/BLE, aborting and module loss.
- **GATT.** Inspect services and characteristic UUID/properties on an authorized test device. Confirm a read and verify its hex value. Check the 22-byte display cap and error handling for a protected characteristic. Cancel and leave the screen to check cleanup.
- **Signal Tracker.** Track a Wi-Fi AP and BLE beacon. Check gaps, pause, interval, feedback and summary values. Export CSV and inspect it on microSD.
- **Join.** Verify open and protected networks, masked input, saved passwords, wrong password, cancellation, DHCP details and link loss. Reconnect after changing the password and after installing a new FAP. Verify Forget cancels safely and removes the stored password when confirmed.

## Network Tools

Use your own network and test endpoints. Run gateway ping with known reachability and verify reply counts and timing. Test DNS success, CNAME and no A record. Test TCP success, refusal and timeout. Check that cancellation or link loss closes pending checks.

- Verify HTTP HEAD and GET with a controlled path such as `/health`. Compare method, path, status, latency and Content-Length to server logs. Check no-length responses, redirects and the 96-byte plain-text preview limit.
- Check TLS with a valid hostname, a mismatched hostname, an invalid certificate and invalid Flipper time. Verify that a TLS failure prevents the application request.
- On an authorized HTTPS API, verify that cancelling POST sends zero requests, confirming sends exactly one to the selected path, and invalid TLS sends zero. Compare the fixed body to the preview.
- Check mDNS with approved local HTTP, HTTPS, IPP or SSH test services. Verify instance, IPv4 address and port, deduplication and cleanup.
- Check IP Range on a local block with known ICMP responders. Verify live results, cancellation, and bounds on a subnet smaller than /24.

## Persistence and release

Save and rerun profiles after changing a test DNS response. Verify journal filters, export, favorites, settings, Wi-Fi credentials and profiles after relaunch and FAP replacement. Test interrupted writes and recovery from one corrupt copy using a disposable microSD.

Before stable publication, repeat the checklist with the exact final artifacts on both supported Flipper firmware builds. Attach evidence for the ESP32 board, USB installation, radio, power, persistence and network workflows.
