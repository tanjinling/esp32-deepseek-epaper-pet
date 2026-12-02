#pragma once
#include <Arduino.h>
#include "pet_state.h"

constexpr int EPD_W = 256;
constexpr int EPD_H = 128;
constexpr size_t EPD_PLANE_BYTES = (EPD_W * EPD_H) / 8;  // 4096 bytes

class EpdCanvas {
 public:
  void begin();
  void clear();
  void setPixel(int x, int y, bool black, bool red = false);
  void renderPetScreen(const PetState &state, const uint8_t *photoBlack, const uint8_t *photoRed, int photoW, int photoH);

  const uint8_t *blackPlane() const { return black_; }
  const uint8_t *redPlane() const { return red_; }

 private:
  uint8_t black_[EPD_PLANE_BYTES]{};
  uint8_t red_[EPD_PLANE_BYTES]{};

  void drawPetSprite(int x0, int y0, PetEmotion emotion);
  void drawWrappedChinese(int x0, int y0, int maxW, int lineH, int maxLines, const String &utf8);
};
