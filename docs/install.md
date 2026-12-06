# Install WildBoar Link

[Downloads and USB installers on WildBoar Hub](https://wildboar-lab.github.io/WildBoar-Hub/apps/wildboar-link#downloads)

## What you need

- Flipper Zero with a microSD card and a USB data cable.
- **Freenove FNK0085 ESP32-S3 N8R8**, with 8 MB flash and 8 MB PSRAM. The complete ZIP includes its firmware.
- Three jumper wires for UART, or four to power the ESP32 from Flipper.
- The separate **Espressif ESP32-S3-DevKitC-1 v1.0 N8** image is experimental and requires 8 MB flash with no PSRAM. Revision v1.1 uses a different GPIO for its RGB LED.

Other ESP32-S3 boards need a matching build profile. Check flash, PSRAM and pinout first. The supplied images target ESP32-S3.

## Install on Flipper Zero

In desktop Chrome or Edge, choose **Install via USB** on WildBoar Hub. Close qFlipper, exit Link on the Flipper and connect the device. The installer identifies its firmware and API and offers the matching FAP.

For manual installation, extract the ZIP and verify `SHA256SUMS` with `shasum -a 256 -c SHA256SUMS` on macOS or `sha256sum -c SHA256SUMS` on Linux. Use qFlipper to copy the matching FAP to `apps/Tools/wildboar_link.fap`. Official 1.5.1 uses API 88.2. Momentum mntm-012 uses API 87.1.

Keep `apps_data/wildboar_link` to preserve Wi-Fi credentials, logs and profiles during an update. To reset the app, close Link and rename the directory to `apps_data/wildboar_link.old`. The backup contains unencrypted Wi-Fi credentials.

## Clean ESP32 installation

Full erase removes the ESP32 firmware and everything stored in its SPI flash. Back up first if you need a rollback. Disconnect the 5 V lead between the boards before plugging the ESP32 into USB.

**From the browser.** In Chrome or Edge, choose **Flash ESP32 via USB** and confirm the exact board from its physical label. The installer checks for ESP32-S3, matching flash and built-in PSRAM, and a compatible security state. After confirmation it erases the entire flash, writes the image and verifies the result. USB identifies the chip and memory. Verify the carrier board, revision and pinout from its label and documentation.

**From ZIP or BIN.** Install esptool and substitute the real USB serial port for PORT. First check the chip, memory and security state. If the bootloader does not respond, hold BOOT, tap RESET/EN, release BOOT and retry.

```sh
python3 -m pip install esptool==4.9.0
python3 -m esptool --chip esp32s3 --port PORT flash_id
python3 -m esptool --chip esp32s3 --port PORT get_security_info
```

Proceed only after verifying ESP32-S3, 8 MB flash, a board and PSRAM configuration matching the image, and disabled Secure Boot, Secure Download and flash encryption. Use the following image for Freenove. For DevKitC-1 v1.0 N8, substitute its separate BIN. This command erases the entire flash and installs the image at address 0x0.

```sh
python3 -m esptool --chip esp32s3 --port PORT write_flash --erase-all 0x0 wildboar_link_esp32s3_full_flash.bin
```

## Assemble and test the module

1. With power disconnected, wire **Flipper 13 TX → ESP32 GPIO21 RX**, **Flipper 14 RX ← ESP32 GPIO47 TX**, and **Flipper 8 GND ↔ ESP32 GND**. UART uses 3.3 V logic, 115200, 8N1.
2. For the first test, power ESP32 over its own USB and leave the 5 V wire disconnected. Open **Apps → Tools → WildBoar Link** and check for an ESP32 connection on Home.
3. Open **Hardware → Flipper UART** and press OK to ping the module. Then scan Wi-Fi, select your network and press OK. After it receives an IP address, open **OK → Network Tools**.
4. To power ESP32 from Flipper, disconnect ESP32 USB and connect **Flipper pin 1 (+5 V) → the board's documented 5 V input**. On battery power, enable the output from **Home → Down: 5V**. With Flipper USB connected, pin 1 receives power directly from USB.

[Detailed wiring, supported boards and KiCad adapter files](https://github.com/WildBoar-Lab/WildBoar-Link/blob/main/docs/hardware/assembly.md)
