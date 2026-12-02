#pragma once
#include <Arduino.h>

void initBleEpd();
bool pushCanvasToEpd(const uint8_t *blackLandscape, const uint8_t *redLandscape, String &outStatus);
