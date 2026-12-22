// Run #16 — TourBox CDC handshake experiment (0x55 unlock + D5 challenge).
//
// Based on the Run #15 firmware that passed Windows CDC bidirectional tests
// (VID 0xC251 / PID 0x2005, TourBox NEO / NAVIO-NEO-TEST, usbClass 0x02,
// usbPower 100 mA). The USB descriptor block, CDC construction sequence and
// DTR-gated writes are kept identical to Run #15; see usbBegin().
//
// Scope of this file:
//   * CDC streaming receive parser for two frame types:
//       0x55 : 55 00 07 b0 b1 b2 b3 FE            (8 bytes)
//       0xD5 : D5 00 0F r0..r11 FE                (16 bytes)
//     Frames may arrive split across arbitrary reads or back-to-back.
//   * 0x55 reply: the confirmed 02/04 26-byte vector, sent once per complete
//     request. b0..b3 are accepted with any value (not fixed to a capture).
//   * D5 reply: 12 bytes, request body XOR fixed mask (experimental).
//     IMPORTANT: BLE reverse engineering confirmed only D5 request
//     construction/sending; it did NOT confirm that BLE firmware ever
//     produced a working D5 response. The D5 reply here is EXPERIMENTAL and
//     has NOT been verified against TourBox Console on hardware.
//   * Both replies share one FreeRTOS queue drained by a single TX task, so
//     only the TX task ever calls USBCDC::write() (no concurrent writes).
//   * Run #15 diagnostics (periodic heartbeat + echo) are disabled; nothing
//     is ever written to CDC except protocol replies.
//
// LED (GPIO48, same scheme as Run #15):
//   boot: red -> amber -> cyan
//   steady: green blink = a reply was sent within the last second
//           yellow blink = idle, waiting for a request / DTR
//           red blink = error counter is non-zero
//
// Internal records (not printed on CDC): counters plus single-writer event
// rings storing every received request and every transmit attempt.

#include <Arduino.h>
#include <USB.h>
#include <USBCDC.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <string.h>

#include "Pins.h"
#include "input/Encoders.h"
#include "input/DownloadMode.h"
#include "hid/BleTransport.h"
#include "tourbox_wifi_config.h"

#ifndef NAVIO_RUN16_CDC_HANDSHAKE
#define NAVIO_RUN16_CDC_HANDSHAKE 0
#endif

#if NAVIO_RUN16_CDC_HANDSHAKE

// Run #17: DTR-independent CDC transmit API provided by the framework
// TinyUSB (libarduino_tinyusb.a, TinyUSB 0.21.0) that Run #16 already uses.
// Signatures match class/cdc/cdc_device.h in both TinyUSB 0.20.1 and 0.21.0.
//
// These are declared weak on purpose. The application object is linked before
// libFrameworkArduino.a, so a normal (strong) reference would make the early
// libdeps archive "libAdafruit TinyUSB Library.a" (TinyUSB 0.20.1) extract its
// own cdc_device.c.o and pull in a second, different USB stack. A weak
// undefined reference does not pull archive members; the strong references
// already present in the framework USBCDC.cpp.o make the linker load the
// framework cdc_device.c.obj, which defines all four symbols (same object as
// Run #16, no new library dependency, no USB descriptor or init change).
extern "C" {
__attribute__((weak)) bool tud_cdc_n_ready(uint8_t itf);
__attribute__((weak)) uint32_t tud_cdc_n_write(uint8_t itf,
                                               void const* buffer,
                                               uint32_t bufsize);
__attribute__((weak)) uint32_t tud_cdc_n_write_flush(uint8_t itf);
__attribute__((weak)) uint32_t tud_cdc_n_write_available(uint8_t itf);
}

// Same inert weak stubs as Run #3 / Run #15: the Arduino ESP32 TinyUSB
// archive references unused DFU/NCM callbacks. No DFU or network interface is
// exposed.
extern "C" {
__attribute__((weak)) void tud_dfu_runtime_reboot_to_dfu_cb(void) {}
__attribute__((weak)) uint32_t tud_dfu_get_timeout_cb(uint8_t, uint8_t) {
  return 0;
}
__attribute__((weak)) void tud_dfu_download_cb(
    uint8_t, uint16_t, const uint8_t*, uint16_t) {}
__attribute__((weak)) void tud_dfu_manifest_cb(uint8_t) {}
__attribute__((weak)) bool tud_network_recv_cb(const uint8_t*, uint16_t) {
  return false;
}
}

