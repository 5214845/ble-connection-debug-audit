#include "hid/BleTransport.h"

#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>
#include <host/ble_store.h>
#include <host/ble_gap.h>

#include "hid/HidUsage.h"
#include "hid/TourBoxBleCompat.h"

namespace navio {

// ---------------------------------------------------------------------------
// HID Report Map：键盘(报告1) + 消费控制(报告2) + 鼠标(报告3)。
// 逐字节采用 HijelHID（NimBLE 2.3.8+）已验证可用的描述符——HID 描述符的细微
// 偏差主机栈不会报错，只会静默丢弃报告（D12 教训）。
// ---------------------------------------------------------------------------
#if NAVIO_TOURBOX_TEST
// Match the supplied Console-discoverable prototype: one vendor-defined 8-byte
// input report and one 8-byte output report. Actual TourBox events still use FFF1.
static const uint8_t kTourBoxMinimalReportMap[] = {
    0x06, 0x00, 0xFF, 0x09, 0x01, 0xA1, 0x01, 0x85, 0x01,
    0x15, 0x00, 0x26, 0xFF, 0x00, 0x75, 0x08, 0x95, 0x08,
    0x09, 0x01, 0x81, 0x02, 0x95, 0x08, 0x09, 0x01, 0x91, 0x02, 0xC0
};
#endif

static const uint8_t kReportMap[] = {
    // ── Keyboard (Report ID 0x01) ──────────────────────────────────────
    0x05, 0x01,        // Usage Page (Generic Desktop)
    0x09, 0x06,        // Usage (Keyboard)
    0xA1, 0x01,        // Collection (Application)
    0x85, 0x01,        //   Report ID (1)
    0x05, 0x07,        //   Usage Page (Key Codes)
    0x19, 0xE0,        //   Usage Minimum (Left Control)
    0x29, 0xE7,        //   Usage Maximum (Right GUI)
    0x15, 0x00,        //   Logical Minimum (0)
    0x25, 0x01,        //   Logical Maximum (1)
    0x75, 0x01,        //   Report Size (1 bit)
    0x95, 0x08,        //   Report Count (8)
    0x81, 0x02,        //   Input (Data, Variable, Absolute) — modifier byte
    0x95, 0x01,        //   Report Count (1)
    0x75, 0x08,        //   Report Size (8 bits)
    0x81, 0x01,        //   Input (Constant) — reserved byte
    0x95, 0x05,        //   Report Count (5)
    0x75, 0x01,        //   Report Size (1 bit)
    0x05, 0x08,        //   Usage Page (LEDs)
    0x19, 0x01,        //   Usage Minimum (Num Lock)
    0x29, 0x05,        //   Usage Maximum (Kana)
    0x91, 0x02,        //   Output (Data, Variable, Absolute)
    0x95, 0x01,        //   Report Count (1)
    0x75, 0x03,        //   Report Size (3 bits)
    0x91, 0x01,        //   Output (Constant) — padding
    0x95, 0x06,        //   Report Count (6)
    0x75, 0x08,        //   Report Size (8 bits)
    0x15, 0x00,        //   Logical Minimum (0)
    0x26, 0xE7, 0x00,  //   Logical Maximum (0xE7)
    0x05, 0x07,        //   Usage Page (Key Codes)
    0x19, 0x00,        //   Usage Minimum (0)
    0x2A, 0xE7, 0x00,  //   Usage Maximum (0xE7)
    0x81, 0x00,        //   Input (Data, Array, Absolute) — 6-key rollover
    0xC0,              // End Collection (Keyboard)
    // ── Consumer Control (Report ID 0x02) ─────────────────────────────
    0x05, 0x0C,        // Usage Page (Consumer)
    0x09, 0x01,        // Usage (Consumer Control)
    0xA1, 0x01,        // Collection (Application)
    0x85, 0x02,        //   Report ID (2)
    0x15, 0x00,        //   Logical Minimum (0)
    0x26, 0xFF, 0x03,  //   Logical Maximum (0x3FF)
    0x19, 0x00,        //   Usage Minimum (0)
    0x2A, 0xFF, 0x03,  //   Usage Maximum (0x3FF)
    0x75, 0x10,        //   Report Size (16 bits)
    0x95, 0x01,        //   Report Count (1)
    0x81, 0x00,        //   Input (Data, Array, Absolute)
    0xC0,              // End Collection (Consumer Control)
    // ── Mouse (Report ID 0x03)：3 键 + X/Y/滚轮（相对值） ──────────────
    0x05, 0x01,        // Usage Page (Generic Desktop)
    0x09, 0x02,        // Usage (Mouse)
    0xA1, 0x01,        // Collection (Application)
    0x09, 0x01,        //   Usage (Pointer)
    0xA1, 0x00,        //   Collection (Physical)
    0x85, 0x03,        //     Report ID (3)
    0x05, 0x09,        //     Usage Page (Button)
    0x19, 0x01,        //     Usage Minimum (1)
    0x29, 0x03,        //     Usage Maximum (3)
    0x15, 0x00,        //     Logical Minimum (0)
    0x25, 0x01,        //     Logical Maximum (1)
    0x95, 0x03,        //     Report Count (3)
    0x75, 0x01,        //     Report Size (1 bit)
    0x81, 0x02,        //     INPUT (Data, Variable, Absolute)
    0x95, 0x01,        //     Report Count (1)
    0x75, 0x05,        //     Report Size (5 bits)
    0x81, 0x03,        //     INPUT (Constant) — padding
    0x05, 0x01,        //     Usage Page (Generic Desktop)
    0x09, 0x30,        //     Usage (X)
    0x09, 0x31,        //     Usage (Y)
    0x09, 0x38,        //     Usage (Wheel)
    0x15, 0x81,        //     Logical Minimum (-127)
    0x25, 0x7F,        //     Logical Maximum (127)
    0x75, 0x08,        //     Report Size (8 bits)
    0x95, 0x03,        //     Report Count (3)
    0x81, 0x06,        //     INPUT (Data, Variable, Relative)
    0xC0,              //   End Collection (Physical)
    0xC0,              // End Collection (Mouse)
};

static NimBLEServer* server = nullptr;
static NimBLEHIDDevice* hid = nullptr;
static NimBLECharacteristic* chrKeyboard = nullptr;  // 报告 1
static NimBLECharacteristic* chrKeyboardOutput = nullptr;
static NimBLECharacteristic* chrConsumer = nullptr;  // 报告 2
static NimBLECharacteristic* chrMouse = nullptr;     // 报告 3

static BleTransport* s_self = nullptr;

#if NAVIO_TOURBOX_TEST
static void handleTourBoxNotifySubscription(NimBLEConnInfo& connInfo, uint16_t subValue) {
  if (s_self) s_self->onSubscribe_(connInfo, 4, subValue);
}
#endif

BleBondAddress fromNimBLEAddress(const NimBLEAddress& address) {
  BleBondAddress result;
  result.type = address.getType();
  memcpy(result.value, address.getVal(), sizeof(result.value));
  return result;
}

NimBLEAddress toNimBLEAddress(const BleBondAddress& address) {
  ble_addr_t native;
  native.type = address.type;
  memcpy(native.val, address.value, sizeof(native.val));
  return NimBLEAddress(native);
}

bool sameAddress(const BleBondAddress& a, const BleBondAddress& b) {
  return a.type == b.type && memcmp(a.value, b.value, sizeof(a.value)) == 0;
}

void bondMetadataKey(const BleBondAddress& address, char out[16]) {
  snprintf(out, 16, "u%02X%02X%02X%02X%02X%02X%02X", address.type,
           address.value[0], address.value[1], address.value[2],
           address.value[3], address.value[4], address.value[5]);
}

class BondStoreCallbacks : public NimBLEDeviceCallbacks {
 public:
  int onStoreStatus(struct ble_store_status_event* event, void* arg) override {
    (void)arg;
    if (event->event_code == BLE_STORE_EVENT_FULL) return 0;
    return BLE_HS_ENOMEM;
  }
};

static BondStoreCallbacks bondStoreCallbacks;

class ServerCallbacks : public NimBLEServerCallbacks {
 public:
  void onConnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo) override {
    (void)pServer;
    if (s_self) s_self->onConnect_(connInfo);
  }
  void onIdentity(NimBLEConnInfo& connInfo) override {
    if (s_self) s_self->onPeerSecurity_(connInfo);
  }
  void onAuthenticationComplete(NimBLEConnInfo& connInfo) override {
    if (s_self) s_self->onPeerSecurity_(connInfo);
  }
  void onDisconnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo, int reason) override {
    (void)pServer;
    if (s_self) s_self->onDisconnect_(connInfo.getConnHandle(), reason);
  }
};

