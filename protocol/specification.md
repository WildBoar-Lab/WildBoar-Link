# WBLP 1

UART 115200 8N1. Every frame begins and ends with `7e`. Inside a frame,
encode `7e` as `7d 5e` and `7d` as `7d 5d`. A delimiter also resets
synchronization after a truncated or oversized frame.

Before escaping, the body contains magic `57 42`, version (1 byte),
type (1), flags (1, zero), sequence (2), payload length (2, max 512),
payload and CRC (2). All multibyte fields are little endian.
CRC-16/CCITT-FALSE covers magic through the end of the payload. Polynomial
`1021`, initial value `ffff`, no reflection or final XOR.

| Request | Reply | Reply payload |
| --- | --- | --- |
| 1 HELLO | 2 HELLO_ACK | Empty |
| 3 PING | 4 PONG | Empty |
| 5 GET_INFO | 6 INFO | Four uint32 fields (flash bytes, PSRAM bytes, free heap bytes, uptime seconds) |
| 7 SHUTDOWN | 8 BYE | Empty |

Requests have empty payloads. Responses echo the request sequence. HELLO
starts or renews the session. A valid request refreshes its four-second
idle timeout. SHUTDOWN ends the session. Invalid frames and unsupported
requests receive no reply in the current implementation.

## Optional Wi-Fi capability

`GET_CAPS` (9) has an empty payload. `CAPS` (10) returns one byte. Bit 0
signals the scan capability. A timeout on this command can be treated as
an empty capability set for older firmware.

| Request | Reply | Request payload |
| --- | --- | --- |
| 0x20 WIFI_START | 0x24 WIFI_STATE | Empty |
| 0x21 WIFI_STATUS | 0x24 WIFI_STATE | Empty |
| 0x22 WIFI_ITEM | 0x25 WIFI_RECORD, or WIFI_STATE if unavailable | Index (1 byte) |
| 0x23 WIFI_STOP | 0x24 WIFI_STATE | Empty |

WIFI_STATE carries a state byte followed by the count of available records.
States are idle (0), running (1), ready (2), failed (3).
Only ready responses can carry a nonzero count, capped at 24.
Starting during a scan leaves the current scan running. Stop clears results.
Session expiry, HELLO and SHUTDOWN also stop and clear a scan.

WIFI_RECORD carries index (1), BSSID (6), RSSI as signed dBm (1), channel
(1), authentication enum (1), SSID byte length (1) and a 32-byte padded SSID.
A zero SSID length is displayed as hidden. The enum in `shared/wblp_wifi.h`
is independent of the Arduino/ESP-IDF enum.

## Optional Bluetooth LE capability

CAPS bit 1 enables Bluetooth LE scanning. Commands 0x30 through 0x33
start, poll, read an indexed record and stop a scan, respectively.
0x34 BLE_STATE reuses the two-byte scan-state payload. 0x35 BLE_RECORD
carries index (1), address (6), address type (1), signed RSSI (1),
advertising byte length (1) and up to 31 bytes of legacy advertising data
padded to 31 bytes. At most 24 records are retained per scan.
Starting one radio stops the other first. If its driver remains active,
the new scan returns failed. Stopping, switching radios or ending the
session clears the corresponding results.

### Full Wi-Fi scan results

CAPS bit 2 signals the optional full-result format. Existing Wi-Fi
START/STOP and the legacy 24-entry mode remain available to older clients.
FULL_STATUS (0x28) returns FULL_STATE (0x2a) with scan state (1),
retained result count (2) and total detected count (2), little endian.
Only READY can report nonzero counts. Retained is never greater than detected.
FULL_ITEM (0x29) accepts a little-endian 16-bit index. FULL_RECORD (0x2b)
has the legacy record layout with the high byte of the index appended.
An unavailable item returns FULL_STATE. No credentials are used in scanning.

## Network Lab

CAPS bit 3 enables the initial Network Lab commands. NET_CONNECT (0x40)
carries BSSID (6), the advertised authentication type (1), SSID byte length
(1), passphrase byte length (1), SSID bytes and passphrase bytes. Open
networks require an empty passphrase. WPA2/WPA3 Personal use 8–63 printable
ASCII bytes. The command targets a single BSSID and the passphrase is
transmitted over the physical UART. NET_STATUS (0x41) and NET_DISCONNECT
(0x42) have no payload.

All three commands return NET_STATE (0x43): status (1), IPv4 address (4),
gateway (4) and primary DNS (4), using network byte order for addresses.
Connected (2) requires an IPv4 address, while the other states carry
zero addresses. The other status values are idle (0), connecting (1),
failed (3), invalid request (4), radio busy (5) and link lost (6).

