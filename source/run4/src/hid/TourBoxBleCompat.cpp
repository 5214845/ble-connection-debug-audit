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
    (void)connInfo;
    if (!s_compat || !characteristic) return;
    std::string value = characteristic->getValue();
    s_compat->onWriteFromGatt(reinterpret_cast<const uint8_t*>(value.data()), value.size());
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
  service->start();

  Serial.println("[TourBox] FFF0 service ready (FFF1 notify, FFF2 write, FFF5 notify)");
  return true;
}

void TourBoxBleCompat::onConnected() {
  // Session state is cleared on disconnect. Do not clear it here: NimBLE may
  // deliver FFF1 subscription / FFF2 write callbacks before the main loop
  // drains its queued Connect event.
  connected_ = true;
  Serial.println("[TourBox] connection accepted");
}

void TourBoxBleCompat::onDisconnected() {
  connected_ = false;
  notifyEnabled_ = false;
  fff5NotifyEnabled_ = false;
  unlocked_ = false;
  configured_ = false;
  for (bool& seen : configSeen_) seen = false;
}

void TourBoxBleCompat::onNotifySubscription(NimBLEConnInfo& connInfo, uint16_t subValue) {
  connected_ = true;
  notifyEnabled_ = (subValue & 0x0001U) != 0;
  Serial.printf("[TourBox] FFF1 notify %s (CCCD=%04X)\n",
                notifyEnabled_ ? "enabled" : "disabled", subValue);
  if (subscribeHandler_) subscribeHandler_(connInfo, subValue);
}

void TourBoxBleCompat::onFff5NotifySubscription(NimBLEConnInfo& connInfo, uint16_t subValue) {
  (void)connInfo;
  connected_ = true;
  fff5NotifyEnabled_ = (subValue & 0x0001U) != 0;
  Serial.printf("[TourBox] FFF5 notify %s (CCCD=%04X)\\n",
                fff5NotifyEnabled_ ? "enabled" : "disabled", subValue);
}

void TourBoxBleCompat::onWriteFromGatt(const uint8_t* data, size_t length) {
  connected_ = true;
  if (!data || length == 0) {
    Serial.println("[TourBox] ignored empty FFF2 write");
    return;
  }
  Serial.print("[TourBox] FFF2 RX len=");
  Serial.print(length);
  Serial.print(" data=");
  printHex(data, length);
  Serial.println();
  handleWrite_(data, length);
}

bool TourBoxBleCompat::sendNotify_(const uint8_t* data, size_t length, const char* label) {
  if (!connected_ || !notifyEnabled_ || !notifyCharacteristic_) {
    Serial.printf("[TourBox] FFF1 TX skipped (%s): connected=%u notify=%u\n",
                  label, connected_, notifyEnabled_);
    return false;
  }
  notifyCharacteristic_->setValue(data, length);
  bool ok = notifyCharacteristic_->notify();
  Serial.printf("[TourBox] FFF1 TX %s len=%u ok=%u data=",
                label, static_cast<unsigned>(length), static_cast<unsigned>(ok));
  printHex(data, length);
  Serial.println();
  return ok;
}

bool TourBoxBleCompat::sendEvent(uint8_t payload) {
  if (!configured_) {
    Serial.printf("[TourBox] input 0x%02X suppressed: protocol not ready\n", payload);
    return false;
  }
  return sendNotify_(&payload, 1, "input-event");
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
  bool unlock = length == sizeof(kUnlockCommand) &&
                memcmp(data, kUnlockCommand, sizeof(kUnlockCommand)) == 0;
  if (unlock) {
    unlocked_ = true;
    configured_ = false;
    for (bool& seen : configSeen_) seen = false;
    Serial.println("[TourBox] unlock command accepted (static prototype response)");
    sendNotify_(kUnlockResponse, sizeof(kUnlockResponse), "unlock-response");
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
        configured_ = true;
        Serial.println("[TourBox] initialization gate open; input notifications enabled");
      }
    } else {
      Serial.printf("[TourBox] duplicate %s\n", kConfigChunks[i].label);
    }
    return;
  }

  Serial.println("[TourBox] unknown FFF2 command");
}

}  // namespace navio