class ReportCallbacks : public NimBLECharacteristicCallbacks {
 public:
  explicit ReportCallbacks(uint8_t reportId) : reportId_(reportId) {}

  void onSubscribe(NimBLECharacteristic* characteristic, NimBLEConnInfo& connInfo,
                   uint16_t subValue) override {
    (void)characteristic;
    if (s_self) s_self->onSubscribe_(connInfo, reportId_, subValue);
  }

 private:
  uint8_t reportId_;
};

int handleCccdWrite(ble_gap_event* event, void* arg) {
  (void)arg;
  if (!s_self || event->type != BLE_GAP_EVENT_SUBSCRIBE ||
      event->subscribe.reason != BLE_GAP_SUBSCRIBE_REASON_WRITE) {
    return 0;
  }

  ble_gap_conn_desc desc;
  if (ble_gap_conn_find(event->subscribe.conn_handle, &desc) != 0) return 0;
  s_self->onCccdWrite_(event->subscribe.conn_handle, event->subscribe.attr_handle,
                       NimBLEAddress(desc.peer_id_addr), NimBLEAddress(desc.peer_ota_addr));
  return 0;
}

void BleTransport::begin() {
  s_self = this;
  eventQueue_ = xQueueCreate(16, sizeof(Event));
  if (!eventQueue_) {
    Serial.println("[Navio] BLE event queue allocation failed");
    return;
  }

#if NAVIO_TOURBOX_TEST
  NimBLEDevice::init("TourBox Elite Plus");
  if (!NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_PUBLIC)) {
    Serial.println("[TourBox] WARNING: could not select public BLE address type");
  }
  NimBLEDevice::setPower(9);
  NimBLEDevice::setMTU(517);
#else
  NimBLEDevice::init("Navio Chron");
#endif
  NimBLEDevice::setDeviceCallbacks(&bondStoreCallbacks);
  if (!NimBLEDevice::setCustomGapHandler(handleCccdWrite)) {
    Serial.println("[Navio] BLE CCCD persistence handler registration failed");
  }
#if NAVIO_TOURBOX_TEST
  NimBLEDevice::setSecurityAuth(/*bond*/ true, /*mitm*/ false, /*secure conn*/ false);
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
#else
  NimBLEDevice::setSecurityAuth(/*bond*/ true, /*mitm*/ false, /*secure conn*/ true);
#endif

  server = NimBLEDevice::createServer();
  server->advertiseOnDisconnect(false);
  server->setCallbacks(new ServerCallbacks(), false);

  hid = new NimBLEHIDDevice(server);
#if NAVIO_TOURBOX_TEST
  hid->setManufacturer("TourBox Tech");
  hid->setPnp(0x02, 0xC251, 0x2005, 0x0240);
#else
  hid->setManufacturer("Navio");
  hid->setPnp(0x01, 0x02E5, 0xBEEF, 0x0100);  // SIG source + Espressif VID
#endif
#if NAVIO_TOURBOX_TEST
  hid->setHidInfo(0x00, 0x02);
