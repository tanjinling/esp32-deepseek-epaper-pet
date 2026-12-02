#include <Arduino.h>
#include <WebServer.h>
#include <WiFi.h>
#include <time.h>

#include "ble_epd.h"
#include "camera_dither.h"
#include "deepseek_client.h"
#include "epd_canvas.h"
#include "pet_state.h"
#include "secrets.h"
#include "web_ui.h"

WebServer server(80);
PetState petState;
EpdCanvas canvas;

uint8_t photoBlack[PHOTO_OUT_W * PHOTO_OUT_H]{};
uint8_t photoRed[PHOTO_OUT_W * PHOTO_OUT_H]{};
bool wifiPrinted = false;
bool pendingEpdPush = false;
String epdStatus = "等待同步实体墨水屏";

String jsonEscapeSimple(const String &s) {
  String out;
  out.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); ++i) {
    char c = s[i];
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (c == '\n') {
      out += "\\n";
    } else if (static_cast<uint8_t>(c) >= 0x20) {
      out += c;
    }
  }
  return out;
}

void redrawCanvas() {
  canvas.renderPetScreen(
      petState,
      petState.hasPhoto ? photoBlack : nullptr,
      petState.hasPhoto ? photoRed : nullptr,
      PHOTO_OUT_W,
      PHOTO_OUT_H);
  pendingEpdPush = true;
  epdStatus = "正在准备推送到墨水屏...";
}

void handleRoot() {
  server.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
}

void handleState() {
  String json = "{";
  json += "\"mood\":" + String(petState.mood) + ",";
  json += "\"hunger\":" + String(petState.hunger) + ",";
  json += "\"energy\":" + String(petState.energy) + ",";
  json += "\"emotion\":\"" + String(emotionToString(petState.emotion)) + "\",";
  json += "\"hasPhoto\":" + String(petState.hasPhoto ? "true" : "false") + ",";
  json += "\"epdStatus\":\"" + jsonEscapeSimple(epdStatus) + "\",";
  json += "\"reply\":\"" + jsonEscapeSimple(petState.lastReply) + "\"";
  json += "}";
  server.send(200, "application/json; charset=utf-8", json);
}

void handleCanvasBin() {
  static uint8_t combined[EPD_PLANE_BYTES * 2];
  memcpy(combined, canvas.blackPlane(), EPD_PLANE_BYTES);
  memcpy(combined + EPD_PLANE_BYTES, canvas.redPlane(), EPD_PLANE_BYTES);
  server.send_P(200, "application/octet-stream", reinterpret_cast<const char *>(combined), sizeof(combined));
}

void handleChat() {
  String msg = server.arg("msg");
  msg.trim();
  if (msg.length() == 0) {
    server.send(400, "application/json; charset=utf-8", "{\"ok\":false,\"error\":\"消息不能为空\"}");
    return;
  }

  petState.lastUserMsg = msg;
  petState.mood = clampStat(petState.mood + 3);
  petState.lastInteractionMs = millis();

  String reply;
  PetEmotion emo = petState.emotion;
  String err;
  bool ok = askDeepSeek(petState, "主人发来消息聊天", msg, reply, emo, err);
  if (ok) {
    petState.lastReply = reply;
    petState.emotion = emo;
    redrawCanvas();
    server.send(200, "application/json; charset=utf-8",
                "{\"ok\":true,\"reply\":\"" + jsonEscapeSimple(reply) + "\"}");
  } else {
    petState.lastReply = "网络开小差了：" + err;
    redrawCanvas();
    server.send(200, "application/json; charset=utf-8",
                "{\"ok\":false,\"error\":\"" + jsonEscapeSimple(err) + "\"}");
  }
}

