# Android BLE APK Static-Analysis Evidence

Purpose: independent review of the TourBox Android application's BLE first-stage handshake.

Scope: distilled static-analysis findings and device-test observations. This document intentionally excludes the original APK, complete decompilation output, native libraries, proprietary assets, user local paths, personal identifiers, firmware binaries and credentials.

## 1. Research question

An ESP32-S3 test device is discoverable by the official Android application and establishes a BLE connection. The application subscribes to the relevant notification characteristics, writes a first-stage request to FFF2, and the device sends a 26-byte response. The application then repeats the first-stage request rather than progressing to the observed second-stage candidate.

Question: why does the Android application not advance after the 26-byte first-stage response?

Do not assume successful BLE transmission means successful application-level parsing or authentication.

## 2. Confirmed BLE observations

Diagnostic firmware logs establish:

- BLE advertising starts successfully.
- Android connects.
- FFF0 service is present.
- FFF1 Notify subscription succeeds (CCCD 0001).
- FFF5 Notify subscription succeeds (CCCD 0001).
- The application writes first-stage data to FFF2.
- The device logs the first-stage request and reports that its FFF1 notification send API accepted the 26-byte response.
- The application subsequently repeats the first-stage request.

First-stage FFF2 request:

    75 00 05 00 07 FE

Other observed FFF2 writes:

    C5 00 06 00 09 01 FE
    C5 00 06 00 09 00 FE

These C5 00 06 messages are lifecycle synchronization traffic associated with Android app start/stop paths. They must not be mistaken for the second-stage challenge.

Static analysis identified this second-stage candidate:

    C5 00 11 00 11 + 12 random bytes + FE

This candidate was not observed in the Run 7 or Run 8 device logs.

## 3. First-stage response parser findings

Static analysis identified Java method fm.e() as the parser for the 0007 first-stage response.

Recorded parser findings:

| Response bytes | Recorded role |
|---|---|
| 0–11 | 12-byte challenge data passed to a Native method for processing/validation |
| 19–21 | Three numeric fields used to construct the parsed response object |
| 22–23 | Firmware-version field |
| Total | Parser requires at least 26 bytes |

After parsing, the code constructs a cm object and passes it into m3.onSuccess().

Limitation: this describes the statically identified data flow. It does not establish every validation condition or the exact execution order of all checks.

## 4. Version formatting and version gate

The decompiled cm.a() method formats three numeric fields after masking each to its low four bits:

    public final String a() {
        Integer num = this.b;
        int iIntValue = num != null ? num.intValue() : 0;
        Integer num2 = this.c;
        int iIntValue2 = num2 != null ? num2.intValue() : 0;
        Integer num3 = this.d;
        return String.format(StubApp.getString2(2766),
            Integer.valueOf(iIntValue & 15),
            Integer.valueOf(iIntValue2 & 15),
            Integer.valueOf((num3 != null ? num3.intValue() : 0) & 15));
    }

The runtime format string returned by StubApp.getString2(2766) has not yet been recovered. Therefore the exact formatted model/version string and semantic meaning of each field remain unconfirmed.

Static analysis of m3.onSuccess() recorded:

- Expected version: 0.38.
- Actual version is parsed from response bytes 22 and 23.
- An actual version of 2.4 takes an early-return path associated with ej.e.
- The analyzed path continues into model mapping, challenge and whitelist-related processing only when the version equals 0.38.

This is a static-analysis finding, not proof that changing the response version to 0.38 is sufficient to pass authentication.

## 5. Model mapping findings

Two maps, s3.D and s3.E, were identified. Each has seven model-code keys:

    6390, 7886, 7887, 7888, 7889, 7890, 7885

Recorded partial findings:

- In map D, the first hidden key maps to itself; the other six keys map to empty strings.
- In map E, the first hidden key maps to itself; the other six keys map to another model name.
- The complete runtime plaintext values and their exact model meanings have not yet been recovered.

Do not infer a particular product model from these numeric keys without additional evidence.

## 6. Native challenge-processing findings

The Java class NativeBridge exposes a method named modifyByteArray().

Static analysis identified calls associated with:
- The first-stage 12-byte challenge data.
- The second-stage 12-byte response/challenge path.

The processed data is compared with local data or a random value, depending on the call path.

Still unknown:
- Exact native implementation and algorithm.
- Whether the input array is modified in place.
- Exact input/output transformation.
- Whether the transformation is model-dependent.
- Whether first and second stages use the same transformation with different inputs.
- Which local assets, if any, supply expected challenge data.

The method name is not evidence of a particular algorithm. Do not assume XOR, encryption, hashing or a fixed mask without locating the implementation or validating it experimentally.

## 7. Local asset lookup

Static analysis of s3.f(String str, String str2) found this lookup behavior:

1. It first attempts to open an Android asset named using str + "." + str2.
2. If that fails, it attempts a fallback through StubApp.interface19.

This indicates that the challenge path may depend on packaged application assets.