#else
  hid->setHidInfo(0x00, 0x01);
#endif
#if NAVIO_TOURBOX_TEST
  hid->setReportMap(const_cast<uint8_t*>(kTourBoxMinimalReportMap), sizeof(kTourBoxMinimalReportMap));
#else
  hid->setReportMap(const_cast<uint8_t*>(kReportMap), sizeof(kReportMap));
#endif
  hid->setBatteryLevel(100);

#if NAVIO_TOURBOX_TEST
  // Advertise the same firmware revision through Device Information Service.
  // This is version identity only; no OTA/DFU endpoint is implemented here.
  NimBLEService* deviceInfo = server->createService("180A");
  if (deviceInfo) {
    NimBLECharacteristic* firmwareRevision =
        deviceInfo->createCharacteristic("2A26", NIMBLE_PROPERTY::READ);
    if (firmwareRevision) {
      static const uint8_t kFirmwareRevision[] = {'2', '.', '4'};
      firmwareRevision->setValue(kFirmwareRevision, sizeof(kFirmwareRevision));
    }
    deviceInfo->start();
    Serial.println("[TourBox] DIS firmware revision advertised as 2.4");
  } else {
    Serial.println("[TourBox] DIS service creation failed");
  }
#endif

  static ReportCallbacks keyboardCallbacks(1);
  static ReportCallbacks consumerCallbacks(2);
  static ReportCallbacks mouseCallbacks(3);
#if NAVIO_TOURBOX_TEST
  chrKeyboard = hid->getInputReport(1);
  chrKeyboardOutput = hid->getOutputReport(1);
  chrConsumer = nullptr;
  chrMouse = nullptr;
  if (chrKeyboard) chrKeyboard->setCallbacks(&keyboardCallbacks);
  if (chrKeyboardOutput) {
    static const uint8_t emptyOutput[8] = {};
    chrKeyboardOutput->setValue(emptyOutput, sizeof(emptyOutput));
  }
#else
  chrKeyboard = hid->getInputReport(1);
  chrConsumer = hid->getInputReport(2);
  chrMouse = hid->getInputReport(3);
  chrKeyboard->setCallbacks(&keyboardCallbacks);
  chrConsumer->setCallbacks(&consumerCallbacks);
  chrMouse->setCallbacks(&mouseCallbacks);
#endif

  NimBLEAdvertising* adv = server->getAdvertising();
#if NAVIO_TOURBOX_TEST
  // Mirror the prototype's packet split: short UUIDs + complete name in ADV,
  // full 128-bit FFF0 UUID + connection parameters in scan response.
  adv->setPreferredParams(0x06, 0x12);
  adv->setMinInterval(0x20);
  adv->setMaxInterval(0x40);
  adv->enableScanResponse(true);
  NimBLEAdvertisementData advertisementData;
  NimBLEAdvertisementData scanResp;
  // Synthetic discovery marker for the APK filter only. The real manufacturer
  // ID/payload was not captured; Android checks only manufacturerData[2] == 1.
  static constexpr uint8_t kAndroidDiscoveryMarker[] = {0xFF, 0xFF, 0x00, 0x00, 0x01};
  advertisementData.setFlags(0x06);
  advertisementData.addServiceUUID(NimBLEUUID("FFF0"));
  advertisementData.addServiceUUID(hid->getHidService()->getUUID());
  advertisementData.setName("TourBox Elite Plus", true);
  // FFF0 is already advertised as a 16-bit UUID in the primary packet.
  // Keep scan response space for the APK discovery marker.
  scanResp.setManufacturerData(kAndroidDiscoveryMarker, sizeof(kAndroidDiscoveryMarker));
  scanResp.setPreferredParams(0x06, 0x12);
  scanResp.setAppearance(0x03C0);
  adv->setAdvertisementData(advertisementData);
  adv->setScanResponseData(scanResp);
#else
  adv->setAppearance(0x03C1);  // HID Keyboard
  adv->addServiceUUID(hid->getHidService()->getUUID());
  adv->addServiceUUID(hid->getBatteryService()->getUUID());
  adv->setPreferredParams(0x06, 0x06);  // 首选连接间隔 7.5ms；实际参数由主机决定
  adv->enableScanResponse(true);
  NimBLEAdvertisementData scanResp;
  scanResp.setName("Navio Chron");
  adv->setScanResponseData(scanResp);
#endif

#if NAVIO_TOURBOX_TEST
  tourBoxCompat_.begin(server, handleTourBoxNotifySubscription);
#endif

  static_assert(sizeof(BleBondAddress) == 7, "BLE bond address must remain packed");
  bondPrefs_.begin("navio_ble", true);
  lastUsedSeq_ = bondPrefs_.getUInt("seq", 0);
  if (bondPrefs_.getBytesLength("last") == sizeof(BleBondAddress)) {
    bondPrefs_.getBytes("last", &lastUsedPeer_, sizeof(BleBondAddress));
  }
  bondPrefs_.end();
#if NAVIO_TOURBOX_TEST
  // Match the supplied prototype's public-address behavior without deleting Navio's stored bonds.
  ownAddressReady_ = false;
  // Start in pairing mode for the test identity; do not rewrite Navio's saved channel table.
  pairingMode_ = true;
#else
  ownAddressReady_ = prepareOwnAddress_();
  loadChannels_();
#endif
  updateAdvertising_();
}

uint32_t BleTransport::currentEventGeneration_() const {
#if NAVIO_TOURBOX_TEST
  return tourBoxCompat_.generation();
#else
  return eventGeneration_.load(std::memory_order_acquire);
#endif
}