void handleAction() {
  String type = server.arg("type");
  String eventDesc;
  if (type == "feed") {
    applyFeed(petState);
    eventDesc = "主人刚刚喂我吃了好吃的";
  } else if (type == "pet") {
    applyPetting(petState);
    eventDesc = "主人刚刚摸了摸我的头";
  } else if (type == "clear_photo") {
    petState.hasPhoto = false;
    petState.emotion = PetEmotion::Happy;
    redrawCanvas();
    server.send(200, "application/json; charset=utf-8", "{\"ok\":true}");
    return;
  } else {
    server.send(400, "application/json; charset=utf-8", "{\"ok\":false,\"error\":\"未知动作\"}");
    return;
  }

  String reply;
  PetEmotion emo = petState.emotion;
  String err;
  if (askDeepSeek(petState, eventDesc, "", reply, emo, err)) {
    petState.lastReply = reply;
    petState.emotion = emo;
    redrawCanvas();
    server.send(200, "application/json; charset=utf-8", "{\"ok\":true}");
  } else {
    petState.lastReply = (type == "feed") ? "真香！不过 DeepSeek 没连上：" + err
                                          : "蹭蹭主人~（" + err + "）";
    redrawCanvas();
    server.send(200, "application/json; charset=utf-8",
                "{\"ok\":false,\"error\":\"" + jsonEscapeSimple(err) + "\"}");
  }
}

void handlePhoto() {
  String camErr;
  if (!capturePhotoDitherBWR(photoBlack, photoRed, camErr)) {
    server.send(200, "application/json; charset=utf-8",
                "{\"ok\":false,\"error\":\"" + jsonEscapeSimple(camErr) + "\"}");
    return;
  }
  petState.hasPhoto = true;
  petState.lastInteractionMs = millis();

  String reply;
  PetEmotion emo = PetEmotion::Excited;
  String aiErr;
  if (askDeepSeek(petState, "主人刚刚用摄像头拍了一张照片，请用可爱又有点毒舌的语气给这张抓拍配一句旁白", "", reply, emo, aiErr)) {
    petState.lastReply = reply;
    petState.emotion = emo;
    redrawCanvas();
    server.send(200, "application/json; charset=utf-8", "{\"ok\":true}");
  } else {
    petState.lastReply = "咔嚓！照片已拍好，但 DeepSeek 暂时没连上：" + aiErr;
    redrawCanvas();
    server.send(200, "application/json; charset=utf-8",
                "{\"ok\":false,\"error\":\"" + jsonEscapeSimple(aiErr) + "\"}");
  }
}

void handleSyncEpd() {
  pendingEpdPush = true;
  epdStatus = "正在同步到墨水屏...";
  server.send(200, "application/json; charset=utf-8", "{\"ok\":true}");
}

void setup() {
  Serial.begin(115200);
  delay(1500);

  canvas.begin();
  redrawCanvas();

  if (WIFI_SSID[0] == '\0') {
    Serial.println("Fill in WIFI_SSID, WIFI_PASSWORD, and DEEPSEEK_API_KEY in secrets.h.");
    return;
  }

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  configTime(0, 0, "ntp.aliyun.com", "cn.pool.ntp.org", "ntp.tencent.com");
  initBleEpd();

  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/canvas.bin", HTTP_GET, handleCanvasBin);
  server.on("/api/chat", HTTP_POST, handleChat);
  server.on("/api/action", HTTP_POST, handleAction);
  server.on("/api/photo", HTTP_POST, handlePhoto);
  server.on("/api/sync_epd", HTTP_POST, handleSyncEpd);
  server.begin();
  Serial.println("Esp32DeepSeekPet started. Waiting for Wi-Fi...");
}

void loop() {
  if (WiFi.status() == WL_CONNECTED && !wifiPrinted) {
    wifiPrinted = true;
    Serial.printf("Wi-Fi connected! Open http://%s/ on your phone.\n",
                  WiFi.localIP().toString().c_str());
  }
  server.handleClient();
  if (pendingEpdPush) {
    pendingEpdPush = false;
    String status;
    pushCanvasToEpd(canvas.blackPlane(), canvas.redPlane(), status);
    epdStatus = status;
    Serial.println("BLE EPD: " + epdStatus);
  }
  tickPetDecay(petState, millis());
  delay(5);
}
