# Independent Audit Addendum — Windows ETW, Run 4/5 Disconnects, and PORT5 HCI Connection Churn

This task is self-contained within this public repository. **Reviewers must use only files in this repository. Do not access, request, or rely on `5214845/navio`, `5214845/tbc`, or any other external/private repository.** The firmware source snapshots needed for review are under `source/run4/` and `source/run5/`; their exact provenance and blob hashes are in `source/SOURCE_SNAPSHOT_MANIFEST.md`. Independently audit the Windows-side evidence without conflating it with the separate ESP32-side NimBLE `reason=520 / 0x208` records.

## Read first

1. `README.md` for the public evidence package overview.
2. `source/SOURCE_SNAPSHOT_MANIFEST.md` for source provenance, exact commits, and blob hashes.
3. `source/run4/` and `source/run5/` for the complete copied firmware source files; compare the two snapshots directly.
4. `reports/OBSERVED_BEHAVIOR.md` for the recorded user-observed behavior and firmware artifact provenance.
5. `reports/ETW_FINDINGS_2026-12-23.md` for the earlier ETW capture summary.
6. `reports/ETW_FINDINGS_2026-12-23_RUN5_ADDENDUM.md` for the detailed PORT5 and USB5 parse.
7. `evidence/windows-etw/TB_PORT5_disconnect.xml` and `evidence/windows-etw/TB_USB5_disconnect.xml`.
8. Earlier XML exports under `evidence/windows-etw/`, especially `TB_PORT2.xml` and related captures.

## Validated PORT5 packet observations

The current event-level parse of `TB_PORT5_disconnect.xml` found:
- 995 ETW event records, 733 with BIP payloads.
- 57 BTHPORT Event ID 402 / HCIRAW / `BIP_Type=2` events with `BIP_Data=0x050400010E3E` (HCI Disconnection Complete, handle `0x0E01`, reason `0x3E`).
- 57 LE Enhanced Connection Complete events (`3E 1F 0A...`) with status `0x00`, handle `0x0E01`, central role, peer-address type `0x00`, and raw peer-address bytes `91 D6 8D 2F 37 28`.
- 57 LE Extended Create Connection commands (opcode `0x2043`) targeting the same raw peer-address bytes.
- The repeated Create Connection command requests interval range 7.5–15 ms, latency 0, and 2-second supervision timeout; the Connection Complete event reports 15 ms interval, latency 0, and 2-second timeout.
- One Disconnection Complete precedes the first captured Connection Complete; one final Connection Complete has no later matching Disconnection Complete in this export.
- The other 56 successful Connection Complete events are followed by a Disconnection Complete on the same handle. Their observed lifetimes are 76–91 ms (median 82 ms).

These are capture observations, not a root-cause conclusion. The HCI Disconnection Complete reason byte is `0x3E` (“Connection Failed to be Established / Synchronization Timeout”), which is unusual after a successful LE Enhanced Connection Complete status `0x00`. The repeated sequence demonstrates rapid link churn in this capture, but it has not been shown to be the user's distinct long-running-session disconnect symptom.

## Validated USB5 observation

`TB_USB5_disconnect.xml` has two ETW session metadata records and one BTHUSB Event ID 1 diagnostic record at `2026-12-23T11:54:55.950015600+07:59`. It reports USB vendor `0x8087`, device `0x0029`, and selective suspend enabled. This is adapter configuration/capability information, not an actual suspend/resume transition, USB removal, or controller reset. Do not claim selective suspend caused the BLE churn from this event alone.

## Questions

1. Independently verify BIP type mapping and HCI event/command decoding against authoritative provider/schema and Bluetooth Core Specification references.
2. Reproduce the 57 + 57 + 57 counts from the XML and provide exact event indices, timestamps, packet bytes, and a same-handle chronological pairing table.
3. Explain the first unpaired Disconnection Complete and the final Connection Complete without a later disconnect.
4. Explain the apparent contradiction between successful LE Enhanced Connection Complete (status `0x00`) and a Disconnection Complete about 76–91 ms later with reason `0x3E`. Is this a legitimate controller/peer sequence, a Windows stack/controller issue, or a capture/interpretation issue?
5. Decode the LE Extended Create Connection command parameters. Confirm peer-address byte ordering, peer-address type, requested interval range, latency, supervision timeout, and compare requested vs negotiated parameters.
6. Determine whether raw peer-address bytes `91 D6 8D 2F 37 28` identify the Navio device under test. Do not infer identity from the filename, product advertisement alone, or connection handle.
7. Determine whether the rapid connection churn belongs to the same test and symptom as the reported desktop connection that remains active for a while before randomly disconnecting. State what evidence supports or refutes the link.
8. Explain whether USB5's selective-suspend enabled state has any relevance beyond adapter configuration; identify what actual BTHUSB/USB events would be needed to prove a suspend or reset.
9. Keep Windows HCI reason `0x3E` strictly separate from ESP32-side NimBLE `reason=520 / 0x208` (HCI `0x08`, Connection Timeout). No shared clock or proven connection identity currently links them.
10. Review the copied Run 4/Run 5 source files under `source/` only to correlate confirmed packet facts with code. Do not use source code to retroactively assign meaning to ambiguous packets. The direct Run 4-to-Run 5 commit comparison shows only `src/hid/BleTransport.cpp` changed (3 additions, 2 deletions); verify the exact diff from the copied snapshots.
11. Specify the smallest synchronized capture that can discriminate host disconnect, peripheral disconnect, supervision timeout, and Windows controller/driver reset, including shared timebase and connection identity.

## Required output

- Findings tagged **source fact**, **capture fact**, **protocol fact**, **hypothesis**, or **unknown**.
- Exact paths, XML event indices, timestamps, raw payload offsets, and byte strings for packet-level claims.
- A packet-decoding table and a chronological connection/disconnection pairing table.
- A hypothesis matrix with supporting evidence, contrary evidence, missing evidence, and the next discriminating observation.
- The three highest-value next evidence actions.
- A clear statement whether PORT5 materially advances the long-running disconnect diagnosis, or documents a separate rapid connection-churn failure mode.

## Constraints

- Do not modify source, build, flash, or recommend speculative BLE parameter changes.
- Do not claim that the ESP32 initiated a disconnect unless capture or firmware-side evidence supports that conclusion.
- Do not equate HCI reason `0x3E` with HCI reason `0x08` or NimBLE `reason=520`.
- Do not infer a long-running established-session disconnect from this rapid-cycle capture without test/session correlation.
- Do not treat ETW `SentStatus`, `EventsLost`, or Bluetooth-Policy ID 4 as a disconnect reason.
- Preserve source timestamp offset `+07:59`; do not silently normalize it.
- The copied XML has only its `LogFileNameString` local path metadata shortened; event payloads and timestamps were retained. The original ETL binaries are not included.
- All firmware source required for this review is copied under `source/`. Do not ask the user to provide access to or direct you to any other repository.
- Do not treat `EventsLost=0` as proof that all relevant provider events were captured.
- Do not conflate scan visibility, link connection, SMP security, GATT discovery, CCCD subscription, and application protocol initialization.
