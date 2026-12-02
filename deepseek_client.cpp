#include "deepseek_client.h"
#include "secrets.h"
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <time.h>

namespace {

String jsonEscape(const String &input) {
  String out;
  out.reserve(input.length() + 16);
  for (size_t i = 0; i < input.length(); ++i) {
    char c = input[i];
    switch (c) {
      case '\"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (static_cast<uint8_t>(c) >= 0x20) {
          out += c;
        }
        break;
    }
  }
  return out;
}

void appendUtf8(String &out, uint32_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (cp >> 18));
    out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// Extracts the first "content":"..." string inside DeepSeek's response JSON.
bool extractAssistantContent(const String &json, String &outContent) {
  int msgIdx = json.indexOf("\"message\"");
  if (msgIdx < 0) msgIdx = 0;
  int keyIdx = json.indexOf("\"content\"", msgIdx);
  if (keyIdx < 0) return false;
  int colonIdx = json.indexOf(':', keyIdx + 9);
  if (colonIdx < 0) return false;
  int quoteStart = json.indexOf('"', colonIdx + 1);
  if (quoteStart < 0) return false;

  String result;
  for (int i = quoteStart + 1; i < static_cast<int>(json.length()); ++i) {
    char c = json[i];
    if (c == '"') {
      outContent = result;
      return true;
    }
    if (c == '\\' && i + 1 < static_cast<int>(json.length())) {
      char next = json[++i];
      switch (next) {
        case '"': result += '"'; break;
        case '\\': result += '\\'; break;
        case '/': result += '/'; break;
        case 'n': result += ' '; break;
        case 'r': break;
        case 't': result += ' '; break;
        case 'u':
          if (i + 4 < static_cast<int>(json.length())) {
            int h0 = hexVal(json[i + 1]);
            int h1 = hexVal(json[i + 2]);
            int h2 = hexVal(json[i + 3]);
            int h3 = hexVal(json[i + 4]);
            if (h0 >= 0 && h1 >= 0 && h2 >= 0 && h3 >= 0) {
              uint32_t cp = (h0 << 12) | (h1 << 8) | (h2 << 4) | h3;
              appendUtf8(result, cp);
              i += 4;
            }
          }
          break;
        default: result += next; break;
      }
    } else {
      result += c;
    }
  }
  return false;
}

String buildTimeContext() {
  time_t now = time(nullptr);
  if (now < 1735689600) {
    return "未知时间";
  }
  time_t local = now + 8 * 3600;
  struct tm tmNow;
  gmtime_r(&local, &tmNow);
  char buf[32];
  snprintf(buf, sizeof(buf), "%02d:%02d", tmNow.tm_hour, tmNow.tm_min);
  return String(buf);
}

void splitEmotionAndText(const String &raw, PetEmotion &outEmotion, String &outText) {
  String s = raw;
  s.trim();
  if (s.startsWith("[")) {
    int closeIdx = s.indexOf(']');
    if (closeIdx > 1 && closeIdx < 16) {
      outEmotion = parseEmotionTag(s.substring(1, closeIdx));
      outText = s.substring(closeIdx + 1);
      outText.trim();
      return;
    }
  }
  outEmotion = PetEmotion::Happy;
  outText = s;
}

}  // namespace

bool askDeepSeek(const PetState &state,
                 const String &eventType,
                 const String &userMessage,
                 String &outReply,
                 PetEmotion &outEmotion,
                 String &outError) {
  if (WiFi.status() != WL_CONNECTED) {
    outError = "Wi-Fi 未连接";
    return false;
  }
  if (DEEPSEEK_API_KEY[0] == '\0') {
    outError = "尚未填写 DEEPSEEK_API_KEY";
    return false;
  }

  String systemPrompt =
      String("你是养在ESP32-S3桌面墨水屏里的电子宠物「") + PET_NAME +
      "」，你的底层AI模型是 DeepSeek（" + DEEPSEEK_MODEL +
      "）。你性格机灵、有点毒舌又粘人。请严格用简体中文回复，"
      "总字数控制在15到42个汉字之间，不要使用Markdown和emoji。"
      "每次回复必须在最前面加上一个情绪标签，只能从以下选一个："
      "[happy] [normal] [sleepy] [hungry] [excited]。"
      "例如：[happy] 主人你终于理我啦，今天也要加油哦！";

  String userPrompt = "当前时间：" + buildTimeContext() +
                      "；心情：" + String(state.mood) + "/100" +
                      "；饥饿度：" + String(state.hunger) + "/100" +
                      "；精力：" + String(state.energy) + "/100" +
                      "；事件类型：" + eventType;
  if (userMessage.length() > 0) {
    userPrompt += "；主人说：" + userMessage;
  }

  String payload = "{\"model\":\"";
  payload += jsonEscape(DEEPSEEK_MODEL);
  payload += "\",\"thinking\":{\"type\":\"disabled\"},\"max_tokens\":100,\"temperature\":0.85,\"messages\":[";
  payload += "{\"role\":\"system\",\"content\":\"" + jsonEscape(systemPrompt) + "\"},";
  payload += "{\"role\":\"user\",\"content\":\"" + jsonEscape(userPrompt) + "\"}";
  payload += "]}";

  WiFiClientSecure client;
  client.setInsecure();
  client.setTimeout(15000);

  HTTPClient http;
  if (!http.begin(client, "https://api.deepseek.com/chat/completions")) {
    outError = "无法初始化 HTTPS 连接";
    return false;
  }
  http.setTimeout(15000);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Authorization", String("Bearer ") + DEEPSEEK_API_KEY);

  int code = http.POST(payload);
  String body = http.getString();
  http.end();

  if (code != 200) {
    outError = "DeepSeek HTTP " + String(code);
    Serial.printf("DeepSeek error (%d): %s\n", code, body.c_str());
    return false;
  }

  String content;
  if (!extractAssistantContent(body, content)) {
    outError = "解析 DeepSeek 返回失败";
    return false;
  }

  splitEmotionAndText(content, outEmotion, outReply);
  if (outReply.length() == 0) {
    outReply = "嗯？我刚刚走神了...";
  }
  return true;
}
