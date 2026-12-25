# BLE Connection Stability Audit

This public repository contains an evidence package for independent review of an ESP32-S3 BLE connection-stability issue.

## Scope
- Run 4 and Run 5 firmware provenance.
- TourBox Elite Plus BLE transport and compatibility source snapshot at `source/navio_d155fa6/`.
- BLE transport implementation and shared integration source.
- User-observed multi-host connection and long-running disconnect behavior.
- Independent audit questions and evidence requirements.

Source snapshots are copied verbatim from their recorded commits. Existing identifiers and log strings remain unchanged to preserve source fidelity.

## Public source snapshot package

The complete Run 4 and Run 5 source files needed for the firmware-side review are copied into `source/run4/` and `source/run5/`. Reviewers must use only these public copies; they do not need and must not be asked to access any other repository. See [`source/SOURCE_SNAPSHOT_MANIFEST.md`](source/SOURCE_SNAPSHOT_MANIFEST.md) for exact source commits and per-file blob hashes for all snapshots, plus the Run 4/Run 5 comparison. The separate TourBox Elite Plus snapshot from `5214845/navio` commit `d155fa6b9c9cc7cd9a57271be48a3ccf2c20feaa` is stored under `source/navio_d155fa6/`. The only source file changed between those two firmware commits is `src/hid/BleTransport.cpp` (3 additions, 2 deletions).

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

See `tasks/INDEPENDENT_AUDIT_TASK.md`, `tasks/INDEPENDENT_AUDIT_TASK_2026-12-23.md`, and `reports/OBSERVED_BEHAVIOR.md`.

## Windows ETW evidence
Windows ETW XML exports from the user's BLE disconnect investigation are stored under `evidence/windows-etw/`. The set includes the initial provider captures, the full exports, the second multi-provider capture, the later `TB_PORT3_disconnect.xml` export, and the additional `TB_PORT5_disconnect.xml` / `TB_USB5_disconnect.xml` exports. See `reports/ETW_FINDINGS_2026-12-23.md` and `reports/ETW_FINDINGS_2026-12-23_RUN5_ADDENDUM.md` for provenance, capture summaries, and interpretation limits.

The PORT5 event-level parse identifies 57 LE Extended Create Connection commands, 57 successful LE Enhanced Connection Complete events, and 57 HCI Disconnection Complete events (handle `0x0E01`, reason `0x3E`). Fifty-six observed connection lifetimes are 76–91 ms (median 82 ms). This establishes rapid connection churn in this capture, not the separate reported long-running-session disconnect root cause. The reason `0x3E` following a successful connection-complete event needs independent protocol/controller interpretation.

The USB5 capture contains one BTHUSB controller-information event reporting Intel USB vendor/device IDs `0x8087:0x0029` and selective suspend enabled. It does not record an actual suspend, resume, removal, or controller reset.

The XML `LogFileNameString` field was reduced to the capture filename to avoid publishing the user's local desktop path; event payloads and timestamps were retained. The original ETL binaries are not included.

## Independent audit entry point
For the Windows disconnect symptom and the later PORT5 capture, start with `tasks/INDEPENDENT_AUDIT_TASK_2026-12-23.md`. It supplements the broader Run 4 / Run 5 source audit in `tasks/INDEPENDENT_AUDIT_TASK.md`.

## Android BLE APK handshake evidence

A distilled evidence package for independent analysis of the Android application's FFF2 first-stage handshake is available at [`evidence/android-ble/ANDROID_BLE_APK_STATIC_ANALYSIS_EVIDENCE.md`](evidence/android-ble/ANDROID_BLE_APK_STATIC_ANALYSIS_EVIDENCE.md). It records the Java parser field offsets, version gate, model-map findings, Native challenge call path, asset lookup behavior, and Run 7 / Run 8 observations. The original APK, decompilation tree, native libraries, and proprietary assets are not included.


The corresponding execution brief for an independent, read-only APK audit is [`evidence/android-ble/ANDROID_BLE_APK_STATIC_AUDIT_TASK.md`](evidence/android-ble/ANDROID_BLE_APK_STATIC_AUDIT_TASK.md). Auditors should follow this task brief, read the evidence package first, and submit a separately named Markdown report under `reports/android-ble/`.
