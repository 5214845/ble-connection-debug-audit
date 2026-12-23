# External AI prompt — BLE connection stability independent audit

You are being asked to independently audit the ESP32-S3 / Windows BLE disconnect investigation.

**Use only this public repository:** https://github.com/5214845/ble-connection-debug-audit

**Access rule:** This repository is the complete evidence handoff. Do not access, request access to, search for, or rely on any other repository or private/local files. In particular, do not ask for access to any source repository. Firmware source snapshots and ETW XML captures have been copied into this repository specifically for your review.

## Start here

1. Read `README.md`.
2. Read `source/SOURCE_SNAPSHOT_MANIFEST.md`.
3. Read `tasks/INDEPENDENT_AUDIT_TASK_2026-12-23.md` in full.
4. Read the ETW reports under `reports/`.
5. Independently inspect the original XML evidence under `evidence/windows-etw/`.
6. Review the copied Run 4 and Run 5 source snapshots under `source/run4/` and `source/run5/`.

## Main question

The actual user symptom is that a Windows PC and ESP32-S3 Navio device establish a BLE connection, operate normally for a while, then randomly disconnect and automatically reconnect. Determine whether the evidence explains that symptom, and distinguish it from the very rapid connection/disconnection cycles observed in the PORT5 capture.

## Required approach

- Re-parse the ETW XML independently; do not merely repeat the existing reports.
- Verify all HCI packet decoding against the Bluetooth Core specification and the ETW provider mapping.
- Compare Run 4 and Run 5 source snapshots and identify exactly what changed.
- Keep Windows reason `0x3E` separate from ESP32 NimBLE reason `520 / 0x208` (HCI `0x08`). Do not correlate them without synchronized time and connection identity.
- Treat CCCD disable events as ambiguous until timing establishes whether they precede or follow disconnect.
- Do not assume selective suspend caused the problem.
- Do not infer peer identity from an address alone without evidence.
- Clearly label every finding as source fact, capture fact, protocol fact, hypothesis, or unknown.

## Deliverable

Return a standalone report containing:
1. Independent validation of all PORT5 counts and packet decodes.
2. A chronological connection/disconnection pairing table with XML event index, timestamp, handle, reason, and elapsed time.
3. A Run 4 vs Run 5 source diff review, including any code paths that could initiate disconnect or affect BLE event scheduling.
4. An evidence matrix for the plausible causes, with supporting evidence, counter-evidence, missing evidence, and the next discriminating observation.
5. A determination whether rapid connection churn and long-running random disconnect are likely the same issue or separate failure modes.
6. The three highest-value next evidence actions and a minimal synchronized Windows/ESP32 capture plan.
7. Explicitly identify speculative fixes that should not be attempted yet.

Do not modify code, build firmware, flash devices, or recommend speculative BLE parameter changes. The goal is independent evidence review, not an ungrounded fix.
