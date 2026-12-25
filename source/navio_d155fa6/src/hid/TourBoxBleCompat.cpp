#include "hid/TourBoxBleCompat.h"

#include <Arduino.h>

#include <string>
#include <cstring>

namespace navio {
namespace {

constexpr char kServiceUuid[] = "0000fff0-0000-1000-8000-00805f9b34fb";
constexpr char kNotifyUuid[]  = "0000fff1-0000-1000-8000-00805f9b34fb";
constexpr char kWriteUuid[]   = "0000fff2-0000-1000-8000-00805f9b34fb";
constexpr char kSecondNotifyUuid[] = "0000fff5-0000-1000-8000-00805f9b34fb";

constexpr uint8_t kUnlockCommand[] = {0x55, 0x00, 0x07, 0x88, 0x94, 0x00, 0x1a, 0xfe};

// Known-good 26-byte response documented by AndyCappDev/tuxbox from a
// Windows BLE capture of a TourBox Elite. This replaces the prototype's
// speculative final byte (0x03) with the captured value (0x02). Elite Plus
// parity still needs an on-device Console test.
constexpr uint8_t kUnlockResponse[] = {
    0x07, 0xca, 0x31, 0x78, 0x1b, 0xb2, 0xb5, 0xdb, 0x1d, 0xd5, 0x6c, 0x07, 0xf0,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x03, 0x02, 0x04, 0x00, 0x00
};

struct ConfigChunk {
  const uint8_t* bytes;
  size_t length;
  const char* label;
};

constexpr uint8_t kConfig1[] = {
    0xb5, 0x00, 0x5d, 0x04, 0x00, 0x05, 0x00, 0x06, 0x00, 0x07,
    0x00, 0x08, 0x00, 0x09, 0x00, 0x0b, 0x00, 0x0c, 0x00, 0x0d};
constexpr uint8_t kConfig2[] = {
    0x00, 0x0e, 0x00, 0x0f, 0x00, 0x26, 0x00, 0x27, 0x00, 0x28,
    0x00, 0x29, 0x00, 0x3b, 0x00, 0x3c, 0x00, 0x3d, 0x00, 0x3e};
constexpr uint8_t kConfig3[] = {
    0x00, 0x3f, 0x00, 0x40, 0x00, 0x41, 0x00, 0x42, 0x00, 0x43,
    0x00, 0x44, 0x00, 0x45, 0x00, 0x46, 0x00, 0x47, 0x00, 0x48};
constexpr uint8_t kConfig4[] = {
    0x00, 0x49, 0x00, 0x4a, 0x00, 0x4b, 0x00, 0x4c, 0x00, 0x4d,
    0x00, 0x4e, 0x00, 0x4f, 0x00, 0x50, 0x00, 0x51, 0x00, 0x52};
constexpr uint8_t kConfig5[] = {
    0x00, 0x53, 0x00, 0x54, 0x00, 0xa8, 0x00, 0xa9, 0x00, 0xaa, 0x00, 0xab, 0x00, 0xfe};

constexpr ConfigChunk kConfigChunks[] = {
    {kConfig1, sizeof(kConfig1), "CFG1"},
    {kConfig2, sizeof(kConfig2), "CFG2"},
    {kConfig3, sizeof(kConfig3), "CFG3"},
    {kConfig4, sizeof(kConfig4), "CFG4"},
    {kConfig5, sizeof(kConfig5), "CFG5"},
};

TourBoxBleCompat* s_compat = nullptr;
uint32_t s_55Count = 0;
uint32_t s_75Count = 0;
uint32_t s_c5Count = 0;
uint32_t s_unknownCount = 0;

class NotifyCallbacks final : public NimBLECharacteristicCallbacks {
 public:
  void onSubscribe(NimBLECharacteristic* characteristic, NimBLEConnInfo& connInfo,
                   uint16_t subValue) override {
    (void)characteristic;
    (void)connInfo;
    if (s_compat) s_compat->onNotifySubscription(connInfo, subValue);
  }
};

class Fff5NotifyCallbacks final : public NimBLECharacteristicCallbacks {
 public:
  void onSubscribe(NimBLECharacteristic* characteristic, NimBLEConnInfo& connInfo,
                   uint16_t subValue) override {
    (void)characteristic;
    if (s_compat) s_compat->onFff5NotifySubscription(connInfo, subValue);
  }
};

class WriteCallbacks final : public NimBLECharacteristicCallbacks {
 public:
  void onWrite(NimBLECharacteristic* characteristic, NimBLEConnInfo& connInfo) override {
    if (!s_compat || !characteristic) return;
    std::string value = characteristic->getValue();
    s_compat->onWriteFromGatt(connInfo.getConnHandle(), reinterpret_cast<const uint8_t*>(value.data()), value.size());
  }
};

static NotifyCallbacks s_notifyCallbacks;
static Fff5NotifyCallbacks s_fff5NotifyCallbacks;
static WriteCallbacks s_writeCallbacks;

void printHex(const uint8_t* data, size_t length) {
  for (size_t i = 0; i < length; ++i) {
    if (i) Serial.print(' ');
    if (data[i] < 0x10) Serial.print('0');
    Serial.print(data[i], HEX);
  }
}

}  // namespace

bool TourBoxBleCompat::begin(NimBLEServer* server, SubscribeHandler subscribeHandler) {
  server_ = server;
  subscribeHandler_ = subscribeHandler;
  if (!server) {
    Serial.println("[TourBox] cannot create FFF0 service: NimBLEServer is null");
    return false;
  }

  s_compat = this;
  NimBLEService* service = server->createService(kServiceUuid);
  if (!service) {
    Serial.println("[TourBox] FFF0 service creation failed");
    return false;
  }

  notifyCharacteristic_ = service->createCharacteristic(
      kNotifyUuid, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
  writeCharacteristic_ = service->createCharacteristic(
      kWriteUuid, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  fff5NotifyCharacteristic_ = service->createCharacteristic(
      kSecondNotifyUuid, NIMBLE_PROPERTY::NOTIFY);
  if (!notifyCharacteristic_ || !writeCharacteristic_ || !fff5NotifyCharacteristic_) {
    Serial.println("[TourBox] FFF1/FFF2/FFF5 characteristic creation failed");
    return false;
  }

  notifyCharacteristic_->setCallbacks(&s_notifyCallbacks);
  writeCharacteristic_->setCallbacks(&s_writeCallbacks);
  fff5NotifyCharacteristic_->setCallbacks(&s_fff5NotifyCallbacks);
  notifyCharacteristic_->setValue(reinterpret_cast<const uint8_t*>(""), 0);
  gattEventQueue_ = xQueueCreate(32, sizeof(GattEvent));
  protocolTxQueue_ = xQueueCreate(8, sizeof(NotifyFrame));
  inputTxQueue_ = xQueueCreate(24, sizeof(NotifyFrame));
  // Holds up to 24 pending frames plus their completion/invalidation outcomes.
  inputResultQueue_ = xQueueCreate(48, sizeof(TourBoxInputTxResult));
  if (!gattEventQueue_ || !protocolTxQueue_ || !inputTxQueue_ || !inputResultQueue_) {
    Serial.println("[TourBox] FFF1 TX queue allocation failed");
    return false;
  }

  service->start();

  Serial.println("[TourBox] FFF0 service ready (FFF1 notify, FFF2 write, FFF5 notify)");
  return true;
}

void TourBoxBleCompat::requestRecovery() {
  bool expected = false;
  if (!recoveryRequested_.compare_exchange_strong(expected, true, std::memory_order_acq_rel,
                                                   std::memory_order_acquire)) return;
  sessionEpoch_.fetch_add(1, std::memory_order_acq_rel);
  sessionResetPending_.store(true, std::memory_order_release);
  inputInvalidationPending_.store(true, std::memory_order_release);
  activeConnHandle_.store(0xFFFF, std::memory_order_release);
  connected_.store(false, std::memory_order_release);
  notifyEnabled_.store(false, std::memory_order_release);
  configured_.store(false, std::memory_order_release);
}

void TourBoxBleCompat::postGattEvent_(const GattEvent& event) {
  if (recoveryRequested_.load(std::memory_order_acquire)) {
    droppedGattEvents_.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  if (!gattEventQueue_ || xQueueSend(gattEventQueue_, &event, 0) != pdTRUE) {
    droppedGattEvents_.fetch_add(1, std::memory_order_relaxed);
    requestRecovery();
    Serial.printf("[TourBox] GATT event queue overflow; unified recovery requested type=%u handle=%u\n",
                  static_cast<unsigned>(event.type), event.connHandle);
  }
}

void TourBoxBleCompat::onConnected(uint16_t connHandle) {
  if (recoveryRequested_.load(std::memory_order_acquire)) return;
  activeConnHandle_.store(connHandle, std::memory_order_release);
  sessionEpoch_.fetch_add(1, std::memory_order_acq_rel);
  sessionResetPending_.store(true, std::memory_order_release);
  inputInvalidationPending_.store(true, std::memory_order_release);
  connected_.store(false, std::memory_order_release);
  notifyEnabled_.store(false, std::memory_order_release);
  configured_.store(false, std::memory_order_release);
  GattEvent event{}; event.type = GattEventType::Connect; event.connHandle = connHandle;
  event.generation = sessionEpoch_.load(std::memory_order_acquire); postGattEvent_(event);
}
void TourBoxBleCompat::onDisconnected(uint16_t connHandle) {
  if (recoveryRequested_.load(std::memory_order_acquire)) return;
  uint16_t expected = connHandle;
  if (activeConnHandle_.compare_exchange_strong(expected, 0xFFFF, std::memory_order_acq_rel, std::memory_order_acquire)) {
    sessionEpoch_.fetch_add(1, std::memory_order_acq_rel);
    sessionResetPending_.store(true, std::memory_order_release);
    inputInvalidationPending_.store(true, std::memory_order_release);
    connected_.store(false, std::memory_order_release);
    notifyEnabled_.store(false, std::memory_order_release);
    configured_.store(false, std::memory_order_release);
  }
  GattEvent event{}; event.type = GattEventType::Disconnect; event.connHandle = connHandle;
  event.generation = sessionEpoch_.load(std::memory_order_acquire); postGattEvent_(event);
}
void TourBoxBleCompat::onNotifySubscription(NimBLEConnInfo& connInfo, uint16_t subValue) {
  const uint16_t handle = connInfo.getConnHandle();
  if (recoveryRequested_.load(std::memory_order_acquire) || activeConnHandle_.load(std::memory_order_acquire) != handle) return;
  if (subscribeHandler_) subscribeHandler_(connInfo, subValue);
  GattEvent event{}; event.type = GattEventType::NotifySubscription; event.connHandle = handle; event.subValue = subValue;
  event.generation = sessionEpoch_.load(std::memory_order_acquire); postGattEvent_(event);
}
void TourBoxBleCompat::onFff5NotifySubscription(NimBLEConnInfo& connInfo, uint16_t subValue) {
  const uint16_t handle = connInfo.getConnHandle();
  if (recoveryRequested_.load(std::memory_order_acquire) || activeConnHandle_.load(std::memory_order_acquire) != handle) return;
  GattEvent event{}; event.type = GattEventType::Fff5Subscription; event.connHandle = handle; event.subValue = subValue;
  event.generation = sessionEpoch_.load(std::memory_order_acquire); postGattEvent_(event);
}
void TourBoxBleCompat::onWriteFromGatt(uint16_t connHandle, const uint8_t* data, size_t length) {
  if (!data || length == 0 || length > sizeof(GattEvent::data) || recoveryRequested_.load(std::memory_order_acquire) || activeConnHandle_.load(std::memory_order_acquire) != connHandle) return;
  GattEvent event{}; event.type = GattEventType::Write; event.connHandle = connHandle;
  event.length = static_cast<uint8_t>(length); memcpy(event.data, data, length);
  event.generation = sessionEpoch_.load(std::memory_order_acquire); postGattEvent_(event);
}
void TourBoxBleCompat::resetSession_() {
  sessionEpoch_.fetch_add(1, std::memory_order_acq_rel);
  sessionResetPending_.store(true, std::memory_order_release);
  inputInvalidationPending_.store(true, std::memory_order_release);
  notifyEnabled_.store(false, std::memory_order_release);
  fff5NotifyEnabled_ = false; unlocked_ = false;
  configured_.store(false, std::memory_order_release);
  for (bool& seen : configSeen_) seen = false;
}
void TourBoxBleCompat::resetSessionStateForConnect_() {
  // onConnected() already advanced the generation before queuing this event.
  notifyEnabled_.store(false, std::memory_order_release);
  fff5NotifyEnabled_ = false; unlocked_ = false;
  configured_.store(false, std::memory_order_release);
  for (bool& seen : configSeen_) seen = false;
  connected_.store(true, std::memory_order_release);
  Serial.println("[TourBox] connection accepted");
}
void TourBoxBleCompat::processGattWrite_(const uint8_t* data, size_t length) {
  if (!data || length == 0) return;
  if (data[0] == 0xc5) {
    Serial.printf("[TourBox][DIAG] FFF2 RX C5 len=%u header=", static_cast<unsigned>(length));
    printHex(data, length < 3 ? length : 3);
    if (length > 3) Serial.print(" body=<redacted>");
    Serial.println();
  } else {
    Serial.printf("[TourBox][DIAG] FFF2 RX len=%u data=", static_cast<unsigned>(length));
    printHex(data, length); Serial.println();
  }
  handleWrite_(data, length);
}

bool TourBoxBleCompat::enqueueProtocolNotify_(const uint8_t* data, size_t length,
                                                  const char* label) {
  if (!data || length == 0 || length > sizeof(NotifyFrame::data) ||
      recoveryRequested_.load(std::memory_order_acquire) || !protocolTxQueue_) {
    Serial.printf("[TourBox] FFF1 protocol TX rejected (%s) len=%u\n",
                  label, static_cast<unsigned>(length));
    return false;
  }
  NotifyFrame frame{};
  frame.length = static_cast<uint8_t>(length);
  memcpy(frame.data, data, length);
  frame.inputEvent = false;
  frame.sessionEpoch = sessionEpoch_.load(std::memory_order_acquire);
  if (xQueueSend(protocolTxQueue_, &frame, 0) != pdTRUE) {
    Serial.printf("[TourBox] FFF1 protocol TX queue full (%s)\n", label);
    return false;
  }
  return true;
}

bool TourBoxBleCompat::notifyNow_(const NotifyFrame& frame) {
  if (recoveryRequested_.load(std::memory_order_acquire) ||
      frame.sessionEpoch != sessionEpoch_.load(std::memory_order_acquire) ||
      activeConnHandle_.load(std::memory_order_acquire) == 0xFFFF ||
      !connected_ || !notifyEnabled_ || !notifyCharacteristic_) return false;
  bool expected = false;
  if (!notifyInFlight_.compare_exchange_strong(expected, true, std::memory_order_acq_rel,
                                                std::memory_order_acquire)) return false;
  if (recoveryRequested_.load(std::memory_order_acquire) ||
      frame.sessionEpoch != sessionEpoch_.load(std::memory_order_acquire) ||
      activeConnHandle_.load(std::memory_order_acquire) == 0xFFFF ||
      !connected_.load(std::memory_order_acquire) || !notifyEnabled_.load(std::memory_order_acquire)) {
    notifyInFlight_.store(false, std::memory_order_release);
    return false;
  }
  notifyCharacteristic_->setValue(frame.data, frame.length);
  const bool ok = notifyCharacteristic_->notify();
  notifyInFlight_.store(false, std::memory_order_release);
  Serial.printf("[TourBox] FFF1 TX %s len=%u ok=%u data=",
                frame.inputEvent ? "input-event" : "protocol",
                static_cast<unsigned>(frame.length), static_cast<unsigned>(ok));
  printHex(frame.data, frame.length);
  Serial.println();
  return ok;
}

void TourBoxBleCompat::poll() {
  // BleTransport owns peer teardown. During recovery only invalidate input
  // outcomes; no GATT command processing or FFF1 Notify may continue.
  if (recoveryRequested_.load(std::memory_order_acquire)) {
    if (inputInvalidationPending_.exchange(false, std::memory_order_acq_rel)) invalidateInputEvents_();
    return;
  }

  GattEvent event{};
  while (gattEventQueue_ && xQueueReceive(gattEventQueue_, &event, 0) == pdTRUE) {
    // Do not execute a queued FFF2 command or apply stale CCCD state after a
    // callback has declared the event history incomplete.
    if (recoveryRequested_.load(std::memory_order_acquire)) break;
    if (event.generation != sessionEpoch_.load(std::memory_order_acquire)) continue;
    const uint16_t active = activeConnHandle_.load(std::memory_order_acquire);
    if (event.type == GattEventType::Connect) { if (active == event.connHandle) resetSessionStateForConnect_(); continue; }
    if (event.type == GattEventType::Disconnect) { if (active == 0xFFFF || active == event.connHandle) { connected_.store(false, std::memory_order_release); resetSession_(); } continue; }
    if (active != event.connHandle || !connected_.load(std::memory_order_acquire)) continue;
    if (event.type == GattEventType::NotifySubscription) { const bool enabled = (event.subValue & 1U) != 0; notifyEnabled_.store(enabled, std::memory_order_release); if (!enabled) resetSession_(); }
    else if (event.type == GattEventType::Fff5Subscription) fff5NotifyEnabled_ = (event.subValue & 1U) != 0;
    else if (event.type == GattEventType::Write) processGattWrite_(event.data, event.length);
  }
  if (inputInvalidationPending_.exchange(false, std::memory_order_acq_rel)) {
    invalidateInputEvents_();
  }

  // Purge protocol replies belonging to an earlier connection/CCCD session.
  // Keep the protocol queue independent from input invalidation and overflow.
  if (protocolTxQueue_) {
    NotifyFrame stale{};
    while (xQueuePeek(protocolTxQueue_, &stale, 0) == pdTRUE &&
           stale.sessionEpoch != sessionEpoch_.load(std::memory_order_acquire)) {
      NotifyFrame discarded{};
      (void)xQueueReceive(protocolTxQueue_, &discarded, 0);
    }
  }

  // A producer can race with the first invalidation drain. Epoch validation
  // catches any old-session input inserted after that drain completed.
  if (inputTxQueue_ && inputResultQueue_) {
    NotifyFrame stale{};
    while (xQueuePeek(inputTxQueue_, &stale, 0) == pdTRUE &&
           stale.sessionEpoch != sessionEpoch_.load(std::memory_order_acquire)) {
      TourBoxInputTxResult result{stale.eventId, stale.data[0], stale.buttonEvent, false};
      if (xQueueSend(inputResultQueue_, &result, 0) != pdTRUE) break;
      NotifyFrame discarded{};
      (void)xQueueReceive(inputTxQueue_, &discarded, 0);
    }
  }

  if (!connected_ || !notifyEnabled_ || !notifyCharacteristic_) return;

  NotifyFrame frame{};
  bool haveFrame = false;
  QueueHandle_t source = nullptr;
  if (preferProtocolTx_) {
    if (xQueuePeek(protocolTxQueue_, &frame, 0) == pdTRUE) {
      haveFrame = true;
      source = protocolTxQueue_;
      preferProtocolTx_ = false;
    } else if (xQueuePeek(inputTxQueue_, &frame, 0) == pdTRUE) {
      haveFrame = true;
      source = inputTxQueue_;
      preferProtocolTx_ = true;
    }
  } else {
    if (xQueuePeek(inputTxQueue_, &frame, 0) == pdTRUE) {
      haveFrame = true;
      source = inputTxQueue_;
      preferProtocolTx_ = true;
    } else if (xQueuePeek(protocolTxQueue_, &frame, 0) == pdTRUE) {
      haveFrame = true;
      source = protocolTxQueue_;
      preferProtocolTx_ = false;
    }
  }
  if (!haveFrame || !source) return;

  // Peek first and remove only after Notify succeeds. A failed Notify therefore
  // remains queued without a remove/requeue race against concurrent producers.
  if (notifyNow_(frame)) {
    if (frame.inputEvent && inputResultQueue_) {
      // Publish the outcome before removing the input FIFO head. The TX-task
      // route barrier can therefore never observe an empty queue without its
      // matching completion record.
      TourBoxInputTxResult result{frame.eventId, frame.data[0], frame.buttonEvent, true};
      (void)xQueueSend(inputResultQueue_, &result, portMAX_DELAY);
    }
    NotifyFrame completed{};
    (void)xQueueReceive(source, &completed, 0);
  }
}

void TourBoxBleCompat::invalidateInputEvents_() {
  if (!inputTxQueue_ || !inputResultQueue_) return;
  NotifyFrame pending{};
  while (xQueuePeek(inputTxQueue_, &pending, 0) == pdTRUE) {
    TourBoxInputTxResult result{pending.eventId, pending.data[0], pending.buttonEvent, false};
    // Publish invalidation before removing the queue head so the route
    // coordinator always sees pending input or its pending outcome.
    if (xQueueSend(inputResultQueue_, &result, 0) != pdTRUE) {
      inputInvalidationPending_.store(true, std::memory_order_release);
      break;
    }
    NotifyFrame discarded{};
    (void)xQueueReceive(inputTxQueue_, &discarded, 0);
  }
}

bool TourBoxBleCompat::finishRecovery() {
  if (!recoveryRequested_.load(std::memory_order_acquire) ||
      notifyInFlight_.load(std::memory_order_acquire) ||
      (server_ && server_->getConnectedCount() != 0)) return false;
  GattEvent staleGatt{};
  while (gattEventQueue_ && xQueueReceive(gattEventQueue_, &staleGatt, 0) == pdTRUE) {}
  NotifyFrame staleProtocol{};
  while (protocolTxQueue_ && xQueueReceive(protocolTxQueue_, &staleProtocol, 0) == pdTRUE) {}
  if (inputInvalidationPending_.exchange(false, std::memory_order_acq_rel)) invalidateInputEvents_();
  if (inputTxQueue_ && uxQueueMessagesWaiting(inputTxQueue_) != 0) {
    inputInvalidationPending_.store(true, std::memory_order_release);
    return false;
  }
  if (inputInvalidationPending_.load(std::memory_order_acquire)) return false;
  activeConnHandle_.store(0xFFFF, std::memory_order_release);
  connected_.store(false, std::memory_order_release);
  notifyEnabled_.store(false, std::memory_order_release);
  configured_.store(false, std::memory_order_release);
  const uint32_t dropped = droppedGattEvents_.exchange(0, std::memory_order_relaxed);
  Serial.printf("[TourBox] unified recovery complete; dropped_gatt=%lu\n",
                static_cast<unsigned long>(dropped));
  recoveryRequested_.store(false, std::memory_order_release);
  return true;
}

bool TourBoxBleCompat::takeEventResult(TourBoxInputTxResult& result) {
  return inputResultQueue_ && xQueueReceive(inputResultQueue_, &result, 0) == pdTRUE;
}

bool TourBoxBleCompat::takeSessionReset() {
  return sessionResetPending_.exchange(false, std::memory_order_acq_rel);
}

size_t TourBoxBleCompat::pendingInputEvents() const {
  return inputTxQueue_ ? uxQueueMessagesWaiting(inputTxQueue_) : 0;
}

size_t TourBoxBleCompat::pendingEventResults() const {
  return inputResultQueue_ ? uxQueueMessagesWaiting(inputResultQueue_) : 0;
}

bool TourBoxBleCompat::sendEvent(uint32_t id, uint8_t payload, bool buttonEvent) {
  // Capture the session before checking readiness. If the session changes
  // between this snapshot and queue insertion, poll() will reject this frame
  // as stale instead of treating it as belonging to the replacement session.
  const uint32_t eventSessionEpoch = sessionEpoch_.load(std::memory_order_acquire);
  if (recoveryRequested_.load(std::memory_order_acquire) || !inputReady()) {
    Serial.printf("[TourBox] input 0x%02X suppressed: protocol not ready\n", payload);
    return false;
  }
  if (!inputTxQueue_) return false;
  NotifyFrame frame{};
  frame.eventId = id;
  frame.length = 1;
  frame.data[0] = payload;
  frame.inputEvent = true;
  frame.buttonEvent = buttonEvent;
  frame.sessionEpoch = eventSessionEpoch;
  if (xQueueSend(inputTxQueue_, &frame, 0) != pdTRUE) {
    Serial.printf("[TourBox] FFF1 input TX queue full payload=%02X\n", payload);
    return false;
  }
  return true;
}

bool TourBoxBleCompat::isHapticByteOffset_(size_t offset) const {
  // The source prototype ignored every even offset from 4 through 92
  // because those bytes appeared to vary with haptic settings.
  return offset >= 4 && offset <= 92 && (offset % 2 == 0);
}

bool TourBoxBleCompat::matchesConfigChunk_(const uint8_t* data, size_t length,
                                            size_t index) const {
  if (!data || index >= 5 || length != kConfigChunks[index].length) return false;
  size_t start = 0;
  for (size_t i = 0; i < index; ++i) start += kConfigChunks[i].length;
  for (size_t i = 0; i < length; ++i) {
    if (isHapticByteOffset_(start + i)) continue;
    if (data[i] != kConfigChunks[index].bytes[i]) return false;
  }
  return true;
}

void TourBoxBleCompat::handleWrite_(const uint8_t* data, size_t length) {
  if (!data || length == 0) return;

  // Windows BLE 55 path: preserve the existing command and response bytes.
  if (data[0] == 0x55) {
    ++s_55Count;
    const bool unlock = length == sizeof(kUnlockCommand) &&
                        memcmp(data, kUnlockCommand, sizeof(kUnlockCommand)) == 0;
    if (!unlock) {
      Serial.printf("[TourBox][DIAG] Windows 55 malformed/unsupported len=%u count=%lu\n",
                    static_cast<unsigned>(length), static_cast<unsigned long>(s_55Count));
      return;
    }

    unlocked_ = true;
    configured_ = false;
    for (bool& seen : configSeen_) seen = false;
    Serial.printf("[TourBox][DIAG] Windows 55 accepted count=%lu; response_len=%u\n",
                  static_cast<unsigned long>(s_55Count),
                  static_cast<unsigned>(sizeof(kUnlockResponse)));
    if (!enqueueProtocolNotify_(kUnlockResponse, sizeof(kUnlockResponse), "unlock-response")) {
      Serial.println("[TourBox] unlock response could not be queued");
    }
    return;
  }

  // Android BLE 75 path: classify known framing only. No fabricated 0007
  // response is sent until the Android Native-derived fields are understood.
  if (data[0] == 0x75) {
    ++s_75Count;
    const bool discoveryRequest =
        length == 6 && data[1] == 0x00 && data[2] == 0x05 &&
        data[3] == 0x00 && data[4] == 0x07 && data[5] == 0xfe;
    const bool complete0007 =
        length == 34 && data[1] == 0x00 && data[2] == 0x07 &&
        data[3] == 0x00 && data[4] == 0x07 &&
        data[5] == 0x00 && data[6] == 0x1a && data[7] == 0xfe;

    if (discoveryRequest) {
      Serial.printf("[TourBox][DIAG] Android 75 discovery request complete len=6 count=%lu; response not implemented\n",
                    static_cast<unsigned long>(s_75Count));
    } else if (complete0007) {
      Serial.printf("[TourBox][DIAG] Android 75 0007 frame complete len=34 body_len=26 count=%lu; response withheld (Native fields unresolved)\n",
                    static_cast<unsigned long>(s_75Count));
    } else if (length < 8) {
      Serial.printf("[TourBox][DIAG] Android 75 short/incomplete write len=%u count=%lu; no fragment reassembly\n",
                    static_cast<unsigned>(length), static_cast<unsigned long>(s_75Count));
    } else {
      Serial.printf("[TourBox][DIAG] Android 75 unrecognized frame len=%u count=%lu\n",
                    static_cast<unsigned>(length), static_cast<unsigned long>(s_75Count));
    }
    return;
  }

  // Android C5 lifecycle/authentication path: identify the message type,
  // but never echo or log its payload and never claim authentication success.
  if (data[0] == 0xc5) {
    ++s_c5Count;
    if (length >= 3) {
      Serial.printf("[TourBox][DIAG] Android C5 message type=%02X %02X len=%u count=%lu; payload redacted, no response\n",
                    data[1], data[2], static_cast<unsigned>(length),
                    static_cast<unsigned long>(s_c5Count));
    } else {
      Serial.printf("[TourBox][DIAG] Android C5 short header len=%u count=%lu\n",
                    static_cast<unsigned>(length), static_cast<unsigned long>(s_c5Count));
    }
    return;
  }

  for (size_t i = 0; i < 5; ++i) {
    if (!matchesConfigChunk_(data, length, i)) continue;
    if (!unlocked_) {
      Serial.printf("[TourBox] %s received before unlock; not accepted\n", kConfigChunks[i].label);
      return;
    }
    if (!configSeen_[i]) {
      configSeen_[i] = true;
      unsigned count = 0;
      for (bool seen : configSeen_) if (seen) ++count;
      Serial.printf("[TourBox] %s accepted (%u/5)\n", kConfigChunks[i].label, count);
      if (count == 5) {
        configured_.store(true, std::memory_order_release);
        Serial.println("[TourBox] initialization gate open; input notifications enabled");
      }
    } else {
      Serial.printf("[TourBox] duplicate %s\n", kConfigChunks[i].label);
    }
    return;
  }

  ++s_unknownCount;
  Serial.printf("[TourBox][DIAG] unknown FFF2 command first=%02X len=%u count=%lu\n",
                data[0], static_cast<unsigned>(length),
                static_cast<unsigned long>(s_unknownCount));
}

}  // namespace navio
