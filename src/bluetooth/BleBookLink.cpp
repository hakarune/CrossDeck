#include "BleBookLink.h"

#if FREEINK_CAP_BLE_HID_HOST

#include <Arduino.h>
#include <BlePageTurner.h>
#include <HalMemory.h>
#include <Logging.h>
#include <Memory.h>
#include <NimBLEDevice.h>
#include <esp_mac.h>

#include <algorithm>
#include <atomic>

namespace bookpush {
namespace {

// The same four are in CrossDeck-apps, docs/send/protocol.js.
constexpr char SERVICE[] = "c0d30001-5b1e-4c5a-9d2a-7a4e0b8c1f60";
constexpr char CONTROL[] = "c0d30002-5b1e-4c5a-9d2a-7a4e0b8c1f60";
constexpr char DATA[] = "c0d30003-5b1e-4c5a-9d2a-7a4e0b8c1f60";
constexpr char STATUS[] = "c0d30004-5b1e-4c5a-9d2a-7a4e0b8c1f60";

constexpr uint16_t MTU = MAX_PACKET + 3;  // one packet fills one packet on the air
constexpr size_t RING_SIZES[] = {16384, 8192};
// What the Bluetooth stack takes at most (lib/BlePageTurner/src/RadioPolicy.h), the smaller ring, and room for
// the screen and the card beside them.
constexpr size_t NEEDED_BYTES = 52 * 1024 + 8192 + 12 * 1024;
constexpr uint32_t CODE_WAIT_MS = 30000;  // a sender that never says the code gives its place up

enum Kind : uint8_t { CONTROL_PACKET, DATA_PACKET };

// Shared with the Bluetooth task.
PacketRing ring;
std::atomic<uint16_t> peer{BLE_HS_CONN_HANDLE_NONE};
std::atomic<bool> joined{false};
std::atomic<bool> left{false};
NimBLECharacteristic* status = nullptr;

struct ServerEvents final : NimBLEServerCallbacks {
  void onConnect(NimBLEServer* server, NimBLEConnInfo& info) override {
    peer.store(info.getConnHandle());
    joined.store(true);
    // Short waits between packets (7.5 to 15 ms), 6 s without a sign of life ends it.
    server->updateConnParams(info.getConnHandle(), 6, 12, 0, 600);
    server->setDataLen(info.getConnHandle(), 251);
  }
  void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) override {
    peer.store(BLE_HS_CONN_HANDLE_NONE);
    left.store(true);
  }
};

struct PacketEvents final : NimBLECharacteristicCallbacks {
  explicit PacketEvents(const Kind kind) : kind(kind) {}
  void onWrite(NimBLECharacteristic* characteristic, NimBLEConnInfo&) override {
    const NimBLEAttValue value = characteristic->getValue();
    // A full ring drops the packet; the sender notices and sends it again.
    ring.push(kind, value.data(), value.size());
  }
  const Kind kind;
};

ServerEvents serverEvents;
PacketEvents controlEvents{CONTROL_PACKET};
PacketEvents dataEvents{DATA_PACKET};

}  // namespace