Concrete asset names, contents, model mapping and their role in native comparison have not yet been recovered. No original assets are included in this package.

## 8. Run 7 and Run 8 device experiments

### Run 7 — response version bytes 22–23 = 02 04

Observed first-stage request:

    75 00 05 00 07 FE

Exact 26-byte response sent by the device:

    07 CA 31 78 1B B2 B5 DB 1D D5 6C 07 F0 00 00 00 00 00 00 01 00 03 02 04 00 00

The device repeatedly logged that the FFF1 notification send API accepted the 26-byte response. The Android application repeated the first-stage request. No C5 00 11 second-stage candidate was observed.

### Run 8 — only response bytes 22–23 changed to 00 26

Exact response:

    07 CA 31 78 1B B2 B5 DB 1D D5 6C 07 F0 00 00 00 00 00 00 01 00 03 00 26 00 00

Only bytes 22–23 differed from Run 7. The application still repeated the first-stage request and no second-stage candidate was observed.

### What these experiments establish

- Changing only the version bytes from 02 04 to 00 26 did not make the application advance.
- The version field alone has not been shown to be the only gate.
- The experiments do not establish whether the 12-byte challenge passed Native validation.
- The experiments do not establish whether the app received the notification at the ATT/GATT layer.
- A firmware log such as FFF1 TX ... ok=1 means the local send API accepted the notification; it does not prove application-level acceptance.

## 9. Protocol boundaries — do not conflate these paths

### Ordinary TourBox unlock path

    55 00 07 88 94 00 1A FE

This is used by several public third-party implementations for ordinary unlock/configuration flows.

### Android application first-stage path

    75 00 05 00 07 FE

Second-stage candidate:

    C5 00 11 00 11 + 12 random bytes + FE

### USB/CDC D5 challenge path

A separate USB/CDC experiment uses a 16-byte D5 request and a 12-byte response. One USB/CDC experiment used this XOR mask:

    FB 12 88 98 A7 F8 3A 6F DB 35 EC 5B

There is no evidence that this USB/CDC mask is the Android BLE Native challenge algorithm. Do not reuse it for Android BLE without independent proof.

The 26-byte response used in Run 7/8 originated in a separate USB/CDC experiment and was subsequently reused as an Android BLE test input. It is not an authenticated official Android BLE reference response.

## 10. Priority questions for independent reviewers

1. Can the exact runtime format string at StubApp.getString2(2766) be recovered?
2. Can the runtime plaintext and meanings of all s3.D / s3.E model mappings be recovered?
3. Can the implementation and call semantics of NativeBridge.modifyByteArray() be identified?
4. What exact conditions must be satisfied for the first 12 response bytes to pass validation?
5. What is the execution order between Native challenge validation, version comparison, model mapping and asset lookup?
6. Are there additional early-return paths in m3.onSuccess() that explain the repeated first-stage request?
7. Can the asset naming and lookup scheme in s3.f() be resolved?
8. What single-variable experiment would best distinguish content-validation failure from ATT delivery/timing failure?

## 11. Recommended evidence collection

A phone-side Android Bluetooth HCI snoop capture from one reproduction would help establish:

- Which ATT handle carries the 26-byte notification.
- Whether the phone receives a notification containing the exact 26-byte payload.
- Timing of FFF2 writes, notifications and retries.
- Whether SMP pairing/encryption events occur during the exchange.

Correlate the HCI capture with the Java parser findings above. If the phone receives the exact payload on the expected characteristic, investigate content validation and the Java/Native call chain. If it does not, investigate characteristic routing, ATT delivery and timing first.

## 12. Evidence confidence and limitations

| Finding | Status |
|---|---|
| Android sends 75 00 05 00 07 FE | Observed in device logs |
| FFF0/FFF1/FFF2/FFF5 communication path is active | Observed in device logs |
| Parser reads a 26-byte-or-longer 0007 response | Static-analysis finding |
| Bytes 0–11 are passed to Native processing | Static-analysis finding |
| Bytes 19–21 form three numeric fields | Static-analysis finding |
| Bytes 22–23 are parsed as version | Static-analysis finding |
| m3.onSuccess() contains a 0.38 version gate | Static-analysis finding |
| Run 7 and Run 8 both fail to advance | Device-test observation |
| Exact Native algorithm | Unknown |
| Exact asset contents and mapping | Unknown |
| Exact runtime version format string | Unknown |
| Whether Android receives the 26-byte notification | Not yet independently established by phone-side HCI capture |
| Official Android BLE reference response | Not available in current evidence |

## 13. Safety and scope

This package is a technical summary for independent protocol analysis. It intentionally excludes the original APK, complete decompilation output, native shared libraries, proprietary application assets, user local paths, personal identifiers, raw computer logs, firmware binaries and credentials.

Reviewers should report evidence, inference and unknowns separately. Do not modify firmware, publish additional user material, or claim a protocol result without supporting evidence.