void BleTransport::postEvent_(const Event& event) {
#if NAVIO_TOURBOX_TEST
  if (tourBoxCompat_.recoveryRequested()) {
    droppedEvents_.fetch_add(1, std::memory_order_relaxed);
    return;
  }
#endif
  if (eventResyncPending_.load(std::memory_order_acquire)) {
    droppedEvents_.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  if (!eventQueue_ || xQueueSend(eventQueue_, &event, 0) != pdTRUE) {
    droppedEvents_.fetch_add(1, std::memory_order_relaxed);
    eventResyncPending_.store(true, std::memory_order_release);
#if NAVIO_TOURBOX_TEST
    tourBoxCompat_.requestRecovery();
#endif
  }
}

void BleTransport::onConnect_(const NimBLEConnInfo& connInfo) {
#if NAVIO_TOURBOX_TEST
  tourBoxCompat_.onConnected(connInfo.getConnHandle());
#endif
  Event event{};
  event.type = EventType::Connect;
  event.connHandle = connInfo.getConnHandle();
#if NAVIO_TOURBOX_TEST
  event.generation = tourBoxCompat_.generation();
#else
  event.generation = eventGeneration_.fetch_add(1, std::memory_order_acq_rel) + 1;
#endif
  event.peerAddress = fromNimBLEAddress(connInfo.getIdAddress());
  event.otaAddress = fromNimBLEAddress(connInfo.getAddress());
  event.connInterval = connInfo.getConnInterval();
  event.connLatency = connInfo.getConnLatency();
  event.connTimeout = connInfo.getConnTimeout();
  event.mtu = connInfo.getMTU();
  postEvent_(event);
}

void BleTransport::onPeerSecurity_(const NimBLEConnInfo& connInfo) {
  Event event{EventType::Security, connInfo.getConnHandle(), 0, 0,
              fromNimBLEAddress(connInfo.getIdAddress()),
              fromNimBLEAddress(connInfo.getAddress())};
  event.generation = currentEventGeneration_();
  postEvent_(event);
}

void BleTransport::onDisconnect_(uint16_t connHandle, int reason) {
#if NAVIO_TOURBOX_TEST
  tourBoxCompat_.onDisconnected(connHandle);
#endif
  Event event{EventType::Disconnect, connHandle, 0, static_cast<uint16_t>(reason), {}, {}};
#if NAVIO_TOURBOX_TEST
  event.generation = tourBoxCompat_.generation();
#else
  event.generation = eventGeneration_.fetch_add(1, std::memory_order_acq_rel) + 1;
#endif
  postEvent_(event);
}

void BleTransport::onSubscribe_(const NimBLEConnInfo& connInfo, uint8_t reportId, uint16_t subValue) {
  Event event{EventType::Subscribe, connInfo.getConnHandle(), reportId, subValue,
              fromNimBLEAddress(connInfo.getIdAddress()),
              fromNimBLEAddress(connInfo.getAddress())};
  event.generation = currentEventGeneration_();
  postEvent_(event);
}

void BleTransport::onCccdWrite_(uint16_t connHandle, uint16_t attrHandle,
                                const NimBLEAddress& peerAddress,
                                const NimBLEAddress& otaAddress) {
  Event event{EventType::PersistCccd, connHandle, 0, attrHandle,
              fromNimBLEAddress(peerAddress), fromNimBLEAddress(otaAddress)};
  event.generation = currentEventGeneration_();
  postEvent_(event);
}

void BleTransport::persistCccd_(const Event& event) {
  NimBLEAddress peer = toNimBLEAddress(event.peerAddress);
  ble_store_key_cccd key = {};
  key.peer_addr = *peer.getBase();
  key.chr_val_handle = event.subValue;

  ble_store_value_cccd value = {};
  if (ble_store_read_cccd(&key, &value) != 0) {
    Serial.printf("[Navio] BLE CCCD read failed for attribute %u\n", event.subValue);
    return;
  }
  if (ble_store_delete_cccd(&key) != 0) {
    Serial.printf("[Navio] BLE CCCD delete failed for attribute %u\n", event.subValue);
    return;
  }
  if (value.flags && ble_store_write_cccd(&value) != 0) {
    Serial.printf("[Navio] BLE CCCD rewrite failed for attribute %u\n", event.subValue);
    return;
  }
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.printf("[BLE] CCCD persisted attribute=%u flags=%04X\n", event.subValue, value.flags);
#endif
}

void BleTransport::poll() {
  static uint32_t droppedEventsTotal = 0;

#if NAVIO_TOURBOX_TEST
  if (eventResyncPending_.load(std::memory_order_acquire)) tourBoxCompat_.requestRecovery();
  if (tourBoxCompat_.recoveryRequested()) {
    if (!unifiedRecoveryStarted_) {
      if (server) { server->getAdvertising()->stop(); advertising_ = false; }
      if (connected_) releaseAll();
      connected_ = false;
      subscriptions_ = 0;
      primed_ = false;
      peerAddress_ = {};
      connHandle_ = 0xFFFF;
      const uint32_t dropped = droppedEvents_.exchange(0, std::memory_order_relaxed);
      Serial.printf("[BLE_DIAG] unified recovery started dropped_hid_events=%lu\n",
                    static_cast<unsigned long>(dropped));
      unifiedRecoveryStarted_ = true;
    }
    if (tourBoxCompat_.notifyInFlight()) return;
    if (server) {
      const auto peers = server->getPeerDevices();
      for (uint16_t handle : peers) server->disconnect(handle);
    }
    const uint8_t remainingPeers = server ? server->getConnectedCount() : 0;
    Event stale{};
    while (eventQueue_ && xQueueReceive(eventQueue_, &stale, 0) == pdTRUE) {}
    tourBoxCompat_.poll();
    if (remainingPeers != 0) return;
    if (tourBoxCompat_.notifyInFlight() || !tourBoxCompat_.finishRecovery()) return;
    eventResyncPending_.store(false, std::memory_order_release);
    unifiedRecoveryStarted_ = false;
    Serial.println("[BLE_DIAG] unified recovery barrier cleared; advertising may restart");
    if (advertisingWanted_) updateAdvertising_();
    return;
  }
#else
  if (eventResyncPending_.load(std::memory_order_acquire)) {
    if (server) { server->getAdvertising()->stop(); advertising_ = false; }
    if (connected_) releaseAll();
    connected_ = false; subscriptions_ = 0; primed_ = false;
    peerAddress_ = {}; connHandle_ = 0xFFFF;
    Event stale{};
    while (eventQueue_ && xQueueReceive(eventQueue_, &stale, 0) == pdTRUE) {}
    if (server) {
      const auto peers = server->getPeerDevices();
      for (uint16_t handle : peers) server->disconnect(handle);
    }
    const uint8_t remainingPeers = server ? server->getConnectedCount() : 0;
    if (remainingPeers == 0) eventResyncPending_.store(false, std::memory_order_release);
    return;
  }
#endif

  if (uint32_t dropped = droppedEvents_.exchange(0, std::memory_order_relaxed)) {
    droppedEventsTotal += dropped;
    Serial.printf("[BLE_DIAG] EVENT_QUEUE dropped_now=%lu dropped_total=%lu\n",
                  static_cast<unsigned long>(dropped),
                  static_cast<unsigned long>(droppedEventsTotal));
  }

  Event event;
  while (eventQueue_ && xQueueReceive(eventQueue_, &event, 0) == pdTRUE) {
    if (event.generation != currentEventGeneration_()) continue;
    // A callback may detect overflow while this poll is already draining.
    // Stop applying the partial history; the sticky gate runs full recovery
    // at the next poll.
    if (eventResyncPending_.load(std::memory_order_acquire)) break;
#if ARDUINO_USB_CDC_ON_BOOT
    uint8_t protocolMode = 0xFF;
    NimBLEAttValue modeValue = hid->getProtocolMode()->getValue();
    if (modeValue.size()) protocolMode = modeValue.data()[0];
    Serial.printf("[BLE] event=%u handle=%u report=%u sub=%u proto=%u subscriptions=%02X reason=%u\n",
                  static_cast<unsigned>(event.type), event.connHandle, event.reportId,
                  event.subValue, protocolMode, subscriptions_, event.subValue);
#endif
    if (event.type != EventType::Disconnect) {
      bool knownHost = wasBondedAtPairingStart_(event.peerAddress) ||
                       wasBondedAtPairingStart_(event.otaAddress) ||
                       isChannelBonded_(event.peerAddress) || isChannelBonded_(event.otaAddress);
      bool reject = pairingMode_ ? knownHost
                                : !(isSelectedHost_(event.peerAddress) ||
                                    isSelectedHost_(event.otaAddress));
      if (reject) {
#if ARDUINO_USB_CDC_ON_BOOT
        Serial.printf("[BLE] reject handle=%u\n", event.connHandle);
#endif
        advertising_ = false;
        if (connected_ && event.connHandle == connHandle_) {
          subscriptions_ = 0;
          state_.releaseAll();
        }
        server->disconnect(event.connHandle);
        continue;
      }
    }
    switch (event.type) {
      case EventType::Connect:
        Serial.printf("[BLE_DIAG] CONNECT handle=%u interval=%.2fms latency=%u timeout=%ums mtu=%u\n",
                      event.connHandle, event.connInterval * 1.25f,
                      event.connLatency, event.connTimeout * 10U, event.mtu);
        lastRssiSampleMs_ = millis();
        state_.releaseAll();
        subscriptions_ = 0;
        primed_ = false;
        connected_ = true;
        connHandle_ = event.connHandle;
        peerAddress_ = event.peerAddress;
        advertising_ = false;
        break;
      case EventType::Security:
        if (connected_ && event.connHandle == connHandle_ &&
            !toNimBLEAddress(event.peerAddress).isNull()) {
          peerAddress_ = event.peerAddress;
        }
        break;
      case EventType::Disconnect:
        Serial.printf("[BLE_DIAG] DISCONNECT handle=%u reason=%u uptime_ms=%lu\n",
                      event.connHandle, event.subValue,
                      static_cast<unsigned long>(millis()));
        if (!connected_) {
          advertising_ = false;
          if (!server || server->getConnectedCount() == 0) updateAdvertising_();
          break;
        }
        if (event.connHandle != connHandle_) break;
        connected_ = false;
        subscriptions_ = 0;
        peerAddress_ = {};
        state_.releaseAll();
        if (!server || server->getConnectedCount() == 0) updateAdvertising_();
        break;
      case EventType::Subscribe:
        if (!connected_ || event.connHandle != connHandle_) break;
#if NAVIO_TOURBOX_TEST
        if (event.reportId == 4) {
          // The TourBox test identity is deliberately isolated from Navio's
          // per-channel host table. FFF1 subscription only enables the private
          // protocol notifications in TourBoxBleCompat; do not persist this
          // test host as a Navio channel bond or update last-used metadata.
          break;
        }
#endif
        if (event.reportId < 1 || event.reportId > 3) break;
        if (event.subValue & 1) {
          subscriptions_ |= 1U << (event.reportId - 1);
        } else {
          subscriptions_ &= ~(1U << (event.reportId - 1));
        }
        if (subscriptions_) {
          if (pairingBondCount_ == 1 &&
              !sameAddress(pairingBonds_[0], peerAddress_)) {
            deleteBond(pairingBonds_[0]);
          }
          channelAddresses_[currentChannel_] = peerAddress_;
          saveChannel_(currentChannel_);
          pairingBondCount_ = 0;
          pairingMode_ = false;
          markBondUsed_();
        }
        break;
      case EventType::PersistCccd:
        persistCccd_(event);
        break;
    }
  }

  // NimBLE removes a peer from its connection table before invoking the
  // disconnect callback. If that callback's queue post was dropped, reconcile
  // the application state from the authoritative server connection count.
  if (connected_ && server && server->getConnectedCount() == 0) {
    Serial.println("[Navio] BLE connection state recovered after missed event");
    connected_ = false;
#if NAVIO_TOURBOX_TEST
    tourBoxCompat_.onDisconnected(connHandle_);
#endif
    subscriptions_ = 0;
    peerAddress_ = {};
    state_.releaseAll();
  }

  // Read the most recently measured RSSI once every five seconds.
  // This is read-only; it does not alter radio power or connection parameters.
  if (connected_ && static_cast<uint32_t>(millis() - lastRssiSampleMs_) >= 5000) {
    lastRssiSampleMs_ = millis();
    int8_t rssi = 0;
    const int rc = ble_gap_conn_rssi(connHandle_, &rssi);
    if (rc == 0) {
      Serial.printf("[BLE_DIAG] RSSI handle=%u dbm=%d\n", connHandle_, rssi);
    } else {
      Serial.printf("[BLE_DIAG] RSSI handle=%u unavailable rc=%d\n", connHandle_, rc);
    }
  }

  // Re-check the real controller state periodically. This also retries a
  // failed start() without changing advertising data or connection settings.
  static uint32_t lastAdvertisingRecoveryCheckMs = 0;
  const uint32_t now = millis();
  if (static_cast<uint32_t>(now - lastAdvertisingRecoveryCheckMs) >= 1000) {
    lastAdvertisingRecoveryCheckMs = now;
    if (server && advertisingWanted_ && !connected_ &&
        server->getConnectedCount() == 0 &&
        !server->getAdvertising()->isAdvertising()) {
      updateAdvertising_();
    }
  }

#if NAVIO_TOURBOX_TEST
  // All FFF1 Notify operations (protocol replies and input events) are
  // serialized here in the main-loop context, never from a GATT callback.
  tourBoxCompat_.poll();
#endif
}

bool BleTransport::prepareOwnAddress_() {
  bondPrefs_.begin("navio_ble", false);
  if (bondPrefs_.getBytesLength("own") == sizeof(ownAddressBase_)) {
    bondPrefs_.getBytes("own", ownAddressBase_, sizeof(ownAddressBase_));
    bondPrefs_.end();
    return true;
  }
  bondPrefs_.end();

  for (uint8_t& value : ownAddressBase_) value = static_cast<uint8_t>(esp_random());
  ownAddressBase_[0] &= 0xFC;
  ownAddressBase_[5] = (ownAddressBase_[5] & 0x3F) | 0xC0;

  if (!NimBLEDevice::deleteAllBonds()) {
    Serial.println("[Navio] BLE identity migration failed to clear old bonds");
    return false;
  }

  bondPrefs_.begin("navio_ble", false);
  bool ok = bondPrefs_.clear();
  if (ok) ok = bondPrefs_.putBytes("own", ownAddressBase_, sizeof(ownAddressBase_)) == sizeof(ownAddressBase_);
  bondPrefs_.end();
  Serial.println(ok ? "[Navio] BLE per-channel identities initialized; previous bonds cleared"
                    : "[Navio] BLE identity address persistence failed");
  return ok;
}

bool BleTransport::configureOwnAddress_() {
  if (!ownAddressReady_ || configuredOwnAddressChannel_ == currentChannel_) return true;

  uint8_t address[6];
  memcpy(address, ownAddressBase_, sizeof(address));
  address[0] += currentChannel_;
  if (!NimBLEDevice::setOwnAddr(address) ||
      !NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_RANDOM)) {
    Serial.printf("[Navio] BLE identity switch to channel %u failed\n", currentChannel_ + 1);
    return false;
  }

  configuredOwnAddressChannel_ = currentChannel_;
  Serial.printf("[Navio] BLE identity channel %u active\n", currentChannel_ + 1);
  return true;
}

