#pragma once

#include <NimBLEDevice.h>
#include <stdint.h>
#include <stddef.h>

namespace navio {

// Experimental FFF0/FFF1/FFF2 TourBox BLE compatibility layer.
// It attaches to Navio Chron's existing NimBLEServer; it never initializes NimBLE itself.
class TourBoxBleCompat {
 public:
  using SubscribeHandler = void (*)(NimBLEConnInfo&, uint16_t);
  bool begin(NimBLEServer* server, SubscribeHandler subscribeHandler);
  void onConnected();
  void onDisconnected();
  bool sendEvent(uint8_t payload);
  void onNotifySubscription(NimBLEConnInfo& connInfo, uint16_t subValue);
  void onFff5NotifySubscription(NimBLEConnInfo& connInfo, uint16_t subValue);
  void onWriteFromGatt(const uint8_t* data, size_t length);
  bool ready() const { return configured_; }
  bool notifyEnabled() const { return notifyEnabled_; }

 private:
  void handleWrite_(const uint8_t* data, size_t length);
  bool sendNotify_(const uint8_t* data, size_t length, const char* label);
  bool matchesConfigChunk_(const uint8_t* data, size_t length, size_t index) const;
  bool isHapticByteOffset_(size_t offset) const;

  SubscribeHandler subscribeHandler_ = nullptr;
  NimBLECharacteristic* notifyCharacteristic_ = nullptr;
  NimBLECharacteristic* writeCharacteristic_ = nullptr;
  NimBLECharacteristic* fff5NotifyCharacteristic_ = nullptr;
  bool connected_ = false;
  bool notifyEnabled_ = false;
  bool fff5NotifyEnabled_ = false;
  bool unlocked_ = false;
  bool configured_ = false;
  bool configSeen_[5] = {};
};

}  // namespace navio
