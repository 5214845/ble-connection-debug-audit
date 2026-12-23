# Windows BLE ETW Evidence Review — 2026-12-23

## Scope and provenance

This report summarizes the Windows ETW XML exports collected while testing the Run 4 ESP32-S3 firmware. The firmware provenance is recorded in the repository README:

- Source commit: `4dde81464bd1420d0f53422a81b806494fc5b04`
- Actions run: `51058301993`
- Artifact ID: `17547675588`
- Firmware SHA-256: `0e711b3664fadf7013e12d221be3a4d3215dca90951cc7c0745b80bee9f648b3`

The XML files are exports of ETW sessions originally stored as ETL. The original ETL binaries are not included in this evidence directory. The exported XML `LogFileNameString` field has been reduced to the capture filename; event payloads and event timestamps were otherwise retained.

## Evidence files

All files are under `evidence/windows-etw/`.

- First capture set: `TB_PORT.xml`, `TB_USB.xml`, `TB_MINI.xml`
- First full exports: `TB_PORT_full.xml`, `TB_USB_full.xml`, `TB_MINI_full.xml`
- Second capture set: `TB_PORT2.xml`, `TB_USB2.xml`, `TB_MINI2.xml`, `TB_LE2.xml`, `TB_POLICY2.xml`
- Later unsuccessful capture: `TB_PORT3_disconnect.xml`

## Findings supported by the exports

### TB_PORT2

- Contains 126 events, including Microsoft-Windows-BTH-BTHPORT HCI/HCIRAW and L2CAP-related activity.
- Captures a host-to-device L2CAP payload containing the application request:
  `55 00 07 88 94 00 1A FE`.
- Captures a device response whose 26-byte application payload is:
  `07 CA 31 78 1B B2 B5 DB 1D D5 6C 07 F0 00 00 00 00 00 00 01 00 03 02 04 00 00`.
- The response matches the known 26-byte response recorded in the firmware/protocol notes (SHA-256: `db620ac6dd50defcee956d0d46513e8a515584d0d536378f54dc9902d54e8bc4`).
- Further ACL/L2CAP activity appears later, using connection handle `0xE01`.
- The export does not currently establish a clear HCI Disconnection Complete event or a disconnect reason code.

### Other providers in the second capture

- `TB_USB2.xml`: BTHUSB events were captured, but no event currently establishes a BLE link disconnect or failure.
- `TB_MINI2.xml` and `TB_LE2.xml`: no useful disconnect/error sequence was captured.
- `TB_POLICY2.xml`: contains Bluetooth-Policy ID 4 policy-state events; these must not be treated as proof of a BLE link disconnect.
- `TB_PORT3_disconnect.xml`: contains only two trace/session metadata events, not a usable BLE protocol sequence. The user reported that the audible device-removal/reconnect sounds occurred after that capture had been stopped.

## Interpretation boundaries

- `EventsLost=0` and `BuffersLost=0` mean ETW did not report lost buffers/events for that session; they do not prove that the selected provider/keyword combination emitted every relevant controller or link event.
- A captured GATT/L2CAP request and response proves that BLE data exchange occurred during that capture. It does not identify why a later disconnect occurred.
- The current evidence does not distinguish peripheral-initiated disconnect, host-initiated disconnect, supervision timeout, RF degradation, or a Windows adapter/driver event.
- ETW timestamps in these exports carry a `+07:59` offset. Do not silently normalize them to the user's local timezone; preserve source timestamps when correlating captures.
- HCI Disconnection Complete should be sought in HCIRAW/BIP payloads as well as rendered event names. A candidate raw HCI event has event code `0x05`, parameter length `0x04`, followed by status, connection handle, and reason. Validate packet framing and direction before interpreting it.

## Related firmware/source evidence

- `source/run4/BleTransport.cpp`
- `source/shared/BleTransport.h`
- `source/shared/TourBoxBleCompat.cpp`
- `source/shared/TourBoxBleCompat.h`
- `source/shared/platformio.ini`
- `source/shared/tourbox_cdc_handshake_test.cpp`

The exact Run 4 source commit is the authority for source interpretation. Do not infer behavior from a different branch or later working tree.