void BleTransport::updateAdvertising_() {
  if (!server) return;
  NimBLEAdvertising* advertising = server->getAdvertising();
  const bool shouldAdvertise = advertisingWanted_ && !connected_;
  const bool actuallyAdvertising = advertising->isAdvertising();

  if (!shouldAdvertise) {
    if (actuallyAdvertising) advertising->stop();
    advertising_ = false;
    return;
  }

  // Keep the cached state aligned with NimBLE's actual GAP advertising state.
  if (actuallyAdvertising) {
    advertising_ = true;
    return;
  }
  advertising_ = false;

  if (!configureOwnAddress_()) {
    Serial.println("[Navio] BLE advertising deferred: address configuration failed");
    return;
  }

  BleBondAddress selected = channelAddresses_[currentChannel_];
  // Android/Elite Plus compatibility testing must allow a different host to connect
  // after the current host disconnects; keep advertising unfiltered.
  configureConnectionFilter_(false, selected);
  advertising_ = advertising->start();
  Serial.printf("[Navio] BLE advertising start %s\n", advertising_ ? "ok" : "failed");
}

void BleTransport::restartAdvertising_() {
  if (server) server->getAdvertising()->stop();
  advertising_ = false;
  updateAdvertising_();
}

void BleTransport::configureConnectionFilter_(bool enable, const BleBondAddress& address) {
  NimBLEAdvertising* advertising = server->getAdvertising();
  bool ok = true;
  while (NimBLEDevice::getWhiteListCount() > 0) {
    if (!NimBLEDevice::whiteListRemove(NimBLEDevice::getWhiteListAddress(0))) {
      ok = false;
      break;
    }
  }
  if (ok && enable) ok = NimBLEDevice::whiteListAdd(toNimBLEAddress(address));
  if (!ok) Serial.println("[Navio] BLE whitelist update failed; advertising without connection filter");
  advertising->setScanFilter(false, ok && enable);
}

