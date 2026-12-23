# BLE Connection Stability Audit

This public repository contains an evidence package for independent review of an ESP32-S3 BLE connection-stability issue.

## Scope
- Run 4 and Run 5 firmware provenance.
- BLE transport implementation and shared integration source.
- User-observed multi-host connection and long-running disconnect behavior.
- Independent audit questions and evidence requirements.

Source snapshots are copied verbatim from their recorded commits. Existing identifiers and log strings remain unchanged to preserve source fidelity.

## Original firmware provenance

| Version | Source commit | Actions run | Artifact ID | Size | SHA-256 |
|---|---|---:|---:|---:|---|
| Run 4 | 4dde81464bd1420d0f53422a81b806494fc5b04d | 51058301993 | 17547675588 | 1,188,256 bytes | 0e711b3664fadf7013e12d221be3a4d3215dca90951cc7c0745b80bee9f648b3 |
| Run 5 | c74d65c1fdabc40883bb959a30aae1da44fd1e1a | 51063486487 | 17549466435 | 1,188,192 bytes | fbca9771bd6bbab014b6a66635a2378ff32c0e9abc01c4bb2835a1de7d80572f |

Hashes are for the original firmware images extracted from their respective Actions artifacts. No root cause is claimed.

## Current observations
- Run 4: the desktop application connects, but disconnects after the device has been running for a while.
- Run 5: another host can see advertisements but may fail to connect with a PIN/key error; power-cycling allowed another host to connect. The desktop connection also disconnects after running for a while and cannot be recovered by pressing keys.
- These observations do not identify whether a disconnect is initiated by the peripheral, the host, or a link supervision timeout.
- Run 5 changes the connection-filter setting in the BLE advertising path. This is not equivalent to disabling bonding or security.

See `tasks/INDEPENDENT_AUDIT_TASK.md`, `tasks/INDEPENDENT_AUDIT_TASK_2026-12-23.md`, `reports/OBSERVED_BEHAVIOR.md`, and `reports/ETW_FINDINGS_2026-12-23.md`.

## Windows ETW evidence
Windows ETW XML exports from the user's BLE disconnect investigation are stored under `evidence/windows-etw/`. The set includes the initial provider captures, the full exports, the second multi-provider capture, and the later `TB_PORT3_disconnect.xml` export. See `reports/ETW_FINDINGS_2026-12-23.md` for the capture summary, exact protocol bytes, limitations, and interpretation boundaries. The XML `LogFileNameString` field was reduced to the capture filename to avoid publishing the user's local desktop path; event payloads and timestamps were retained.

## Independent audit entry point
For a focused review of the Windows audible device-removal/reconnect symptom, start with `tasks/INDEPENDENT_AUDIT_TASK_2026-12-23.md`. It supplements the broader Run 4 / Run 5 audit task and explicitly asks the reviewer to inspect raw HCIRAW/BIP payloads for HCI Disconnection Complete rather than guessing from rendered event names.


## Firmware image files
The repository root contains `Run4-4dde8146.bin` and `Run5-c74d65c1.bin`. Their SHA-256 values are recorded in the provenance table above. Reviewers should verify the hash before analysis and must not treat either image as a build input.


## Later disconnect capture — TB_PORT5

Additional raw Windows ETW exports from `tbc/手动上传/蓝牙断连/` are copied to `evidence/windows-etw/TB_PORT5_disconnect.xml` and `TB_USB5_disconnect.xml`. Event payloads and timestamps are retained; only the local ETL path in `LogFileNameString` metadata is reduced to the filename. See `reports/ETW_FINDINGS_2026-12-23_RUN5_ADDENDUM.md` for provenance and an explicitly provisional HCIRAW observation. These are Windows ETW exports, not ESP32 UART logs.
