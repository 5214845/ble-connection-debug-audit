# Independent Audit Addendum — Windows ETW, Run 4/5 Disconnects, and PORT5 Raw HCI Candidate

This task supplements `INDEPENDENT_AUDIT_TASK.md` and the earlier Windows ETW addendum. The objective is to independently audit the Windows-side evidence without conflating the separate ESP32-side NimBLE reason=520 (HCI 0x08) records.

## Read first

1. `README.md` for firmware provenance and repository contents.
2. `reports/ETW_FINDINGS_2026-12-23.md` for the earlier ETW capture summary.
3. `reports/ETW_FINDINGS_2026-12-23_RUN5_ADDENDUM.md` for provenance and the provisional PORT5 observation.
4. `evidence/windows-etw/TB_PORT5_disconnect.xml` — later HCIRAW/BIP export copied from `5214845/tbc/手动上传/蓝牙断连/`.
5. `evidence/windows-etw/TB_USB5_disconnect.xml` — corresponding BTHUSB export.
6. All earlier XML exports under `evidence/windows-etw/`, especially `TB_PORT2.xml` and `TB_PORT2` related captures.
7. Run 4/Run 5 and shared source snapshots under `source/`.

## New PORT5 observation — candidate only, not a conclusion

A preliminary parse of `TB_PORT5_disconnect.xml` found 995 ETW event records, 733 with BIP payloads, and 57 occurrences of byte sequence:

```
05 04 00 01 0E 3E
```

The records are marked `BIP_Type=2` and occur across source timestamps `2026-12-23T11:54:55.029916000+07:59` through `2026-12-23T11:55:33.114982600+07:59`.

If, and only if, this payload is correctly framed as a raw HCI event, the bytes decode as:
- Event code `0x05`: Disconnection Complete
- Parameter length `0x04`
- Status `0x00`
- Connection handle `0x0E01`
- Reason `0x3E`: Connection Failed to be Established

Reviewers must independently validate BIP framing, event boundaries, direction, whether BIP_Type=2 represents host-to-controller or controller-to-host in this provider, and whether the 57 repeats are genuine distinct HCI events, duplicated/replayed records, or another representation. Do not assume the preliminary decoding is correct.

## Questions

1. Independently parse the PORT5 HCIRAW/BIP payloads from raw XML fields. Show exact XML event IDs, timestamps, BIP metadata, payload offsets, and byte boundaries for every claimed HCI event.
2. Validate whether `05 04 00 01 0E 3E` is truly an HCI Disconnection Complete event. Establish direction and semantics from provider schema, BIP framing, adjacent events, and any corroborating records. Explain the significance of 57 repetitions.
3. If confirmed, interpret handle `0x0E01`, status `0x00`, and reason `0x3E` precisely. Does the event indicate a failed connection establishment, a disconnect of an established link, a retry loop, or something else in this trace context? Separate HCI specification semantics from provider-specific capture semantics.
4. Determine whether PORT5 belongs to the same device/session/connection as the Run 4/Run 5 long-running desktop disconnect symptom. Do not infer this from the filename or handle alone.
5. Compare PORT5 with `TB_PORT2.xml` and the other captures. Is there any common connection handle, address, direction, event sequence, or timestamp relationship?
6. Review `TB_USB5_disconnect.xml` in context. Do not treat BTHUSB events alone as proof of a BLE link disconnect.
7. Keep the Windows candidate reason `0x3E` strictly separate from ESP32-side NimBLE `reason=520 / 0x208` (HCI `0x08`, Connection Timeout). No shared clock or connection identity has yet been established. State exactly what evidence would be needed to correlate them.
8. Reassess the earlier hypotheses: peripheral-initiated disconnect, host-initiated disconnect, supervision timeout, RF loss, Windows adapter/driver reset, security/bond rejection, and advertising recovery failure.
9. Review Run 4/Run 5 source paths only as needed to connect confirmed capture facts to code. Do not use source code to retroactively assign meaning to an ambiguous packet.
10. Specify the smallest next synchronized capture that can distinguish host disconnect, peripheral disconnect, supervision timeout, and Windows controller/driver reset. Include a shared timebase and connection identity strategy.

## Required output

- Findings tagged **source fact**, **capture fact**, **protocol fact**, **hypothesis**, or **unknown**.
- Exact paths, XML event IDs, timestamps, raw payload offsets, and byte strings for packet-level claims.
- A packet-decoding table showing each field and the evidence for its interpretation.
- A hypothesis matrix with supporting evidence, contrary evidence, missing evidence, and the next discriminating observation.
- The three highest-value next evidence actions.
- A clear statement of whether PORT5 materially advances the long-running disconnect diagnosis, or only documents unrelated connection-establishment failures.

## Constraints

- Do not modify source, build, flash, or recommend speculative BLE parameter changes.
- Do not claim that the ESP32 initiated a disconnect unless the capture or firmware-side evidence supports that conclusion.
- Do not equate HCI reason `0x3E` with HCI reason `0x08` or NimBLE `reason=520`.
- Do not infer a long-running established-session disconnect from reason `0x3E` without session correlation.
- Do not treat ETW `SentStatus`, `EventsLost`, or Bluetooth-Policy ID 4 as a disconnect reason.
- Preserve the source timestamp offset `+07:59`; do not silently normalize it.
- The copied XML has only its `LogFileNameString` local path metadata shortened; event payloads and timestamps were retained. The original ETL binaries are not included.
- Do not treat `EventsLost=0` as proof that all relevant provider events were captured.
- Do not conflate scan visibility, link connection, SMP security, GATT discovery, CCCD subscription, and application protocol initialization.
