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

See `tasks/INDEPENDENT_AUDIT_TASK.md` and `reports/OBSERVED_BEHAVIOR.md`.

## Firmware payload status
The original image hashes and immutable Actions artifact IDs are recorded above. The original binary payloads have not yet been committed to this repository; the available GitHub connection can retrieve the artifacts but does not expose a direct binary-asset upload operation. Source and audit materials are being added first.