bool BleTransport::enterPairing() {
  BleBondAddress selected = channelAddresses_[currentChannel_];
  pairingBondCount_ = toNimBLEAddress(selected).isNull() ? 0 : 1;
  if (pairingBondCount_ == 1) pairingBonds_[0] = selected;
  pairingMode_ = true;
  advertisingWanted_ = true;
  if (connected_ && server) {
    releaseAll();
    server->disconnect(connHandle_);
  }
  restartAdvertising_();
  return true;
}

void BleTransport::selectChannel(uint8_t channel) {
  if (channel >= BLE_BOND_MAX || channel == currentChannel_) return;
  currentChannel_ = channel;
  saveCurrentChannel_();
  pairingBondCount_ = 0;
  pairingMode_ = toNimBLEAddress(channelAddresses_[currentChannel_]).isNull();
  if (connected_ && server) {
    releaseAll();
    server->disconnect(connHandle_);
  }
  restartAdvertising_();
}

bool BleTransport::isChannelBonded_(const BleBondAddress& address) const {
  if (toNimBLEAddress(address).isNull()) return false;
  for (const BleBondAddress& channel : channelAddresses_) {
    if (sameAddress(channel, address)) return true;
  }
  return false;
}

bool BleTransport::isSelectedHost_(const BleBondAddress& address) const {
  return !toNimBLEAddress(channelAddresses_[currentChannel_]).isNull() &&
         sameAddress(channelAddresses_[currentChannel_], address);
}

