#include "ble_epd.h"
#include "epd_canvas.h"
#include "secrets.h"
#include <BLEDevice.h>

namespace {

const BLEUUID OEPL_SERVICE_UUID(static_cast<uint16_t>(0x1337));
const BLEUUID OEPL_CHAR_UUID(static_cast<uint16_t>(0x1337));

constexpr size_t BLOCK_DATA_SIZE = 4096;
constexpr size_t BLOCK_PART_DATA_SIZE = 230;
constexpr size_t IMAGE_TOTAL_BYTES = EPD_PLANE_BYTES * 2;  // 8192

uint8_t g_oeplImage[IMAGE_TOTAL_BYTES];
uint8_t g_blockBuf[4 + BLOCK_DATA_SIZE];  // 4-byte header + 4096 bytes
size_t g_blockLen = 0;
int g_currentBlockId = -1;
int g_packetIndex = 0;
int g_totalPackets = 0;

volatile bool g_transferDone = false;
volatile bool g_transferOk = false;
volatile int g_pendingBlockReq = -1;
volatile bool g_sendNextPacket = false;
volatile bool g_retryPacket = false;
String g_lastMsg;

BLEClient *g_client = nullptr;
BLERemoteCharacteristic *g_char = nullptr;

bool g_foundTarget = false;
BLEAddress g_targetAddr("00:00:00:00:00:00");
uint8_t g_targetAddrType = 0;
String g_targetName;

class TagScanCallbacks : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice dev) override {
    String name = dev.haveName() ? dev.getName() : String("");
    const bool matches = TAG_NAME[0] != '\0'
        ? name.equalsIgnoreCase(TAG_NAME)
        : name.startsWith("ATC_") || name.startsWith("atc_");
    if (matches) {
      g_foundTarget = true;
      g_targetAddr = dev.getAddress();
      g_targetAddrType = dev.getAddressType();
      g_targetName = name;
      BLEDevice::getScan()->stop();
    }
  }
};

TagScanCallbacks g_scanCallbacks;

uint32_t computeCrc32(const uint8_t *data, size_t len) {
  uint32_t crc = 0xFFFFFFFFUL;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (int j = 0; j < 8; ++j) {
      crc = (crc & 1) ? ((crc >> 1) ^ 0xEDB88320UL) : (crc >> 1);
    }
  }
  return crc ^ 0xFFFFFFFFUL;
}

// Rotate 256x128 landscape (black+red) -> 128x256 portrait (black+red) for HS_EL5102.
void buildPortraitOeplImage(const uint8_t *blackLand, const uint8_t *redLand) {
  memset(g_oeplImage, 0, sizeof(g_oeplImage));
  uint8_t *blackPort = g_oeplImage;
  uint8_t *redPort = g_oeplImage + EPD_PLANE_BYTES;

  for (int ly = 0; ly < EPD_H; ++ly) {
    for (int lx = 0; lx < EPD_W; ++lx) {
      const int srcIdx = ly * (EPD_W / 8) + (lx >> 3);
      const uint8_t srcMask = static_cast<uint8_t>(0x80U >> (lx & 7));
      const bool isB = (blackLand[srcIdx] & srcMask) != 0;
      const bool isR = (redLand[srcIdx] & srcMask) != 0;
      if (!isB && !isR) continue;

      const int px = ly;
      const int py = (EPD_W - 1) - lx;
      const int dstIdx = py * 16 + (px >> 3);  // 128px wide = 16 bytes/row
      const uint8_t dstMask = static_cast<uint8_t>(0x80U >> (px & 7));
      if (isB) blackPort[dstIdx] |= dstMask;
      if (isR) redPort[dstIdx] |= dstMask;
    }
  }
}

void sendCmdBytes(const uint8_t *data, size_t len) {
  if (g_char && g_client && g_client->isConnected()) {
    bool ok = g_char->writeValue(const_cast<uint8_t *>(data), len, true);
    if (!ok) {
      Serial.printf("BLE write failed len=%u\n", static_cast<unsigned>(len));
    }
  }
}

