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


## Additional source snapshot — TourBox Elite Plus BLE audit

- Source repository: `5214845/navio`
- Source branch: `experiment/android-ble-elite-plus`
- Exact source commit: `d155fa6b9c9cc7cd9a57271be48a3ccf2c20feaa`
- Snapshot directory: `source/navio_d155fa6/`
- The six files below were fetched from the exact commit above and copied verbatim. Their original Git blob SHAs are recorded for integrity verification.

| Public audit path | Original source path | Original Git blob SHA |
|---|---|---|
| `source/navio_d155fa6/src/hid/BleTransport.cpp` | `src/hid/BleTransport.cpp` | `ef36d685d48ffe952e0c76851be5d7d13f92cb81` |
| `source/navio_d155fa6/src/hid/BleTransport.h` | `src/hid/BleTransport.h` | `7a1f397cfe981f7b6e9ca100bc8021f30912a266` |
| `source/navio_d155fa6/src/hid/TourBoxBleCompat.cpp` | `src/hid/TourBoxBleCompat.cpp` | `8ce0339e832123d6f74e906bd63b4338a9417941` |
| `source/navio_d155fa6/src/hid/TourBoxBleCompat.h` | `src/hid/TourBoxBleCompat.h` | `0aa9ce67cb487ff482ab0db61459ced75925a6e9` |
| `source/navio_d155fa6/src/hid/BleBondManager.h` | `src/hid/BleBondManager.h` | `48e183cc308c8b48aaa3c52215ce5bcf8d700311` |
| `source/navio_d155fa6/platformio.ini` | `platformio.ini` | `0df1faa22e00794fc79915feab20fd8edcce9529` |

This is a separate source snapshot from the Run 4 / Run 5 baseline package above. It must not be treated as a firmware artifact or as a replacement for the original source repository. Reviewers can perform this review entirely from the public copies in this repository.