void BleTransport::loadChannels_() {
  bool present[BLE_BOND_MAX] = {};
  bondPrefs_.begin("navio_ble", true);
  currentChannel_ = bondPrefs_.getUChar("cur", 0);
  if (currentChannel_ >= BLE_BOND_MAX) currentChannel_ = 0;
  for (uint8_t i = 0; i < BLE_BOND_MAX; ++i) {
    char key[6];
    snprintf(key, sizeof(key), "ch%u", i);
    if (bondPrefs_.getBytesLength(key) == sizeof(BleBondAddress)) {
      bondPrefs_.getBytes(key, &channelAddresses_[i], sizeof(BleBondAddress));
      present[i] = true;
    }
  }
  bondPrefs_.end();

  for (uint8_t i = 0; i < BLE_BOND_MAX; ++i) {
    if (!present[i] && i < bondCount()) {
      channelAddresses_[i] = fromNimBLEAddress(NimBLEDevice::getBondedAddress(i));
      saveChannel_(i);
    } else if (present[i] && !toNimBLEAddress(channelAddresses_[i]).isNull() &&
               !NimBLEDevice::isBonded(toNimBLEAddress(channelAddresses_[i]))) {
      channelAddresses_[i] = {};
      saveChannel_(i);
    }
  }
  pairingMode_ = toNimBLEAddress(channelAddresses_[currentChannel_]).isNull();
}

void BleTransport::saveChannel_(uint8_t channel) {
  char key[6];
  snprintf(key, sizeof(key), "ch%u", channel);
  bondPrefs_.begin("navio_ble", false);
  bondPrefs_.putBytes(key, &channelAddresses_[channel], sizeof(BleBondAddress));
  bondPrefs_.end();
}

void BleTransport::saveCurrentChannel_() {
  bondPrefs_.begin("navio_ble", false);
  bondPrefs_.putUChar("cur", currentChannel_);
  bondPrefs_.end();
}

bool BleTransport::wasBondedAtPairingStart_(const BleBondAddress& address) const {
  for (uint8_t i = 0; i < pairingBondCount_; ++i) {
    if (sameAddress(pairingBonds_[i], address)) return true;
  }
  return false;
}

uint8_t BleTransport::bondCount() {
  return static_cast<uint8_t>(min(NimBLEDevice::getNumBonds(), static_cast<int>(BLE_BOND_MAX)));
}

bool BleTransport::readBond(uint8_t index, BleBondInfo& out) {
  if (index >= bondCount()) return false;
  NimBLEAddress address = NimBLEDevice::getBondedAddress(index);
  if (address.isNull()) return false;
  out = {};
  out.address = fromNimBLEAddress(address);
  for (uint8_t channel = 0; channel < BLE_BOND_MAX; ++channel) {
    if (sameAddress(channelAddresses_[channel], out.address)) {
      out.channel = channel + 1;
      break;
    }
  }
  out.lastUsedSeq = bondUsedSeq_(out.address);
  out.connected = connected_ && sameAddress(peerAddress_, out.address);
  return true;
}

uint32_t BleTransport::bondUsedSeq_(const BleBondAddress& address) {
  char key[16];
  bondMetadataKey(address, key);
  bondPrefs_.begin("navio_ble", true);
  uint32_t seq = bondPrefs_.getUInt(key, 0);
  bondPrefs_.end();
  return seq;
}

void BleTransport::markBondUsed_() {
  if (sameAddress(peerAddress_, lastUsedPeer_)) return;
  uint32_t next = lastUsedSeq_ + 1;
  if (next == 0) next = 1;
  char key[16];
  bondMetadataKey(peerAddress_, key);
  bondPrefs_.begin("navio_ble", false);
  bool ok = bondPrefs_.putUInt("seq", next) > 0 &&
            bondPrefs_.putUInt(key, next) > 0 &&
            bondPrefs_.putBytes("last", &peerAddress_, sizeof(BleBondAddress)) == sizeof(BleBondAddress);
  bondPrefs_.end();
  if (!ok) {
    Serial.println("[Navio] BLE bond metadata write failed");
    return;
  }
  lastUsedSeq_ = next;
  lastUsedPeer_ = peerAddress_;
}