A station association requires an active WBLP session and excludes
Wi-Fi and BLE scans. Disconnect, HELLO, SHUTDOWN or expiry ends the
association. Credential buffers are cleared after transmission and parsing,
while the Wi-Fi driver retains association configuration in RAM.

### Gateway ping and DNS

CAPS bit 4 adds NET_PING_GATEWAY (0x44), NET_DNS_LOOKUP (0x45),
NET_DIAG_STATUS (0x46) and NET_DIAG_CANCEL (0x47). Only NET_DNS_LOOKUP
has a payload: the ASCII hostname, 1–63 bytes, without a terminator.
PING targets the current local IPv4 gateway, and DNS targets the
station's configured primary IPv4 resolver.

NET_DIAG_RESULT (0x48) has kind (0 idle, 1 ping, 2 DNS), status
(0 idle, 1 running, 2 OK, 3 timeout, 4 no A, 5 failure, 6 unavailable),
ping sent (1), ping replies (1), average response milliseconds (2,
little endian), and returned IPv4 bytes (4). Checks are mutually exclusive
and run only while the station and the UART session are active.

### TCP connectivity check

CAPS bit 5 adds NET_TCP_CHECK (0x49). It takes one IPv4 address (4 bytes
in network order) and a single port (2 bytes, little endian). The ESP32
attempts one connection while the network session is active. It closes
the socket on completion, cancellation or expiry.

NET_DIAG_RESULT for kind 3 reuses bytes 2–3 for the port, bytes 4–5 for
elapsed milliseconds, and bytes 6–9 for the IPv4 address. Status 7 is
connection refused and status 8 is unreachable. Other applicable
statuses and start, poll and cancel behavior match the diagnostics
described above.

### HTTP HEAD

CAPS bit 6 adds NET_HTTP_HEAD (0x4a). Its payload is the existing TCP
endpoint (6 bytes) followed by an optional ASCII DNS name for Host (1–63 bytes).
It sends HEAD for the root path over HTTP/1.1. The ESP32 returns the first
final status, including redirects, and closes the connection.

NET_DIAG_RESULT for kind 4 is 12 bytes. Fields through byte 9 match the
TCP diagnostic result. Bytes 10–11 contain the little-endian HTTP status.
The status field is zero on transport or parser failure. HTTPS is
outside this command.

### HTTPS HEAD

CAPS bit 7 adds NET_HTTPS_HEAD (0x4b). The request carries a TCP endpoint
(6), a Unix timestamp in seconds from the Flipper RTC (4, little endian),
and the ASCII DNS name (1–63). The endpoint is the routed IPv4; the DNS
name is used for SNI, certificate identity, and the HTTP Host header.

NET_DIAG_RESULT kind 5 reuses the 12-byte HTTP diagnostic layout.
Status 9 is TLS failure, 10 certificate rejection, and 11 invalid clock.
The HTTPS transport verifies the chain and hostname and checks the dates
of the received peer certificates before sending HEAD. HTTP is a separate
command; HTTPS failure does not downgrade the transport.

### Local mDNS services

GET_EXTRA_CAPS (11) replies with EXTRA_CAPS (12) and one byte of optional
capabilities. Bit 0 indicates mDNS support. The original CAPS layout
remains unchanged.

MDNS_START (0x50) accepts one service index: HTTP 0, HTTPS 1, IPP 2, SSH 3.
MDNS_STATUS (0x51) and MDNS_STOP (0x53) have empty requests. MDNS_ITEM
(0x52) accepts a zero-based record index. MDNS_STATE (0x54) carries
state, service index and result count (0–16). MDNS_RECORD (0x55) carries
index, service index, port (2 LE, zero if absent), IPv4 (4, zeros if
absent), then two 40-byte NUL-terminated fields for instance and host.

### Module diagnostics

EXTRA_CAPS bit 1 advertises HW_STATUS (0x60) and HW_TEST (0x62).
Both requests carry zero payload bytes and require an active session.

HW_STATUS_RESULT (0x61) has 48 bytes. Offsets 0–3 contain uptime in
seconds. Byte 4 gives the reset reason (0 unknown, 1 power on, 2
external, 3 software, 4 panic, 5 interrupt watchdog, 6 task watchdog,
7 other watchdog, 8 sleep, 9 brownout, 10 SDIO). Bytes 5–7 contain
firmware major, minor and patch. Byte 8 contains activity flags
(Wi-Fi 1, BLE 2, network 4), and bytes 9–11 are reserved and set to zero.