namespace {

// ---------------------------------------------------------------------------
// Protocol constants (byte-exact; verified by static_assert below)
// ---------------------------------------------------------------------------
constexpr uint8_t kCmd55 = 0x55;
constexpr uint8_t kCmdD5 = 0xD5;
constexpr uint8_t kFrameEnd = 0xFE;

constexpr size_t k55RequestLen = 8;
constexpr size_t k55ResponseLen = 26;
constexpr size_t kD5RequestLen = 16;
constexpr size_t kD5BodyLen = 12;
constexpr size_t kD5ResponseLen = 12;
constexpr size_t kMaxFrameLen = kD5RequestLen;  // 16

// Confirmed 26-byte reply for the 0x55 unlock request, version bytes 02 04.
constexpr uint8_t kResponse55[k55ResponseLen] = {
    0x07, 0xCA, 0x31, 0x78, 0x1B, 0xB2, 0xB5, 0xDB, 0x1D, 0xD5, 0x6C, 0x07,
    0xF0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x03, 0x02, 0x04,
    0x00, 0x00};

// Fixed 12-byte D5 XOR mask recovered from four independent USB captures
// (D85: three D69 normal sessions + one D83 upgrade session).
constexpr uint8_t kD5Mask[kD5BodyLen] = {
    0xFB, 0x12, 0x88, 0x98, 0xA7, 0xF8, 0x3A, 0x6F, 0xDB, 0x35, 0xEC, 0x5B};

// Four historical request/response pairs used to self-check the mask at
// compile time and again in the pre-build script.
constexpr uint8_t kD5VecBody0[kD5BodyLen] = {
    0xF3, 0xE2, 0x4A, 0xB4, 0xD8, 0x27, 0xB4, 0xDD, 0x45, 0xF0, 0x63, 0x47};
constexpr uint8_t kD5VecReply0[kD5BodyLen] = {
    0x08, 0xF0, 0xC2, 0x2C, 0x7F, 0xDF, 0x8E, 0xB2, 0x9E, 0xC5, 0x8F, 0x1C};
constexpr uint8_t kD5VecBody1[kD5BodyLen] = {
    0x4D, 0x33, 0xC1, 0x6A, 0xB6, 0xD1, 0x5B, 0xF5, 0x37, 0xC1, 0x67, 0xC9};
constexpr uint8_t kD5VecReply1[kD5BodyLen] = {
    0xB6, 0x21, 0x49, 0xF2, 0x11, 0x29, 0x61, 0x9A, 0xEC, 0xF4, 0x8B, 0x92};
constexpr uint8_t kD5VecBody2[kD5BodyLen] = {
    0x5D, 0x67, 0x81, 0xB7, 0x2E, 0x9E, 0x02, 0x5B, 0x72, 0x86, 0xAA, 0xC3};
constexpr uint8_t kD5VecReply2[kD5BodyLen] = {
    0xA6, 0x75, 0x09, 0x2F, 0x89, 0x66, 0x38, 0x34, 0xA9, 0xB3, 0x46, 0x98};
constexpr uint8_t kD5VecBody3[kD5BodyLen] = {
    0x45, 0x3C, 0xAD, 0x6C, 0xFF, 0x72, 0xC0, 0x59, 0x8D, 0xE9, 0x27, 0x98};
constexpr uint8_t kD5VecReply3[kD5BodyLen] = {
    0xBE, 0x2E, 0x25, 0xF4, 0x58, 0x8A, 0xFA, 0x36, 0x56, 0xDC, 0xCB, 0xC3};

constexpr uint8_t d5ReplyByte(uint8_t body, size_t i) {
  return static_cast<uint8_t>(body ^ kD5Mask[i]);
}

constexpr bool d5VectorMatches(const uint8_t* body, const uint8_t* reply) {
  for (size_t i = 0; i < kD5BodyLen; ++i) {
    if (d5ReplyByte(body[i], i) != reply[i]) return false;
  }
  return true;
}

static_assert(sizeof(kResponse55) == k55ResponseLen, "0x55 reply must be 26B");
static_assert(kResponse55[22] == 0x02, "0x55 reply[22] must be 0x02");
static_assert(kResponse55[23] == 0x04, "0x55 reply[23] must be 0x04");
static_assert(sizeof(kD5Mask) == kD5BodyLen, "D5 mask must be 12B");
static_assert(kD5BodyLen == kD5ResponseLen, "D5 reply must be 12B");
static_assert(d5VectorMatches(kD5VecBody0, kD5VecReply0),
              "D5 mask fails historical vector 0 (D69 / tourbox plug 1)");
static_assert(d5VectorMatches(kD5VecBody1, kD5VecReply1),
              "D5 mask fails historical vector 1 (D69 / tourbox plug 2)");
static_assert(d5VectorMatches(kD5VecBody2, kD5VecReply2),
              "D5 mask fails historical vector 2 (D69 / open tbc)");
static_assert(d5VectorMatches(kD5VecBody3, kD5VecReply3),
              "D5 mask fails historical vector 3 (D83 / Neo firmware upgrade)");

// ---------------------------------------------------------------------------
// Hardware / timing constants
// ---------------------------------------------------------------------------
constexpr uint8_t kBoardRgbPin = navio::PIN_BOARD_RGB;  // GPIO48
constexpr uint32_t kTxTimeoutMs = 20;       // bounds USBCDC::write() wait
constexpr uint32_t kTxDeadlineMs = 200;     // bounded wait for DTR/FIFO space
constexpr size_t kRxBatchBytes = 64;
constexpr size_t kTxQueueDepth = 24;
constexpr UBaseType_t kRxTaskPriority = 2;
constexpr UBaseType_t kTxTaskPriority = 1;
constexpr BaseType_t kAppTaskCore = 0;      // keep USB/TinyUSB core (core 1) clear
constexpr uint32_t kRxTaskStack = 4096;
constexpr uint32_t kTxTaskStack = 4096;
constexpr size_t kEventRingSize = 16;

enum BootStage : uint8_t {
  kStageEnterSetup = 0,
  kStageUsbBeginReturned,
  kStageTasksStarted,
};

// Frame handed from the RX-side parser to the single TX task.
struct ResponseFrame {
  uint8_t len;
  uint8_t data[k55ResponseLen];  // large enough for both 12B and 26B replies
};

struct RxRecord {
  uint32_t ms;
  uint8_t cmd;      // 0x55 or 0xD5
  uint8_t len;      // request length (8 or 16)
  uint8_t data[kMaxFrameLen];
};

enum TxResult : uint8_t {
  kTxOk = 0,
  kTxDropUsbNotStarted = 1,
  kTxDropTimeout = 2,
  kTxDropShortWrite = 3,
};

struct TxRecord {
  uint32_t ms;
  uint8_t len;
  uint8_t result;   // TxResult
  uint8_t data[k55ResponseLen];
};

// Core CDC instance (interface 0), constructed before USB.begin() exactly as
// in the confirmed Run #3 / Run #15 baseline.
USBCDC g_cdc(0);
navio::Encoders g_encoders;
navio::BleTransport g_bleTransport;

bool g_buttonHeld[128] = {};
bool g_buttonUsbRoute[128] = {};

QueueHandle_t g_txQueue = nullptr;
TaskHandle_t g_rxTaskHandle = nullptr;
TaskHandle_t g_txTaskHandle = nullptr;

// Single-writer counters (32-bit aligned; each counter has exactly one writer
// task). g_rx* and g_req* belong to the RX task; g_tx* belong to the TX task.
volatile uint32_t g_rxBytes = 0;
volatile uint32_t g_rxReadErrors = 0;
volatile uint32_t g_req55 = 0;
volatile uint32_t g_reqD5 = 0;
volatile uint32_t g_resp55Queued = 0;
volatile uint32_t g_respD5Queued = 0;
volatile uint32_t g_parseDiscardedBytes = 0;
volatile uint32_t g_parseFrameErrors = 0;
volatile uint32_t g_queueFullDrops = 0;

volatile uint32_t g_txOk = 0;
volatile uint32_t g_txOk55 = 0;
volatile uint32_t g_txOkD5 = 0;
volatile uint32_t g_txBytes = 0;
volatile uint32_t g_txDropUsbNotStarted = 0;
volatile uint32_t g_txDropTimeout = 0;
volatile uint32_t g_txDropShortWrite = 0;
volatile uint8_t g_txLastLen = 0;
volatile uint8_t g_txLastResult = kTxOk;
volatile bool g_usbStarted = false;

// Event rings: g_rxRing is written only by the RX task, g_txRing only by the
// TX task. No lock is required for single-writer indices on 32-bit aligned
// fields; the rings exist for debugger inspection only.
RxRecord g_rxRing[kEventRingSize];
volatile uint32_t g_rxRingCount = 0;
TxRecord g_txRing[kEventRingSize];
volatile uint32_t g_txRingCount = 0;

inline uint32_t errorCount() {
  return g_rxReadErrors + g_parseFrameErrors + g_queueFullDrops +
         g_txDropUsbNotStarted + g_txDropTimeout + g_txDropShortWrite;
}

inline void setLed(uint8_t red, uint8_t green, uint8_t blue) {
  rgbLedWrite(kBoardRgbPin, red, green, blue);
}

void showBootStage(BootStage stage) {
  switch (stage) {
    case kStageEnterSetup:
      setLed(96, 0, 0);  // red
      break;
    case kStageUsbBeginReturned:
      setLed(96, 48, 0);  // amber
      break;
    case kStageTasksStarted:
      setLed(0, 72, 72);  // cyan
      break;
  }
  delay(250);
}

void recordRx(const uint8_t* frame, uint8_t len) {
  RxRecord& slot = g_rxRing[g_rxRingCount % kEventRingSize];
  slot.ms = millis();
  slot.cmd = frame[0];
  slot.len = len;
  memset(slot.data, 0, sizeof(slot.data));
  memcpy(slot.data, frame, len);
  g_rxRingCount = g_rxRingCount + 1;
}

void recordTx(const ResponseFrame& frame, TxResult result) {
  TxRecord& slot = g_txRing[g_txRingCount % kEventRingSize];
  slot.ms = millis();
  slot.len = frame.len;
  slot.result = static_cast<uint8_t>(result);
  memset(slot.data, 0, sizeof(slot.data));
  memcpy(slot.data, frame.data, frame.len);
  g_txRingCount = g_txRingCount + 1;
}

// ---------------------------------------------------------------------------
// Streaming parser (runs in RX task only)
// ---------------------------------------------------------------------------
// Accumulates bytes for a candidate frame. A frame starts with 0x55 or 0xD5
// and is accepted only when byte 1 == 0x00, byte 2 == 0x07 (0x55) / 0x0F
// (0xD5), the fixed length has been received, and the last byte == 0xFE.
// On any mismatch the oldest byte is dropped and the remaining bytes are
// re-scanned, so a split frame, a truncated frame followed by a valid frame,
// or several frames in one read are all handled without losing alignment.
struct StreamParser {
  uint8_t buf[kMaxFrameLen];
  uint8_t len = 0;

