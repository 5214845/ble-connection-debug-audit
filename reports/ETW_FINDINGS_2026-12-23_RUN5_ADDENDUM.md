# ETW Capture Addendum — TB_PORT5 Disconnect Session

## Provenance
Copied from `5214845/tbc`:
- `手动上传/蓝牙断连/TB_PORT5_disconnect.xml` (source Git blob SHA: `948b7f15753ffffa298b39ea6e27cbb8e21106d9`; 1,150,010 characters)
- `手动上传/蓝牙断连/TB_USB5_disconnect.xml` (source Git blob SHA: `88ec2f4e00da2a7c1118deeab63e992644580320`; 4,883 characters)

The XML event payloads and timestamps are retained. Only the `LogFileNameString` metadata value was reduced to the ETL filename to avoid publishing the user's local drive path. The original files in `tbc` were not changed. The corresponding binary ETL files are not included in this copy.

## Independently re-parsed HCIRAW findings

The XML contains 995 ETW event records. The 57 disconnection packets are BTHPORT Event ID 402 on channel `Microsoft-Windows-BTH-HCI/HCIRAW`, with `BIP_Type=2`, `BIP_DataLen=6`, and exact `BIP_Data=0x050400010E3E`. Event ID 402 is the raw HCI packet event; BIP type 2 denotes an HCI event packet. The packet-type mapping is described in this [Windows HCI ETW capture reference](https://cfan.space/en/troubleshooting/249.html).

The packet bytes decode as:
- `05`: HCI Disconnection Complete event code
- `04`: parameter length
- `00`: status
- `01 0E`: connection handle `0x0E01` (little-endian)
- `3E`: reason `0x3E` (“Connection Failed to be Established / Synchronization Timeout”)

The same XML contains 57 BTHPORT Event ID 402 HCI event packets beginning `0x3E1F0A00010E000091D68D2F3728`. These decode as LE Meta Event (`0x3E`), subevent `0x0A` (LE Enhanced Connection Complete), status `0x00` (success), handle `0x0E01`, role `0x00` (central), peer-address type `0x00`, and raw peer-address bytes `91 D6 8D 2F 37 28`. The reported connection parameters are interval `0x000C` (15 ms), latency `0`, and supervision timeout `0x00C8` (2 seconds). The Bluetooth Core HCI specification defines status `0x00` as a successful connection and describes LE Enhanced Connection Complete as indicating that a new connection has been created: [Bluetooth Core HCI specification](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core-62/out/en/host-controller-interface/host-controller-interface-functional-specification.html).

The HCI command stream contains 57 command packets beginning `0x43201A`, opcode `0x2043` (LE Extended Create Connection), all targeting the same raw peer-address bytes `91 D6 8D 2F 37 28`. The first command occurs at `2026-12-23T11:54:55.223044500+07:59`; the last at `2026-12-23T11:55:33.435640900+07:59`. The repeated command payload is:

```
43 20 1A 00 00 00 91 D6 8D 2F 37 28 01
24 00 12 00 06 00 0C 00 00 00 C8 00 00 00 00 00
```

Decoded command parameters:
- Filter policy: `0x00`
- Own address type: `0x00`
- Peer address type: `0x00`
- Peer address bytes: `91 D6 8D 2F 37 28`
- Initiating PHYs: `0x01`
- Scan interval/window: `0x0024 / 0x0012` (22.5 ms / 11.25 ms)
- Requested connection interval min/max: `0x0006 / 0x000C` (7.5 ms / 15 ms)
- Peripheral latency: `0`
- Supervision timeout: `0x00C8` (2 seconds)
- Min/max connection event length: `0 / 0`

Chronological observations by same handle:
- 57 LE Extended Create Connection commands.
- 57 LE Enhanced Connection Complete events with success status and handle `0x0E01`.
- 57 Disconnection Complete events with status `0x00`, handle `0x0E01`, reason `0x3E`.
- One Disconnection Complete occurs before the first captured Connection Complete (likely the tail of a prior attempt, but that is not proven).
- 56 Connection Complete events are followed by a same-handle Disconnection Complete. Those observed lifetimes range from 76 ms to 91 ms, with median 82 ms.
- The final Connection Complete at `2026-12-23T11:55:33.614942000+07:59` has no later matching Disconnection Complete in this export.

This is stronger than the initial byte-sequence observation: PORT5 records a repeated, very short-lived connection/disconnection cycle on the Windows host side. It does **not** establish that this is the user's separate symptom of a session that runs for a while and then randomly disconnects. It may represent a different test state, repeated reconnection behavior, or a separate failure mode.

## TB_USB5 provider result

`TB_USB5_disconnect.xml` contains only three events: two ETW session/metadata records and one BTHUSB diagnostic event (Event ID 1) at `2026-12-23T11:54:55.950015600+07:59`. That diagnostic event reports USB vendor `0x8087`, device `0x0029`, and selective suspend enabled. It is controller capability/configuration information, not a suspend/resume transition, USB removal, controller reset, or proof that selective suspend caused the BLE connection churn.

## Protocol interpretation boundary

The Bluetooth Core specification defines reason `0x3E` as “Connection Failed to be Established / Synchronization Timeout”; its description concerns the Link Layer failing to establish a connection or synchronize within the relevant procedure. See the [Bluetooth SIG controller error code definition](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core_v7.0/out/en/architecture%2C-change-history%2C-and-conventions/controller-error-codes.html).

The capture's sequence is unusual: HCI reports a successful LE Enhanced Connection Complete (`status=0`) and then, about 76–91 ms later, reports Disconnection Complete with reason `0x3E`. The 15 ms negotiated interval means this occurs within roughly five or six connection intervals, far earlier than the 2-second supervision timeout. This does not prove which side initiated the failure or whether the controller is reporting an initial link-layer synchronization failure after assigning a handle. It does show that the observed cycle is not the same shape as an established session that runs for minutes and later times out.

## What remains to be independently assessed

1. Verify the BIP type mapping and HCI event/command decoding against authoritative provider/schema and Bluetooth Core Specification references.
2. Reproduce the 57 + 57 + 57 counts from the XML and provide exact event indices, timestamps, packet bytes, and a same-handle chronological pairing table.
3. Explain the first unpaired Disconnection Complete and the final Connection Complete without a later disconnect.
4. Explain the apparent contradiction between successful LE Enhanced Connection Complete (status `0x00`) and a Disconnection Complete about 76–91 ms later with reason `0x3E`. Is this a legitimate controller/peer sequence, a Windows stack/controller issue, or a capture/interpretation issue?
5. Determine whether raw peer-address bytes `91 D6 8D 2F 37 28` identify the Navio device under test. Do not infer identity from the filename, product advertisement alone, or connection handle.
6. Determine whether this rapid connection churn belongs to the same test and symptom as the reported desktop connection that remains active for a while before randomly disconnecting.
7. Explain whether the USB5 BTHUSB diagnostic event has any relevance beyond reporting adapter configuration; do not mistake selective-suspend enabled state for an actual suspend event.
8. Keep this Windows reason `0x3E` separate from ESP32-side NimBLE `reason=520 / 0x208` (HCI `0x08`). No shared clock or proven connection identity links them.

## Limits

- This is a Windows-side ETW export, not an ESP32 UART log.
- It records a rapid repeated connect/disconnect sequence; it does not by itself prove the cause of the separate long-running established-session disconnect symptom.
- `TB_USB5_disconnect.xml` is a short BTHUSB export with one controller-information event; it does not establish a USB reset or BLE disconnect cause.
- Preserve the source timestamp offset `+07:59`; do not silently normalize it.