Nine little-endian 32-bit values follow, in order: free heap,
minimum free heap, free PSRAM, UART RX bytes, UART TX bytes, decoded
RX frames, rejected CRCs, expired sessions and accepted HELLO count.

HW_TEST_RESULT (0x63) carries a mask of executed tests, then a mask
of passing tests. Bits 0–2 correspond to the CRC reference vector,
an escaped WBLP frame roundtrip and a 256-byte RAM pattern. The
self-test uses local memory and leaves the radio state unchanged.

### Identify LED

EXTRA_CAPS bit 3 advertises HW_IDENTIFY (0x64). The empty request turns
the board LED blue for two seconds and gets an empty HW_IDENTIFY_ACK (0x65).
A new identify request restarts the timer. A new UART session or shutdown
clears the output. The acknowledgment confirms receipt of the request.

### HTTP and HTTPS GET

EXTRA_CAPS bit 2 advertises NET_HTTP_GET (0x4c) and NET_HTTPS_GET (0x4d).
These use the same payloads, result kinds, and transport verification as the
corresponding HEAD commands. The request is GET / and the result is the
first final HTTP status. The client closes the connection after that status.

### BLE GATT service discovery

EXTRA_CAPS bit 4 advertises BLE GATT support. GATT_START (0x36) takes
one index from the latest BLE scan. It connects to a connectable device
selected by the operator and enumerates its services. GATT_STATUS
(0x37) and GATT_STOP (0x39) have empty requests. GATT_ITEM (0x38)
takes one service index. GATT_STATE (0x3a) carries state, count (0–24),
and a truncation flag. GATT_RECORD (0x3b) carries index, UUID size
(2, 4 or 16), a 16-byte little-endian UUID field with zero padding,
and a primary-service flag. The module closes the BLE connection
when discovery ends and clears it if UART expires.

### BLE GATT characteristic metadata

EXTRA_CAPS bit 5 advertises characteristic listings. CHAR_STATUS (0x3c)
takes a service index. CHAR_ITEM (0x3d) takes a service index followed by
a characteristic index. CHAR_STATE (0x3e) contains the service index, state,
count (0–12), and truncation flag. CHAR_RECORD (0x3f) contains the service
index, characteristic index, UUID width (2, 4, or 16), GATT properties,
and a 16-byte little-endian UUID field padded with zeros. Results are
cached from the authorized discovery session.

### Custom HTTP request path

EXTRA_CAPS bit 6 advertises custom paths on the HTTP and HTTPS HEAD/GET
commands. Append a NUL separator and 1–63 bytes of origin-form path after
the optional hostname. The host may be empty for HTTP. Some ASCII query
characters are accepted. Paths with an authority, whitespace, controls,
fragments, or percent escapes are rejected. The original payload without
a separator still targets the root path.

### HTTP response length

NET_HTTP_LENGTH (0x6a) requests the declared Content-Length from the
last completed web check. NET_HTTP_LENGTH_RESULT (0x6b) returns a
presence flag and a four-byte little-endian unsigned length. The flag
is zero for unknown or invalid length, including responses with
Transfer-Encoding. The original diagnostic result is unchanged.

### One-shot BLE GATT read

EXTRA_CAPS bit 7 advertises a one-shot read from the selected device's
authorized GATT discovery. BLE_READ_START (0x66) takes a service index
and a characteristic index. BLE_READ_STATUS (0x67) and BLE_READ_STOP
(0x68) have empty requests. BLE_READ_RESULT (0x69) carries the state,
value length (0–22), and, on success, that many bytes. The module
revalidates the selected service and characteristic after reconnecting.
Access that requires pairing and responses over 22 bytes fail.

### Local IPv4 ping range

RANGE_START (0x70) carries one block index (0–7) in the current station's
last octet. Each block spans 32 addresses. RANGE_STATUS (0x71) and
RANGE_STOP (0x72) have empty payloads. RANGE_RESULT (0x73) has ten bytes:
state (idle, running, ready, failed), positions processed (0–32),
the first IPv4 address, and a little-endian 32-bit response bitmap.
Each bit describes the corresponding position. The module checks only
host addresses inside the active station subnet and skips its own IPv4.

### Explicit HTTPS POST

NET_HTTPS_POST (0x74) uses the HTTPS request layout and requires an
explicit origin-form path after the NUL separator. Queries are rejected.
The module sends one text/plain POST with the fixed body
wildboar-link-check after normal TLS certificate verification. Results
use the HTTPS diagnostic result layout. The module does not follow
redirect responses.