  void reset() {
    len = 0;
  }

  void shift(uint8_t count) {
    if (count >= len) {
      len = 0;
      return;
    }
    for (uint8_t i = count; i < len; ++i) buf[i - count] = buf[i];
    len = static_cast<uint8_t>(len - count);
  }

  void process() {
    for (;;) {
      if (len == 0) return;

      if (buf[0] != kCmd55 && buf[0] != kCmdD5) {
        g_parseDiscardedBytes = g_parseDiscardedBytes + 1;
        shift(1);
        continue;
      }

      const bool is55 = (buf[0] == kCmd55);
      const uint8_t need =
          is55 ? static_cast<uint8_t>(k55RequestLen) : static_cast<uint8_t>(kD5RequestLen);

      if (len >= 2 && buf[1] != 0x00) {
        g_parseFrameErrors = g_parseFrameErrors + 1;
        shift(1);
        continue;
      }
      if (len >= 3 && buf[2] != (is55 ? 0x07 : 0x0F)) {
        g_parseFrameErrors = g_parseFrameErrors + 1;
        shift(1);
        continue;
      }
      if (len < need) return;  // wait for more bytes

      if (buf[need - 1] != kFrameEnd) {
        g_parseFrameErrors = g_parseFrameErrors + 1;
        shift(1);
        continue;
      }

      handleFrame(buf, need);
      shift(need);
      // Any bytes after the frame remain in buf and are re-scanned, which
      // handles back-to-back frames inside a single CDC read.
    }
  }

