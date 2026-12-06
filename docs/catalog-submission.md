# Draft Flipper Apps Catalog submission

The app ID is `wildboar_link` in Tools. The native monochrome icon is 10 × 10 pixels. The listing must state that it requires an external ESP32-S3 module.

Catalog path `applications/Tools/wildboar_link/manifest.yml`.

```yaml
sourcecode:
  type: git
  location:
    origin: "https://github.com/WildBoar-Lab/WildBoar-Link"
    commit_sha: "<FULL_COMMIT_SHA>"
    subdir: flipper
short_description: Network diagnostics with ESP32-S3
description: >
  Requires a Freenove ESP32-S3 N8R8 running the matching WildBoar Link
  firmware. View nearby Wi-Fi security modes and BLE advertisements,
  diagnose your network, and inspect the module link from Flipper Zero.
changelog: >
  Added module diagnostics and expanded the network checks.
screenshots:
  - flipper/screenshots/hardware.png
```

Before submitting, confirm the license, set the exact source commit, capture the app on Flipper using qFlipper and validate the manifest with the catalog build tool. Use the final hardware acceptance record for the selected release.

[Manifest reference](https://github.com/flipperdevices/flipper-application-catalog/blob/main/documentation/Manifest.md) · [Contribution guide](https://github.com/flipperdevices/flipper-application-catalog/blob/main/documentation/Contributing.md)
