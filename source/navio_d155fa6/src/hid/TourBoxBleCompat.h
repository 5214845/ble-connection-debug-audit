#pragma once
#include <NimBLEDevice.h>
#include <stdint.h>
#include <stddef.h>
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
namespace navio {
struct TourBoxInputTxResult { uint32_t id; uint8_t payload; bool buttonEvent; bool accepted; };
class TourBoxBleCompat {
 public:
  using SubscribeHandler = void (*)(NimBLEConnInfo&, uint16_t);
  bool begin(NimBLEServer* server, SubscribeHandler subscribeHandler);
  void onConnected(uint16_t connHandle);
  void onDisconnected(uint16_t connHandle);
  void requestRecovery();
  bool recoveryRequested() const { return recoveryRequested_.load(std::memory_order_acquire); }
  bool notifyInFlight() const { return notifyInFlight_.load(std::memory_order_acquire); }
  uint32_t generation() const { return sessionEpoch_.load(std::memory_order_acquire); }
  bool finishRecovery();
  bool sendEvent(uint32_t id, uint8_t payload, bool buttonEvent);
  bool takeEventResult(TourBoxInputTxResult& result);
  bool takeSessionReset();
  size_t pendingInputEvents() const;
  size_t pendingEventResults() const;
  bool inputReady() const { return !recoveryRequested_.load(std::memory_order_acquire) && activeConnHandle_.load(std::memory_order_acquire) != 0xFFFF && configured_.load(std::memory_order_acquire) && connected_.load(std::memory_order_acquire) && notifyEnabled_.load(std::memory_order_acquire) && !sessionResetPending_.load(std::memory_order_acquire); }
  void poll();
  void onNotifySubscription(NimBLEConnInfo& connInfo, uint16_t subValue);
  void onFff5NotifySubscription(NimBLEConnInfo& connInfo, uint16_t subValue);
  void onWriteFromGatt(uint16_t connHandle, const uint8_t* data, size_t length);
  bool ready() const { return configured_.load(std::memory_order_acquire); }
  bool notifyEnabled() const { return notifyEnabled_.load(std::memory_order_acquire); }
 private:
  enum class GattEventType : uint8_t { Connect, Disconnect, NotifySubscription, Fff5Subscription, Write };
  struct GattEvent { GattEventType type; uint16_t connHandle; uint16_t subValue; uint8_t length; uint8_t data[64]; uint32_t generation; };
  struct NotifyFrame { uint32_t eventId; uint8_t length; uint8_t data[26]; bool inputEvent; bool buttonEvent; uint32_t sessionEpoch; };
  void postGattEvent_(const GattEvent& event);
  void resetSession_();
  void resetSessionStateForConnect_();
  void processGattWrite_(const uint8_t* data, size_t length);
  void invalidateInputEvents_();
  void handleWrite_(const uint8_t* data, size_t length);
  bool enqueueProtocolNotify_(const uint8_t* data, size_t length, const char* label);
  bool notifyNow_(const NotifyFrame& frame);
  NimBLEServer* server_ = nullptr;
  QueueHandle_t gattEventQueue_ = nullptr;
  QueueHandle_t protocolTxQueue_ = nullptr;
  std::atomic<bool> recoveryRequested_{false};
  std::atomic<bool> notifyInFlight_{false};
  std::atomic<uint32_t> droppedGattEvents_{0};
  QueueHandle_t inputTxQueue_ = nullptr;
  QueueHandle_t inputResultQueue_ = nullptr;
  std::atomic<uint16_t> activeConnHandle_{0xFFFF};
  std::atomic<bool> sessionResetPending_{false};
  std::atomic<bool> inputInvalidationPending_{false};
  std::atomic<uint32_t> sessionEpoch_{1};
  bool preferProtocolTx_ = true;
  bool matchesConfigChunk_(const uint8_t* data, size_t length, size_t index) const;
  bool isHapticByteOffset_(size_t offset) const;
  SubscribeHandler subscribeHandler_ = nullptr;
  NimBLECharacteristic* notifyCharacteristic_ = nullptr;
  NimBLECharacteristic* writeCharacteristic_ = nullptr;
  NimBLECharacteristic* fff5NotifyCharacteristic_ = nullptr;
  std::atomic<bool> connected_{false};
  std::atomic<bool> notifyEnabled_{false};
  bool fff5NotifyEnabled_ = false;
  bool unlocked_ = false;
  std::atomic<bool> configured_{false};
  bool configSeen_[5] = {};
};
}  // namespace navio
