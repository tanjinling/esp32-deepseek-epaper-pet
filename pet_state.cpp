#include "pet_state.h"

int clampStat(int value) {
  if (value < 0) return 0;
  if (value > 100) return 100;
  return value;
}

const char *emotionToString(PetEmotion e) {
  switch (e) {
    case PetEmotion::Happy: return "happy";
    case PetEmotion::Sleepy: return "sleepy";
    case PetEmotion::Hungry: return "hungry";
    case PetEmotion::Excited: return "excited";
    case PetEmotion::Thinking: return "thinking";
    case PetEmotion::Normal:
    default: return "normal";
  }
}

PetEmotion parseEmotionTag(const String &tag) {
  String lower = tag;
  lower.toLowerCase();
  if (lower == "happy") return PetEmotion::Happy;
  if (lower == "sleepy") return PetEmotion::Sleepy;
  if (lower == "hungry") return PetEmotion::Hungry;
  if (lower == "excited") return PetEmotion::Excited;
  if (lower == "thinking") return PetEmotion::Thinking;
  return PetEmotion::Normal;
}

void applyFeed(PetState &state) {
  state.hunger = clampStat(state.hunger - 30);
  state.mood = clampStat(state.mood + 12);
  state.energy = clampStat(state.energy + 8);
  state.emotion = PetEmotion::Happy;
  state.lastInteractionMs = millis();
}

void applyPetting(PetState &state) {
  state.mood = clampStat(state.mood + 15);
  state.energy = clampStat(state.energy - 3);
  state.emotion = PetEmotion::Excited;
  state.lastInteractionMs = millis();
}

void tickPetDecay(PetState &state, uint32_t nowMs) {
  constexpr uint32_t DECAY_INTERVAL_MS = 10UL * 60UL * 1000UL;
  if (nowMs - state.lastDecayMs < DECAY_INTERVAL_MS) {
    return;
  }
  state.lastDecayMs = nowMs;
  state.hunger = clampStat(state.hunger + 4);
  state.energy = clampStat(state.energy - 3);
  if (state.hunger >= 75) {
    state.mood = clampStat(state.mood - 5);
    state.emotion = PetEmotion::Hungry;
  } else if (state.energy <= 20) {
    state.emotion = PetEmotion::Sleepy;
  }
}