  void feed(uint8_t byte) {
    if (len >= kMaxFrameLen) {
      // Defensive only: process() consumes or shifts every complete frame, so
      // at most kMaxFrameLen - 1 bytes are pending before a new byte arrives.
      g_parseFrameErrors = g_parseFrameErrors + 1;
      shift(1);
    }
    buf[len++] = byte;
    process();
  }

  static void enqueue(const ResponseFrame& frame) {
    // Non-blocking: the RX task must never stall on TX. A full queue is an
    // error and is counted (also included in errorCount()).
    if (g_txQueue == nullptr ||
        xQueueSend(g_txQueue, &frame, 0) != pdTRUE) {
      g_queueFullDrops = g_queueFullDrops + 1;
    }
  }

  static void handleFrame(const uint8_t* frame, uint8_t frameLen) {
    recordRx(frame, frameLen);

    if (frame[0] == kCmd55) {
      g_req55 = g_req55 + 1;
      ResponseFrame reply;
      reply.len = static_cast<uint8_t>(k55ResponseLen);
      memset(reply.data, 0, sizeof(reply.data));
      memcpy(reply.data, kResponse55, k55ResponseLen);
      g_resp55Queued = g_resp55Queued + 1;
      enqueue(reply);
      return;
    }

    // 0xD5: reply[i] = request body[i] XOR mask[i], strictly 12 bytes.
    g_reqD5 = g_reqD5 + 1;
    ResponseFrame reply;
    reply.len = static_cast<uint8_t>(kD5ResponseLen);
    memset(reply.data, 0, sizeof(reply.data));
    for (size_t i = 0; i < kD5BodyLen; ++i) {
      reply.data[i] = static_cast<uint8_t>(frame[3 + i] ^ kD5Mask[i]);
    }
    g_respD5Queued = g_respD5Queued + 1;
    enqueue(reply);
  }
};

StreamParser g_parser;


// ---------------------------------------------------------------------------
// Run #18 physical matrix-key input (Run #17 CDC transport remains unchanged)
// ---------------------------------------------------------------------------
struct KeyPlacement { uint8_t row; uint8_t col; int8_t key; };
// K1..K12 follow the verified Navio 4x5 matrix layout; -1 is the side switch.
constexpr KeyPlacement kKeyPlacements[] = {
    {0,1,0}, {0,2,1}, {0,3,2},
    {1,3,3}, {1,4,4}, {2,4,5},
    {2,3,6}, {2,2,7}, {2,1,8},
    {3,1,9}, {3,2,10}, {3,3,11},
    {1,2,-2},  // SW23 central knob press
    {3,0,-3},  // SW41 large dial press
    {1,0,-4},  // SW21 wheel press
    {0,0,-1},  // SW11 side key
};
constexpr uint8_t kKeyDebounceSamples = 5;
bool g_keyLastSample[sizeof(kKeyPlacements)/sizeof(kKeyPlacements[0])] = {};
bool g_keyStable[sizeof(kKeyPlacements)/sizeof(kKeyPlacements[0])] = {};
uint8_t g_keyDebounce[sizeof(kKeyPlacements)/sizeof(kKeyPlacements[0])] = {};

void beginButtonScanner() {
  for (uint8_t pin : navio::PIN_ROW) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, HIGH);
  }
  for (uint8_t pin : navio::PIN_COL) pinMode(pin, INPUT_PULLUP);
}

