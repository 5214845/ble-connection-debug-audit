# ETW Capture Addendum — TB_PORT5 Disconnect Session

## Provenance
Copied from `5214845/tbc`:
- `手动上传/蓝牙断连/TB_PORT5_disconnect.xml` (source Git blob SHA: `948b7f15753ffffa298b39ea6e27cbb8e21106d9`; 1,150,010 characters)
- `手动上传/蓝牙断连/TB_USB5_disconnect.xml` (source Git blob SHA: `88ec2f4e00da2a7c1118deeab63e992644580320`; 4,883 characters)

The XML event payloads and timestamps are retained. Only the `LogFileNameString` metadata value was reduced to the ETL filename to avoid publishing the user's local drive path. The original files in `tbc` were not changed. The corresponding binary ETL files are not included in this copy.

## Initial raw HCI observation — requires independent validation
In `TB_PORT5_disconnect.xml`, 995 ETW event records were parsed, including 733 events with BIP payloads. The byte sequence `05 04 00 01 0E 3E` appears 57 times in HCIRAW events, with `BIP_Type=2`, from `2026-12-23T11:54:55.029916000+07:59` through `2026-12-23T11:55:33.114982600+07:59`.

If this BIP payload is framed as a raw HCI event, it decodes as event code `0x05` (Disconnection Complete), parameter length `0x04`, status `0x00`, connection handle `0x0E01`, reason `0x3E`. HCI reason `0x3E` is commonly named “Connection Failed to be Established”. However, reviewers must independently validate the BIP framing, packet direction/semantics, and whether these repeated records are genuine HCI Disconnection Complete events before drawing conclusions. Do not equate this observation with the ESP32-side NimBLE `reason=520 / 0x208` records; they are not yet correlated by a shared clock or connection identity.

## Limits
- This is a Windows-side ETW export, not an ESP32 UART log.
- It does not by itself prove the cause of the separate long-running established-session disconnect symptom.
- `TB_USB5_disconnect.xml` is a short BTHUSB export; inspect it alongside the HCIRAW export but do not infer a BLE disconnect from USB-provider events alone.
- Preserve the source timestamp offset `+07:59`; do not silently normalize it.
