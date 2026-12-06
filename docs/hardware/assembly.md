# Build a WildBoar Link module

Start with a Flipper Zero, a **Freenove FNK0085 ESP32-S3 WROOM N8R8**, three jumper wires and an ESP32 USB data cable. For a permanent adapter, use the KiCad files below. The PCB and enclosure are prototype designs.

![Prototype wiring and enclosure concepts](../images/link-adapter-stages.png)

## Three wires with separate USB power

Disconnect power before wiring. Use **3.3 V UART**, 115200 baud, 8N1, without RTS/CTS.

- **Flipper pin 13 TX (PB6) → ESP32 GPIO21 RX**
- **Flipper pin 14 RX (PB7) ← ESP32 GPIO47 TX**
- **Flipper pin 8 GND ↔ ESP32 GND**

Leave Flipper pins 1 and 9 disconnected when ESP32 has its own USB power. Use the numbered GPIO21 and GPIO47 pins. The U0TX and U0RX labels refer to another UART. Check the actual board revision and verify the harness with a continuity meter. [Flipper GPIO](https://docs.flipper.net/zero/gpio-and-modules) · [Freenove pinout](https://github.com/Freenove/Freenove_ESP32_S3_WROOM_Board/blob/main/ESP32S3_Pinout.png)

Flash ESP32 and install the appropriate FAP following the [installation guide](../install.md). Connect ESP32 USB power, open Link and wait for **ESP32-S3 connected**. Select **Hardware → Flipper UART** and press OK. If it times out, check power, common ground and the crossed UART lines. GPIO48 drives the Freenove RGB LED for Identify and needs no Flipper connection.

## Four wires with power from Flipper

With both devices unpowered, add **Flipper pin 1 (+5 V) → the ESP32 board's documented 5 V input**. Verify the input designation on the board schematic. Use a separate USB supply if the 5 V pin cannot be identified. The data wires still use 3.3 V logic.

![Four-wire diagram with Flipper power and JP1](../images/link-power-wiring.png)

Unplug all ESP32 USB connections before closing JP1 or connecting the 5 V wire. Check continuity, voltage and polarity on the harness before attaching ESP32. When Flipper runs on battery, use **Home → Down: 5V → OK**. When Flipper runs on USB, USB supplies pin 1 directly. Open JP1 or disconnect the 5 V wire before programming ESP32 over USB. JP1 is a manual disconnect. [Flipper pin 1 power](https://docs.flipper.net/zero/gpio-and-modules#5-v-power-pin-1) · [Freenove board documentation](https://docs.freenove.com/projects/fnk0085/en/latest/fnk0085/codes/C/Preface.html)

## Board profiles

- **Freenove FNK0085 N8R8.** Main release target with 8 MB flash and 8 MB PSRAM. UART RX GPIO21, TX GPIO47, RGB LED GPIO48.
- **Espressif ESP32-S3-DevKitC-1 v1.0 N8.** Experimental target with 8 MB flash and no PSRAM. Use the same UART pins after checking the revision. The onboard RGB LED uses GPIO48 on v1.0 and GPIO38 on v1.1. The supplied image targets v1.0. [DevKitC-1 pinout](https://docs.espressif.com/projects/esp-idf/en/v4.4.3/esp32s3/hw-reference/esp32s3/user-guide-devkitc-1.html) · [Espressif board revisions](https://docs.espressif.com/projects/esp-faq/en/latest/hardware-related/development-board.html)

For a different ESP32-S3, identify the carrier and module, flash and PSRAM sizes, and available pins. Add a separate PlatformIO environment and verify its flash/PSRAM modes and partition table. Set `LinkUartRx`, `LinkUartTx` and the board LED configuration in `firmware/include/link_board.h`. Leave flash, PSRAM, USB and boot-strapping pins available for their hardware functions. Build, verify UART and self-test, then try Wi-Fi and BLE. ESP32, ESP32-C3 and ESP32-S2 need separate ports. ESP32-S2 does not provide BLE. [Espressif hardware guidelines](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/schematic-checklist.html)

```sh
pio run -d firmware -e freenove-n8r8
pio run -d firmware -e s3-devkitc1-n8
```

## Adapter and enclosure files

- [Revision A KiCad board](wildboar-link-uart-adapter-rev-a.kicad_pcb) is a 36 × 24 mm passive UART adapter. Fit two 1 × 3, 2.54 mm headers. Positions 1–3 are GND, Flipper TX / ESP RX, and Flipper RX / ESP TX. Power ESP32 separately.
- [Revision B KiCad board](wildboar-link-uart-adapter-rev-b.kicad_pcb) uses two 1 × 4, 2.54 mm headers and adds a +5 V path through JP1 on position 4. Use a removable jumper.

Use labeled harnesses, insulated mounting points and an antenna keep-out area according to the board documentation. Leave access to USB, BOOT and RESET. Run KiCad DRC, check footprints against physical parts and bench-test the prototype before ordering PCB fabrication. The enclosure illustration is a concept. Production Gerbers and STL files are outside this release.