// Hidden startup gesture: hold SW11 + K3 + K6 while powering on.
// SW11 = R1C1 (row 0, col 0); K3 = R1C4 (row 0, col 3);
// K6 = R3C5 (row 2, col 4). Require all three throughout a 20 ms window.
bool bootDownloadComboPressed() {
  bool side = false;
  bool k3 = false;
  bool k6 = false;

  digitalWrite(navio::PIN_ROW[0], LOW);
  delayMicroseconds(50);
  side = digitalRead(navio::PIN_COL[0]) == LOW;
  k3 = digitalRead(navio::PIN_COL[3]) == LOW;
  digitalWrite(navio::PIN_ROW[0], HIGH);

  digitalWrite(navio::PIN_ROW[2], LOW);
  delayMicroseconds(50);
  k6 = digitalRead(navio::PIN_COL[4]) == LOW;
  digitalWrite(navio::PIN_ROW[2], HIGH);

  return side && k3 && k6;
}

void checkBootComboForDownload() {
  const uint32_t started = millis();
  while (static_cast<uint32_t>(millis() - started) < 20) {
    if (!bootDownloadComboPressed()) return;
    delay(1);
  }
  navio::enterDownloadMode();
}

bool isTourBoxButtonCode(uint8_t code) {
  switch (code) {
    case 0x00: case 0x01: case 0x02: case 0x03:
    case 0x10: case 0x11: case 0x12: case 0x13:
    case 0x22: case 0x23: case 0x2A:
    case 0x37: case 0x38: case 0x0A:
      return true;
    default:
      return false;
  }
}