void sendSimpleCmd(uint8_t b0, uint8_t b1) {
  uint8_t cmd[2] = {b0, b1};
  sendCmdBytes(cmd, 2);
}

void prepareBlock(int blockId) {
  const size_t offset = static_cast<size_t>(blockId) * BLOCK_DATA_SIZE;
  if (offset >= IMAGE_TOTAL_BYTES) return;
  const size_t chunkLen = min(BLOCK_DATA_SIZE, IMAGE_TOTAL_BYTES - offset);

  uint16_t sum = 0;
  for (size_t i = 0; i < chunkLen; ++i) {
    uint8_t b = g_oeplImage[offset + i];
    g_blockBuf[4 + i] = b;
    sum += b;
  }
  g_blockBuf[0] = static_cast<uint8_t>(chunkLen & 0xFF);
  g_blockBuf[1] = static_cast<uint8_t>((chunkLen >> 8) & 0xFF);
  g_blockBuf[2] = static_cast<uint8_t>(sum & 0xFF);
  g_blockBuf[3] = static_cast<uint8_t>((sum >> 8) & 0xFF);

  g_blockLen = 4 + chunkLen;
  g_currentBlockId = blockId;
  g_packetIndex = 0;
  g_totalPackets = static_cast<int>((g_blockLen + BLOCK_PART_DATA_SIZE - 1) / BLOCK_PART_DATA_SIZE);
}

void sendCurrentPacket() {
  if (g_packetIndex >= g_totalPackets) return;
  uint8_t pkt[2 + 3 + BLOCK_PART_DATA_SIZE];
  memset(pkt, 0, sizeof(pkt));
  pkt[0] = 0x00;
  pkt[1] = 0x65;
  pkt[3] = static_cast<uint8_t>(g_currentBlockId);
  pkt[4] = static_cast<uint8_t>(g_packetIndex);

  const size_t start = static_cast<size_t>(g_packetIndex) * BLOCK_PART_DATA_SIZE;
  const size_t avail = (start < g_blockLen) ? min(BLOCK_PART_DATA_SIZE, g_blockLen - start) : 0;
  if (avail > 0) {
    memcpy(pkt + 5, g_blockBuf + start, avail);
  }

  uint32_t total = 0;
  for (size_t i = 3; i < sizeof(pkt); ++i) {
    total += pkt[i];
  }
  pkt[2] = static_cast<uint8_t>(total & 0xFF);
  sendCmdBytes(pkt, sizeof(pkt));
}

void notifyCallback(BLERemoteCharacteristic *, uint8_t *data, size_t len, bool) {
  if (len < 2) return;
  const uint16_t cmd = (static_cast<uint16_t>(data[0]) << 8) | data[1];
  Serial.printf("BLE notify cmd=0x%04X len=%u\n", cmd, static_cast<unsigned>(len));
  switch (cmd) {
    case 0x00C6:
      if (len >= 12) {
        g_pendingBlockReq = data[11];  // BlockRequest.blockId
      }
      break;
    case 0x00C5:
      g_sendNextPacket = true;
      break;
    case 0x00C4:
      g_retryPacket = true;
      break;
    case 0x00C7:
      g_lastMsg = "墨水屏刷新成功";
      g_transferOk = true;
      g_transferDone = true;
      break;
    case 0x00C8:
      g_lastMsg = "墨水屏已是最新画面";
      g_transferOk = true;
      g_transferDone = true;
      break;
    default:
      break;
  }
}

}  // namespace

void initBleEpd() {
  BLEDevice::init("");
  BLEDevice::setMTU(251);
  BLEScan *scan = BLEDevice::getScan();
  scan->setAdvertisedDeviceCallbacks(&g_scanCallbacks, false);
  scan->setActiveScan(true);
  scan->setInterval(100);
  scan->setWindow(99);
  g_client = BLEDevice::createClient();
}

