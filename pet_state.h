#pragma once
#include <Arduino.h>

enum class PetEmotion {
  Happy,
  Normal,
  Sleepy,
  Hungry,
  Excited,
  Thinking,
};

struct PetState {
  int mood = 80;
  int hunger = 25;   // 0 = full, 100 = starving
  int energy = 85;
  PetEmotion emotion = PetEmotion::Happy;
  String lastUserMsg = "";
  String lastReply = "你好呀！我是墨墨，快点喂我或者跟我聊天吧~";
  bool hasPhoto = false;
  uint32_t lastInteractionMs = 0;
  uint32_t lastDecayMs = 0;
};

int clampStat(int value);
const char *emotionToString(PetEmotion e);
PetEmotion parseEmotionTag(const String &tag);
void applyFeed(PetState &state);
void applyPetting(PetState &state);
void tickPetDecay(PetState &state, uint32_t nowMs);