// Input events use USB whenever the Run17 CDC endpoint is ready; otherwise
// they use the TourBox BLE FFF1 notification path. Button releases stay on
// the same transport as their corresponding presses.
void enqueueInputEvent(uint8_t payload) {
  const uint8_t code = static_cast<uint8_t>(payload & 0x7F);
  const bool button = isTourBoxButtonCode(code);
  bool usbRoute = tud_cdc_n_ready && tud_cdc_n_ready(0);
  const bool pressed = (payload & 0x80) == 0;

  if (button) {
    if (pressed) {
      g_buttonHeld[code] = true;
      g_buttonUsbRoute[code] = usbRoute;
    } else if (g_buttonHeld[code]) {
      usbRoute = g_buttonUsbRoute[code];
      g_buttonHeld[code] = false;
    }
  }

  if (!usbRoute) {
    (void)g_bleTransport.sendTourBoxEvent(payload);
    return;
  }

  if (g_txQueue == nullptr) return;
  ResponseFrame frame{};
  frame.len = 1;
  frame.data[0] = payload;
  if (xQueueSend(g_txQueue, &frame, 0) != pdTRUE) {
    g_queueFullDrops = g_queueFullDrops + 1;
  }
}

void enqueueButtonEvent(int8_t key, bool pressed) {
  // Confirmed later BLE mapping commit a98e6be: K1/K3 suppressed;
  // K6=Short(03), K9=Tour(2A); all other keys keep their confirmed codes.
  // Run10 confirmed mapping: K1/K3 blocked; K11=Down(0x11), K12=Right(0x13).
  static constexpr int16_t kTourBoxPress[12] = {
      -1, 0x02, -1, 0x22, 0x23, 0x03,
       0x00, 0x10, 0x2A, 0x12, 0x11, 0x13};
  int16_t code = -1;
  switch (key) {
    case -1: code = 0x01; break;  // Side
    case -2: code = 0x37; break;  // central knob press
    case -3: code = 0x38; break;  // large dial press
    case -4: code = 0x0A; break;  // wheel press
    default:
      if (key >= 0 && key < 12) code = kTourBoxPress[static_cast<size_t>(key)];
      break;
  }
  if (code < 0) return;
  if (key >= 0 && key < 12) navio::g_tourboxWifiConfig.setKeyPressed(static_cast<uint8_t>(key), pressed);
  enqueueInputEvent(static_cast<uint8_t>(pressed ? code : (code | 0x80)));
}

void pollButtonScanner() {
  for (uint8_t row = 0; row < 4; ++row) {
    digitalWrite(navio::PIN_ROW[row], LOW);
    delayMicroseconds(50);
    for (size_t i = 0; i < sizeof(kKeyPlacements)/sizeof(kKeyPlacements[0]); ++i) {
      const KeyPlacement& p = kKeyPlacements[i];
      if (p.row != row) continue;
      const bool down = digitalRead(navio::PIN_COL[p.col]) == LOW;
      if (down != g_keyLastSample[i]) {
        g_keyLastSample[i] = down;
        g_keyDebounce[i] = 0;
      } else if (g_keyDebounce[i] < kKeyDebounceSamples) {
        ++g_keyDebounce[i];
        if (g_keyDebounce[i] >= kKeyDebounceSamples && g_keyStable[i] != down) {
          g_keyStable[i] = down;
          enqueueButtonEvent(p.key, down);
        }
      }
    }
    digitalWrite(navio::PIN_ROW[row], HIGH);
    delayMicroseconds(50);
  }
}