bool pushCanvasToEpd(const uint8_t *blackLandscape, const uint8_t *redLandscape, String &outStatus) {
  if (!g_client) {
    outStatus = "BLE 未初始化";
    return false;
  }

  buildPortraitOeplImage(blackLandscape, redLandscape);

  BLEScan *scan = BLEDevice::getScan();
  g_foundTarget = false;
  g_targetName = "";
  scan->clearResults();
  scan->start(10, false);

  if (!g_foundTarget) {
    scan->clearResults();
    outStatus = "未扫到 ATC_ 价签（可按价签右上角按键唤醒后点“同步墨水屏”）";
    return false;
  }

  String foundName = g_targetName;
  scan->clearResults();

  if (g_client->isConnected()) {
    g_client->disconnect();
  }
  bool connected = g_client->connect(g_targetAddr, g_targetAddrType, 8000);
  if (!connected) {
    delay(200);
    connected = g_client->connect(g_targetAddr, g_targetAddrType, 8000);
  }
  if (!connected) {
    outStatus = "连接 " + foundName + " 失败";
    return false;
  }
  g_client->setMTU(251);

  BLERemoteService *svc = g_client->getService(OEPL_SERVICE_UUID);
  g_char = svc ? svc->getCharacteristic(OEPL_CHAR_UUID) : nullptr;
  if (!g_char) {
    g_client->disconnect();
    outStatus = "未找到 0x1337 传图特征";
    return false;
  }

  g_transferDone = false;
  g_transferOk = false;
  g_pendingBlockReq = -1;
  g_sendNextPacket = false;
  g_retryPacket = false;
  g_lastMsg = "";

  if (g_char->canNotify()) {
    g_char->registerForNotify(notifyCallback);
  }
  delay(80);

  // Send 0064 + AvailDataInfo (19 bytes total)
  const uint32_t crc = computeCrc32(g_oeplImage, IMAGE_TOTAL_BYTES);
  uint8_t fullInfo[19] = {0};
  fullInfo[0] = 0x00;
  fullInfo[1] = 0x64;
  fullInfo[2] = 0xFF;
  fullInfo[3] = static_cast<uint8_t>(crc & 0xFF);
  fullInfo[4] = static_cast<uint8_t>((crc >> 8) & 0xFF);
  fullInfo[5] = static_cast<uint8_t>((crc >> 16) & 0xFF);
  fullInfo[6] = static_cast<uint8_t>((crc >> 24) & 0xFF);
  fullInfo[11] = static_cast<uint8_t>(IMAGE_TOTAL_BYTES & 0xFF);
  fullInfo[12] = static_cast<uint8_t>((IMAGE_TOTAL_BYTES >> 8) & 0xFF);
  fullInfo[15] = 0x21;  // 2-color BWR raw image
  sendCmdBytes(fullInfo, sizeof(fullInfo));

  const uint32_t startMs = millis();
  while (!g_transferDone && (millis() - startMs) < 25000) {
    if (g_pendingBlockReq >= 0) {
      int blk = g_pendingBlockReq;
      g_pendingBlockReq = -1;
      sendSimpleCmd(0x00, 0x02);
      delay(40);
      prepareBlock(blk);
      sendCurrentPacket();
    } else if (g_sendNextPacket) {
      g_sendNextPacket = false;
      ++g_packetIndex;
      if (g_packetIndex < g_totalPackets) {
        sendCurrentPacket();
      }
    } else if (g_retryPacket) {
      g_retryPacket = false;
      delay(80);
      sendCurrentPacket();
    }
    delay(5);
  }

  if (g_transferOk) {
    sendSimpleCmd(0x00, 0x03);
    delay(50);
  } else if (g_lastMsg.length() == 0) {
    g_lastMsg = "传图超时";
  }

  g_client->disconnect();
  g_char = nullptr;
  outStatus = foundName + ": " + g_lastMsg;
  return g_transferOk;
}