BleBookLink::Start BleBookLink::start() {
  if (started) return Start::Ok;
  if (!bleturner::stopNow(3000)) return Start::Failed;

  const auto heap = HalMemory::getInternalHeap();
  LOG_INF("BTRX", "Start: free=%zu largest=%zu", heap.freeBytes, heap.largestBlockBytes);
  if (heap.freeBytes < NEEDED_BYTES) return Start::NoMemory;

  uint8_t mac[6] = {};
  esp_read_mac(mac, ESP_MAC_BT);
  char label[24];
  snprintf(label, sizeof(label), "CrossDeck %02X%02X", mac[4], mac[5]);
  deviceName = label;

  if (!NimBLEDevice::init(deviceName)) {
    LOG_ERR("BTRX", "Bluetooth did not start");
    NimBLEDevice::deinit(true);
    return Start::Failed;
  }
  started = true;

  // After the stack: it needs the larger blocks.
  for (const size_t size : RING_SIZES) {
    if (size > RING_SIZES[1] && HalMemory::getInternalHeap().freeBytes < size + 24 * 1024) continue;
    memory = makeUniqueNoThrow<uint8_t[]>(size);
    if (memory) {
      memorySize = size;
      break;
    }
  }
  if (!memory) {
    stop();
    return Start::NoMemory;
  }
  ring.use(memory.get(), memorySize);
  peer.store(BLE_HS_CONN_HANDLE_NONE);
  joined.store(false);
  left.store(false);

  NimBLEDevice::setMTU(MTU);
  NimBLEServer* server = NimBLEDevice::createServer();
  server->setCallbacks(&serverEvents, false);
  server->advertiseOnDisconnect(false);  // poll() does it, once the old sender's book is dropped
  NimBLEService* service = server->createService(SERVICE);
  if (!service) {
    stop();
    return Start::Failed;
  }
  auto* control = service->createCharacteristic(CONTROL, NIMBLE_PROPERTY::WRITE, MAX_PACKET);
  auto* data = service->createCharacteristic(DATA, NIMBLE_PROPERTY::WRITE_NR, MAX_PACKET);
  status = service->createCharacteristic(STATUS, NIMBLE_PROPERTY::NOTIFY, 20);
  if (!control || !data || !status) {
    stop();
    return Start::Failed;
  }
  control->setCallbacks(&controlEvents);
  data->setCallbacks(&dataEvents);

  NimBLEAdvertising* advertising = NimBLEDevice::getAdvertising();
  advertising->enableScanResponse(true);  // the service and the name do not fit in one packet
  advertising->addServiceUUID(SERVICE);
  advertising->setName(deviceName);
  if (!server->start() || !NimBLEDevice::startAdvertising()) {
    LOG_ERR("BTRX", "Advertising did not start");
    stop();
    return Start::Failed;
  }
  const auto after = HalMemory::getInternalHeap();
  LOG_INF("BTRX", "Ready as %s: ring=%zu free=%zu largest=%zu", deviceName.c_str(), memorySize, after.freeBytes,
          after.largestBlockBytes);
  return Start::Ok;
}

void BleBookLink::stop() {
  if (!started) return;
  started = false;
  status = nullptr;
  // Ends the connection and the Bluetooth task, so nothing writes to the ring any more.
  if (!NimBLEDevice::deinit(true)) {
    LOG_ERR("BTRX", "Bluetooth did not stop");
    memory.release();  // its task may still write there: better lost than reused
  }
  ring.use(nullptr, 0);
  memory.reset();
  memorySize = 0;
}

bool BleBookLink::connected() const { return peer.load() != BLE_HS_CONN_HANDLE_NONE; }

bool BleBookLink::poll(BookReceiver& receiver, const uint32_t now) {
  if (!started) return false;
  if (left.exchange(false)) {
    ring.drop();
    receiver.disconnected();
    NimBLEDevice::startAdvertising();
    return true;
  }
  if (joined.exchange(false)) connectedAt = now;
  if (connected() && (receiver.locked() || (!receiver.allowed() && now - connectedAt > CODE_WAIT_MS))) {
    NimBLEDevice::getServer()->disconnect(peer.load());
    connectedAt = now;
  }

  uint8_t packet[MAX_PACKET];
  uint8_t kind = 0;
  size_t len = 0;
  int count = 0;
  while (count < 64 && !left.load() && ring.pop(kind, packet, sizeof(packet), len)) {
    if (kind == CONTROL_PACKET) {
      receiver.control(packet, len, now);
    } else {
      receiver.data(packet, len, now);
    }
    count++;
  }
  receiver.tick(now);
  return count > 0;
}

bool BleBookLink::send(const uint8_t* data, const size_t len) {
  const uint16_t to = peer.load();
  return started && status && to != BLE_HS_CONN_HANDLE_NONE && status->notify(data, len, to);
}

uint16_t BleBookLink::chunkSize() {
  const uint16_t mtu = connected() ? NimBLEDevice::getServer()->getPeerMTU(peer.load()) : 0;
  // 3 bytes of the packet are Bluetooth's, 4 are the offset.
  return static_cast<uint16_t>(std::clamp<int>(mtu, 23, MTU) - 7);
}

uint32_t BleBookLink::windowSize() {
  const uint32_t chunk = chunkSize();
  const uint32_t packets = memorySize * 9 / 10 / (chunk + 4 + PacketRing::OVERHEAD);
  return std::max<uint32_t>(1, packets - 2) * chunk;
}

}  // namespace bookpush

#endif  // FREEINK_CAP_BLE_HID_HOST
