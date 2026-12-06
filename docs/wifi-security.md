# Read Wi-Fi security information

Open **Wi-Fi Networks**, start a passive scan and choose an access point. Link displays its SSID, BSSID, channel, RSSI and advertised security mode. Hidden access points can appear with a BSSID and a security label even when they do not advertise a network name.

Use **Right → Wi-Fi channels** to group results by channel. With full scan support, ESP32 can return more than 24 records. If memory is limited, **Wi-Fi (partial)** indicates that only part of the scan was retained. **APs X/Y seen** distinguishes retained entries from detections. Results are limited by radio visibility and the ESP32-S3's 2.4 GHz band.

Link supports open networks, WPA2/WPA3 Personal and mixed WPA/WPA2 Personal through WPA2. Joining a protected network requires its password. Scan results report what the access point advertises. Verify router configuration, software updates and guest isolation through your router's administration interface.