void enqueueEncoderEvent(const navio::EncoderEvent& event) {
  static constexpr uint8_t kClockwise[navio::ENC_COUNT] = {
      0x44, 0x4F, 0x49
  };
  static constexpr uint8_t kCounterClockwise[navio::ENC_COUNT] = {
      0x04, 0x0F, 0x09
  };
  const size_t index = static_cast<size_t>(event.id);
  if (index >= navio::ENC_COUNT) return;
  enqueueInputEvent(event.dir > 0 ? kClockwise[index] : kCounterClockwise[index]);
}

void pollEncoderScanner() {
  g_encoders.poll();
  navio::EncoderEvent event{};
  while (g_encoders.next(event)) enqueueEncoderEvent(event);
  const uint16_t dropped = g_encoders.takeDroppedEvents();
  if (dropped) g_queueFullDrops = g_queueFullDrops + dropped;
}

// RX task (core 0, priority 2): reads CDC bytes and feeds the parser. It
// never writes to USB; replies are queued for the TX task.
void rxTask(void*) {
  uint8_t batch[kRxBatchBytes];
  for (;;) {
    const int available = g_cdc.available();
    if (available <= 0) {
      vTaskDelay(pdMS_TO_TICKS(1));
      continue;
    }
    const size_t request =
        static_cast<size_t>(available) > sizeof(batch) ? sizeof(batch)
                                                       : static_cast<size_t>(available);
    const int count = static_cast<int>(g_cdc.read(batch, request));
    if (count <= 0) {
      g_rxReadErrors = g_rxReadErrors + 1;
      vTaskDelay(pdMS_TO_TICKS(1));
      continue;
    }
    for (int i = 0; i < count; ++i) {
      g_rxBytes = g_rxBytes + 1;
      g_parser.feed(batch[i]);
    }
  }
}

// TX task (core 0, priority 1): sole owner of every USB write. Drains the
// unified reply queue, so 0x55 and D5 replies can never overlap on the wire.
void txTask(void*) {
  ResponseFrame frame;
  for (;;) {
    if (xQueueReceive(g_txQueue, &frame, pdMS_TO_TICKS(20)) != pdTRUE) {
      continue;
    }

    TxResult result = kTxOk;
    if (!g_usbStarted) {
      result = kTxDropUsbNotStarted;
    } else {
      const uint32_t startMs = millis();
      size_t sent = 0;
      for (;;) {
        // Run #17: DTR-independent gate. tud_cdc_n_ready(0) is true once the
        // device is configured and both CDC endpoints are open; unlike
        // tud_cdc_n_connected() it does NOT test the DTR line state.
        if (tud_cdc_n_ready(0)) {
          const size_t remaining = frame.len - sent;
          const uint32_t space = tud_cdc_n_write_available(0);
          if (remaining > 0 && space >= remaining) {
            // Space check is mandatory: with DTR=0 the TX FIFO is overwritable,
            // so a write larger than the free space could overwrite the oldest
            // queued bytes while still reporting the full length.
            while (sent < frame.len) {
              const size_t left = frame.len - sent;
              const uint32_t written = tud_cdc_n_write(
                  0, frame.data + sent, static_cast<uint32_t>(left));
              if (written == 0) {
                break;  // nothing accepted; retry until deadline
              }
              sent += written;
            }
          } else if (remaining > 0) {
            // Older bytes are still queued or in flight: ask TinyUSB to drain.
            // A 0 return does not mean data loss (bytes stay in the FIFO).
            (void)tud_cdc_n_write_flush(0);
          }
        }
        if (sent == frame.len) {
          // Kick TX. A 0 return (busy / already drained) is harmless: bytes
          // stay in the FIFO and cdcd_xfer_cb continues them on completion.
          (void)tud_cdc_n_write_flush(0);
          g_txBytes = g_txBytes + static_cast<uint32_t>(sent);
          g_txOk = g_txOk + 1;
          if (frame.len == k55ResponseLen) {
            g_txOk55 = g_txOk55 + 1;
          } else if (frame.len == kD5ResponseLen) {
            g_txOkD5 = g_txOkD5 + 1;
          }
          result = kTxOk;
          break;
        }
        if (static_cast<uint32_t>(millis() - startMs) >= kTxDeadlineMs) {
          // With the space guard, every accepted write fills the whole frame
          // in the same iteration, so sent == 0 whenever the deadline fires.
          if (sent == 0) {
            g_txDropTimeout = g_txDropTimeout + 1;
            result = kTxDropTimeout;
            break;
          }
          // Defensive (unreachable): never truncate a partially queued frame.
          vTaskDelay(pdMS_TO_TICKS(1));
          continue;
        }
        vTaskDelay(pdMS_TO_TICKS(1));
      }
    }

    g_txLastLen = frame.len;
    g_txLastResult = static_cast<uint8_t>(result);
    recordTx(frame, result);
  }
}

