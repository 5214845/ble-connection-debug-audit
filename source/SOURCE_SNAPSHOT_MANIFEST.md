# Source Snapshot Manifest — BLE Disconnect Audit

All files needed for the firmware-side source review are copied into this public audit repository. Reviewers must use only the copies under `source/`; no access to any other repository is required or expected.

## Firmware provenance

- Run 4 source revision: `5214845/navio` commit `4dde81464bd1420d0f53422a81b806494fc5b04d`
- Run 5 source revision: `5214845/navio` commit `c74d65c1fdabc40883bb959a30aae1da44fd1e1a`
- A direct comparison of these revisions reports exactly one changed file: `src/hid/BleTransport.cpp` (3 additions, 2 deletions). The other copied files are byte-identical between the two revisions.

## Copied files and original Git blob SHA

| Snapshot | Public audit path | Original blob SHA |
|---|---|---|
| Run 4 | `source/run4/src/hid/BleTransport.cpp` | `e4166517c43e2c9b7b42be80396f1130844c27ff` |
| Run 4 | `source/run4/src/hid/BleTransport.h` | `78b3c662135aab3d072dd625273b60cfd44f820a` |
| Run 4 | `source/run4/src/hid/TourBoxBleCompat.cpp` | `1e5b4a8a7306ff8d0ffd55ed38c8532c69990003` |
| Run 4 | `source/run4/src/hid/TourBoxBleCompat.h` | `8e9c80fabcc601625f742a1b7f4ddd68b809337e` |
| Run 4 | `source/run4/platformio.ini` | `97c83714e52a28a3d0ca5ea57280f699dbace105` |
| Run 4 | `source/run4/src/main.cpp` | `84d1a7ae2fed4d9189075505c4c5a01e6828f43c` |
| Run 4 | `source/run4/src/input/MatrixScanner.cpp` | `3078ada3e1197cdaa2ea922da7ae1edc03107fa7` |
| Run 4 | `source/run4/src/input/Encoders.cpp` | `b82ffbcb42df530eb402601e41a9a794d7db56c9` |
| Run 5 | `source/run5/src/hid/BleTransport.cpp` | `10e5f901b6f62c4dc314e2338d94c897acee5c66` |
| Run 5 | `source/run5/src/hid/BleTransport.h` | `78b3c662135aab3d072dd625273b60cfd44f820a` |
| Run 5 | `source/run5/src/hid/TourBoxBleCompat.cpp` | `1e5b4a8a7306ff8d0ffd55ed38c8532c69990003` |
| Run 5 | `source/run5/src/hid/TourBoxBleCompat.h` | `8e9c80fabcc601625f742a1b7f4ddd68b809337e` |
| Run 5 | `source/run5/platformio.ini` | `97c83714e52a28a3d0ca5ea57280f699dbace105` |
| Run 5 | `source/run5/src/main.cpp` | `84d1a7ae2fed4d9189075505c4c5a01e6828f43c` |
| Run 5 | `source/run5/src/input/MatrixScanner.cpp` | `3078ada3e1197cdaa2ea922da7ae1edc03107fa7` |

Run 5 `src/input/Encoders.cpp` is byte-identical to Run 4 according to the commit comparison (the only changed path is `BleTransport.cpp`); use the Run 4 copy for this file.

## Integrity and handling

The source files were fetched from the exact commits above and copied without edits. Original blob SHA values are recorded above. The XML ETW evidence under `evidence/windows-etw/` is separately documented in the ETW reports. No local filesystem paths are included in this source snapshot manifest.

## Reviewer instruction

Do not follow links to the source repositories and do not request access to them. The audit package is intentionally self-contained at the source-file level. If a required dependency or runtime file is missing, report the exact missing path and why it is necessary; do not assume it can be fetched elsewhere.
