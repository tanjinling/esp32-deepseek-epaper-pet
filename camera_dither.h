#pragma once
#include <Arduino.h>

constexpr int PHOTO_OUT_W = 80;
constexpr int PHOTO_OUT_H = 80;

bool initCamera();
bool capturePhotoDitherBWR(uint8_t *outBlack, uint8_t *outRed, String &outError);
