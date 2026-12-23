# ETW Capture Addendum — TB_PORT5 Disconnect Session

## Provenance
Copied from `5214845/tbc`:
- `手动上传/蓝牙断连/TB_PORT5_disconnect.xml` (source Git blob SHA: `948b7f15753ffffa298b39ea6e27cbb8e21106d9`; 1,150,010 characters)
- `手动上传/蓝牙断连/TB_USB5_disconnect.xml` (source Git blob SHA: `88ec2f4e00da2a7c1118deeab63e992644580320`; 4,883 characters)

The XML event payloads and timestamps are retained. Only the `LogFileNameString` metadata value was reduced to the ETL filename to avoid publishing the user's local drive path. The original files in `tbc` were not changed. The corresponding binary ETL files are not included in this copy.

## Independently re-parsed HCIRAW findings

The XML contains 995 ETW event records. The 57 candidate disconnection packets are not arbitrary text matches: each is a BTHPORT Event ID 402 on channel `Microsoft-Windows-BTH-HCI/HCIRAW`, with `BIP_Type=2`, `BIP_DataLen=6`, and exact `BIP_Data=0x050400010E3E`. Event ID 402 is the raw HCI packet event; BIP type 2 denotes an HCI event packet (the packet-type mapping is also described in the cited Windows HCI ETW capture reference).

The packet bytes decode as:
- `05`: HCI Disconnection Complete event code
- `04`: parameter length
- `00`: status
- `01 0E`: connection handle `0x0E01` (little-endian)
- `3E`: reason `0x3E` (“Connection Failed to be Established”)

Crucially, the same XML contains 57 BTHPORT Event ID 402 HCI event packets beginning `0x3E1F0A00010E000091D68D2F3728`. These decode as LE Meta Event (`0x3E`), subevent `0x0A` (LE Enhanced Connection Complete), status `0x00` (success), handle `0x0E01`, role `0x00` (central), peer address type `0x00`, and raw peer-address bytes `91 D6 8D 2F 37 28`. The reported connection parameters in the event are interval `0x000C` (15 ms), latency `0`, and supervision timeout `0x00C8` (2 seconds).

The HCI command stream also contains repeated Event ID 402 command packets beginning `0x43201A`, i.e. LE Extended Create Connection command opcode `0x2043`. The command's peer-address bytes match the LE Enhanced Connection Complete event's raw peer-address bytes `91 D6 8D 2F 37 28`.

Chronological pairing by same handle:
- 57 LE Enhanced Connection Complete events with success status and handle `0x0E01`.
- 57 Disconnection Complete events with status `0x00`, handle `0x0E01`, reason `0x3E`.
- One Disconnection Complete occurs before the first captured Connection Complete (likely the tail of a prior attempt, but that is not proven).
- 56 Connection Complete events are followed by a same-handle Disconnection Complete. Those observed lifetimes range from 76 ms to 91 ms, with median 82 ms.
- The final Connection Complete at `2026-12-23T11:55:33.614942000+07:59` has no later matching Disconnection Complete in this export.

This is stronger than the initial byte-sequence observation: PORT5 records a repeated, very short-lived connection/disconnection cycle on the Windows host side. It does **not** establish that this is the user's separate symptom of a session that runs for a while and then randomly disconnects. It may represent a different test state, repeated reconnection behavior, or a separate failure mode. The reason value `0x3E` is semantically unusual after a successful LE Enhanced Connection Complete; reviewers must explain this protocol sequence rather than simply label it “connection establishment failed”.

## What remains to be independently assessed

1. Verify the BIP type mapping and HCI event/command decoding against authoritative provider/schema or Bluetooth Core Specification references.
2. Confirm the one-to-one chronological pairing using exact event indices, timestamps, and connection handle. Explain the first unpaired disconnection and final unpaired connection.
3. Explain why a successful LE Enhanced Connection Complete is followed roughly 76–91 ms later by Disconnection Complete reason `0x3E`. Determine whether the controller, peer, Windows stack, or a provider/driver quirk could produce this sequence.
4. Decode the repeated LE Extended Create Connection command parameters, and assess the significance of the requested peer address and connection parameters.
5. Determine whether the peer represented by raw address bytes `91 D6 8D 2F 37 28` is the Navio device under test, another device, or cannot be identified from this export.
6. Determine whether this rapid connection churn is related to the reported long-running desktop disconnect symptom. Do not assume that it is.
7. Keep this Windows reason `0x3E` separate from ESP32-side NimBLE `reason=520 / 0x208` (HCI `0x08`). No shared clock or proven connection identity links them.

## Initial observation (superseded by the more complete parse above)

A preliminary parse found 733 BIP payloads and 57 occurrences of `05 04 00 01 0E 3E` between source timestamps `2026-12-23T11:54:55.029916000+07:59` and `2026-12-23T11:55:33.114982600+07:59`. The packet interpretation was initially marked provisional pending validation. The subsequent event-level parse confirmed the HCI packet framing and exposed the matching connection-complete sequence described above.

## Limits

- This is a Windows-side ETW export, not an ESP32 UART log.
- It records a rapid repeated connect/disconnect sequence; it does not by itself prove the cause of the separate long-running established-session disconnect symptom.
- `TB_USB5_disconnect.xml` is a short BTHUSB export; inspect it alongside the HCIRAW export but do not infer a BLE disconnect from USB-provider events alone.
- Preserve the source timestamp offset `+07:59`; do not silently normalize it.
