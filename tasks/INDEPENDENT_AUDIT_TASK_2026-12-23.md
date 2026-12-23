# Independent Audit Addendum — Windows ETW and Run 4 Disconnect

This task supplements `INDEPENDENT_AUDIT_TASK.md`. The scope is now specifically the Windows audible device-removal/reconnect symptom observed while testing the Run 4 firmware.

## Read first

1. `README.md` for exact firmware provenance and repository contents.
2. `reports/ETW_FINDINGS_2026-12-23.md` for evidence boundaries and the ETW capture summary.
3. Every XML export under `evidence/windows-etw/`.
4. Run 4 and shared source snapshots under `source/`.

## Questions

1. Independently parse the `TB_PORT2.xml` HCIRAW/BIP payloads and determine whether any HCI Disconnection Complete event (event code `0x05`) is present. Do not rely only on rendered event names.
2. If such an event is present, validate packet direction, HCI event framing, connection handle, status, and reason. If absent, explain exactly why the current export cannot establish a reason.
3. Correlate HCI, ACL, L2CAP and policy events without treating ETW `SentStatus`, `EventsLost`, or policy ID 4 as a disconnect reason.
4. Review Run 4 `BleTransport.cpp`: local calls to `server->disconnect()`, disconnect callback handling, queue capacity and overflow behavior, state reconciliation, advertising restart, connection filtering, security and peer identity handling.
5. Distinguish the BLE link, GATT session, Windows PnP/device-removal notification, and Bluetooth radio/controller USB layers. Is the Windows audible notification alone sufficient to prove a BLE GATT disconnect?
6. Assess whether the phone's discovery/handshake failure is evidenced to share a root cause with the Windows symptom.
7. Propose the smallest next capture that can discriminate peripheral disconnect, host disconnect, supervision timeout, RF loss, and Windows adapter/driver reset.

## Required output

- Findings tagged as **source fact**, **capture fact**, **hypothesis**, or **unknown**.
- Exact file names, XML event IDs, timestamps, and raw payload offsets for every packet-level claim.
- A concise hypothesis matrix with evidence for/against and the next discriminating observation.
- The three highest-value next evidence actions.

## Constraints

- Do not modify source, build, flash, or recommend speculative parameter changes.
- Do not state that the ESP32 initiated the disconnect unless the capture or firmware-side reason code supports that conclusion.
- Do not treat advertising interval as negotiated connection interval.
- Do not treat `EventsLost=0` as proof that the capture is complete.
- Do not conflate scan visibility, link connection, SMP security, GATT discovery, CCCD subscription, and application protocol initialization.