// Preserves the confirmed Run #3 / Run #15 USB enumeration sequence
// byte-for-byte (VID/PID/strings/class/power, RX buffer, 115200, timeout).
bool usbBegin() {
  USB.VID(0xC251);
  USB.PID(0x2005);
  USB.manufacturerName("TourBoxTech");
  USB.productName("TourBox NEO");
  USB.serialNumber("NAVIO-NEO-TEST");
  USB.usbClass(0x02);
  USB.usbSubClass(0x00);
  USB.usbProtocol(0x00);
  USB.usbPower(100);

  // Prevent host DTR/RTS toggles from invoking the ESP32 bootloader reset path.
  g_cdc.enableReboot(false);
  g_cdc.setRxBufferSize(256);
  g_cdc.setTxTimeoutMs(kTxTimeoutMs);  // bound worst-case write() wait
  g_cdc.begin(115200);
  return USB.begin();
}

}  // namespace

void setup() {
  beginButtonScanner();
  checkBootComboForDownload();
  g_encoders.begin();
  showBootStage(kStageEnterSetup);
  g_usbStarted = usbBegin();
  showBootStage(kStageUsbBeginReturned);

  // Start TourBox BLE only after the Run17 USB initialization has completed.
  g_bleTransport.begin();
  navio::g_tourboxWifiConfig.begin();

  g_parser.reset();
  g_txQueue = xQueueCreate(kTxQueueDepth, sizeof(ResponseFrame));
  if (g_txQueue != nullptr) {
    xTaskCreatePinnedToCore(rxTask, "run16_rx", kRxTaskStack, nullptr,
                            kRxTaskPriority, &g_rxTaskHandle, kAppTaskCore);
    xTaskCreatePinnedToCore(txTask, "run16_tx", kTxTaskStack, nullptr,
                            kTxTaskPriority, &g_txTaskHandle, kAppTaskCore);
  } else {
    g_queueFullDrops = g_queueFullDrops + 1;
  }
  showBootStage(kStageTasksStarted);
}

// Application main loop only handles the non-blocking RGB status display.
// It performs no USB I/O and never participates in enumeration or transfers.
void loop() {
  g_bleTransport.poll();
  navio::g_tourboxWifiConfig.poll();
  pollButtonScanner();
  pollEncoderScanner();
  static uint32_t lastLedMs = 0;
  static uint32_t lastTxOk = 0;
  static uint32_t lastTxAtMs = 0;
  static bool blinkOn = false;

  const uint32_t now = millis();
  const uint32_t txOk = g_txOk;
  if (txOk != lastTxOk) {
    lastTxOk = txOk;
    lastTxAtMs = now;
  }

  if (now - lastLedMs >= 250) {
    lastLedMs = now;
    if (!g_usbStarted) {
      blinkOn = !blinkOn;
      setLed(blinkOn ? 96 : 0, 0, 0);  // red blink: USB.begin() failed
    } else if (errorCount() != 0) {
      blinkOn = !blinkOn;
      setLed(blinkOn ? 96 : 0, 0, 0);  // red blink: error counter non-zero
    } else if (now - lastTxAtMs < 1000) {
      blinkOn = !blinkOn;
      setLed(0, blinkOn ? 24 : 4, 0);  // green: reply delivered to host
    } else {
      blinkOn = !blinkOn;
      setLed(blinkOn ? 64 : 0, blinkOn ? 32 : 0, 0);  // yellow: waiting for host
    }
  }
  delay(1);
}

#endif  // NAVIO_RUN16_CDC_HANDSHAKE