bool BleTransport::deleteBond(const BleBondAddress& address) {
  NimBLEAddress nimAddress = toNimBLEAddress(address);
  if (!NimBLEDevice::isBonded(nimAddress)) return false;
  if (connected_ && sameAddress(peerAddress_, address)) {
    releaseAll();
    server->disconnect(connHandle_);
  }
  if (!NimBLEDevice::deleteBond(nimAddress)) return false;
  for (uint8_t channel = 0; channel < BLE_BOND_MAX; ++channel) {
    if (sameAddress(channelAddresses_[channel], address)) {
      channelAddresses_[channel] = {};
      saveChannel_(channel);
      if (channel == currentChannel_) pairingMode_ = true;
    }
  }
  for (uint8_t i = 0; i < pairingBondCount_; ++i) {
    if (!sameAddress(pairingBonds_[i], address)) continue;
    for (uint8_t j = i + 1; j < pairingBondCount_; ++j) pairingBonds_[j - 1] = pairingBonds_[j];
    pairingBonds_[--pairingBondCount_] = {};
    break;
  }

  char key[16];
  bondMetadataKey(address, key);
  bondPrefs_.begin("navio_ble", false);
  bondPrefs_.remove(key);
  if (sameAddress(lastUsedPeer_, address)) bondPrefs_.remove("last");
  bondPrefs_.end();
  if (sameAddress(lastUsedPeer_, address)) lastUsedPeer_ = {};
  restartAdvertising_();
  return true;
}

bool BleTransport::clearBonds() {
  while (NimBLEDevice::getNumBonds() > 0) {
    BleBondAddress address = fromNimBLEAddress(NimBLEDevice::getBondedAddress(0));
    if (!deleteBond(address)) return false;
  }
  bondPrefs_.begin("navio_ble", false);
  bool ok = bondPrefs_.clear();
  if (ok && ownAddressReady_) {
    ok = bondPrefs_.putBytes("own", ownAddressBase_, sizeof(ownAddressBase_)) == sizeof(ownAddressBase_);
  }
  bondPrefs_.end();
  if (ok) {
    lastUsedPeer_ = {};
    lastUsedSeq_ = 0;
    pairingBondCount_ = 0;
    pairingMode_ = true;
    restartAdvertising_();
  }
  return ok;
}

void BleTransport::pauseAdvertising() {
  advertisingWanted_ = false;
  updateAdvertising_();
}

void BleTransport::resumeAdvertising() {
  advertisingWanted_ = true;
  updateAdvertising_();
}

void BleTransport::prepareForDeepSleep() {
  if (!server) return;
  advertisingWanted_ = false;
  restartAdvertising_();
  if (connected_) {
    releaseAll();
    server->disconnect(connHandle_);
  }
  delay(50);
  if (!NimBLEDevice::deinit(false)) Serial.println("[Navio] BLE shutdown before deep sleep failed");
}

bool BleTransport::reportReady_(uint8_t reportId) const {
  return connected_ && reportId >= 1 && reportId <= 3 &&
         (subscriptions_ & (1U << (reportId - 1)));
}

void BleTransport::updateBattery(uint8_t pct) {
  // notify=true：Windows 等主机不主动轮询 BAS，静默写入永远到不了 UI
  if (hid) hid->setBatteryLevel(pct, true);
}

// —— 报告发送 ——//

// 键盘报告为纯 8 字节（mods+reserved+6键），不带 Report ID 前缀
// （Report Reference descriptor 已标明报告归属；对照 HijelHID 验证实现）
void BleTransport::sendKeyboardReport_() {
  if (!chrKeyboard || !reportReady_(1)) {
    lastNotifyOk_ = false;
    return;
  }
  // 预热：连接后首帧 notify 会被主机握手期丢弃，先发空报告垫场
  if (!primed_) {
    uint8_t empty[8] = {};
    chrKeyboard->setValue(empty, 8);
    if (!chrKeyboard->notify()) {
#if ARDUINO_USB_CDC_ON_BOOT
      Serial.println("[BLE] keyboard prime notify failed");
#endif
      lastNotifyOk_ = false;
      return;
    }
    primed_ = true;
    delay(50);
  }
  uint8_t report[8] = {state_.mods(), 0, 0, 0, 0, 0, 0, 0};
  memcpy(report + 2, state_.keys(), 6);
  chrKeyboard->setValue(report, sizeof(report));
  lastNotifyOk_ = chrKeyboard->notify();
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.printf("[BLE] keyboard report mods=%02X keys=%02X %02X %02X %02X %02X %02X ok=%u\n",
                report[0], report[2], report[3], report[4], report[5], report[6], report[7],
                static_cast<unsigned>(lastNotifyOk_));
#endif
}

void BleTransport::pressChord(uint8_t modMask, uint16_t usage) {
  if (!reportReady_(1)) {
#if ARDUINO_USB_CDC_ON_BOOT
    Serial.printf("[BLE] drop key=%02X connected=%u subscriptions=%02X\n",
                  usage, static_cast<unsigned>(connected_), subscriptions_);
#endif
    lastNotifyOk_ = false;
    return;
  }
  state_.pressChord(modMask, usage);
  sendKeyboardReport_();
}

void BleTransport::releaseChord(uint8_t modMask, uint16_t usage) {
  state_.releaseChord(modMask, usage);
  sendKeyboardReport_();
}

void BleTransport::releaseAll() {
  state_.releaseAll();
  sendKeyboardReport_();
  sendConsumerReport_();
}

void BleTransport::consumerPress(uint16_t usage) {
  if (!reportReady_(2)) return;
  state_.pressConsumer(usage);
  sendConsumerReport_();
}

void BleTransport::consumerRelease(uint16_t usage) {
  state_.releaseConsumer(usage);
  sendConsumerReport_();
}

void BleTransport::sendConsumerReport_() {
  if (!chrConsumer || !reportReady_(2)) return;
  uint16_t usage = state_.consumerUsage();
  uint8_t report[2] = {static_cast<uint8_t>(usage & 0xFF),
                       static_cast<uint8_t>(usage >> 8)};
  chrConsumer->setValue(report, 2);
  chrConsumer->notify();
}

void BleTransport::mouseWheel(int8_t dy) {
  if (!chrMouse || !reportReady_(3)) return;
  uint8_t report[4] = {0, 0, 0, static_cast<uint8_t>(dy)};  // 按钮, X, Y, 滚轮
  chrMouse->setValue(report, 4);
  chrMouse->notify();
}

}  // namespace navio
