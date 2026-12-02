#include "camera_dither.h"
#include <esp_camera.h>

namespace {

// GOOUUU ESP32-S3-CAM pinout from Hardware/ESP32S3CAM-Pin.jpg
constexpr int CAM_PIN_PWDN = -1;
constexpr int CAM_PIN_RESET = -1;
constexpr int CAM_PIN_XCLK = 15;
constexpr int CAM_PIN_SIOD = 4;
constexpr int CAM_PIN_SIOC = 5;

constexpr int CAM_PIN_D7 = 16;
constexpr int CAM_PIN_D6 = 17;
constexpr int CAM_PIN_D5 = 18;
constexpr int CAM_PIN_D4 = 12;
constexpr int CAM_PIN_D3 = 10;
constexpr int CAM_PIN_D2 = 8;
constexpr int CAM_PIN_D1 = 9;
constexpr int CAM_PIN_D0 = 11;
constexpr int CAM_PIN_VSYNC = 6;
constexpr int CAM_PIN_HREF = 7;
constexpr int CAM_PIN_PCLK = 13;

bool g_cameraReady = false;

}  // namespace

bool initCamera() {
  if (g_cameraReady) return true;

  camera_config_t config{};
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = CAM_PIN_D0;
  config.pin_d1 = CAM_PIN_D1;
  config.pin_d2 = CAM_PIN_D2;
  config.pin_d3 = CAM_PIN_D3;
  config.pin_d4 = CAM_PIN_D4;
  config.pin_d5 = CAM_PIN_D5;
  config.pin_d6 = CAM_PIN_D6;
  config.pin_d7 = CAM_PIN_D7;
  config.pin_xclk = CAM_PIN_XCLK;
  config.pin_pclk = CAM_PIN_PCLK;
  config.pin_vsync = CAM_PIN_VSYNC;
  config.pin_href = CAM_PIN_HREF;
  config.pin_sccb_sda = CAM_PIN_SIOD;
  config.pin_sccb_scl = CAM_PIN_SIOC;
  config.pin_pwdn = CAM_PIN_PWDN;
  config.pin_reset = CAM_PIN_RESET;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_RGB565;
  config.frame_size = FRAMESIZE_QQVGA;  // 160x120
  config.jpeg_quality = 12;
  config.fb_count = 1;
  config.fb_location = psramFound() ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;
  config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Camera init failed: 0x%x\n", err);
    return false;
  }
  g_cameraReady = true;
  return true;
}

bool capturePhotoDitherBWR(uint8_t *outBlack, uint8_t *outRed, String &outError) {
  if (!g_cameraReady && !initCamera()) {
    outError = "摄像头初始化失败（请检查排线或供电）";
    return false;
  }

  // Discard one stale frame for fresher exposure
  camera_fb_t *stale = esp_camera_fb_get();
  if (stale) esp_camera_fb_return(stale);

  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) {
    outError = "拍照获取图像失败";
    return false;
  }

  const int srcW = fb->width;
  const int srcH = fb->height;
  const uint16_t *rgb565 = reinterpret_cast<const uint16_t *>(fb->buf);

  // Center-crop square region from 160x120 and sample to 80x80
  const int cropSide = (srcW < srcH) ? srcW : srcH;
  const int cropX0 = (srcW - cropSide) / 2;
  const int cropY0 = (srcH - cropSide) / 2;

  static int16_t lum[PHOTO_OUT_H][PHOTO_OUT_W];
  static uint8_t redMask[PHOTO_OUT_H][PHOTO_OUT_W];

  for (int y = 0; y < PHOTO_OUT_H; ++y) {
    int sy = cropY0 + (y * cropSide) / PHOTO_OUT_H;
    for (int x = 0; x < PHOTO_OUT_W; ++x) {
      int sx = cropX0 + (x * cropSide) / PHOTO_OUT_W;
      uint16_t px = rgb565[sy * srcW + sx];
      // Big-endian RGB565 from OV2640
      px = static_cast<uint16_t>((px >> 8) | (px << 8));
      int r = ((px >> 11) & 0x1F) * 255 / 31;
      int g = ((px >> 5) & 0x3F) * 255 / 63;
      int b = (px & 0x1F) * 255 / 31;

      int yLum = (r * 77 + g * 150 + b * 29) >> 8;
      lum[y][x] = static_cast<int16_t>(yLum);
      // Highlight strong warm/red tones on the red e-ink plane
      redMask[y][x] = (r > 135 && r - g > 48 && r - b > 48) ? 1 : 0;
    }
  }
  esp_camera_fb_return(fb);

  // Floyd-Steinberg dithering for Black/White, with Red highlights preserved
  for (int y = 0; y < PHOTO_OUT_H; ++y) {
    for (int x = 0; x < PHOTO_OUT_W; ++x) {
      const int idx = y * PHOTO_OUT_W + x;
      if (redMask[y][x]) {
        outBlack[idx] = 0;
        outRed[idx] = 1;
        continue;
      }
      int16_t oldVal = lum[y][x];
      int16_t newVal = (oldVal < 128) ? 0 : 255;
      int16_t err = oldVal - newVal;
      outBlack[idx] = (newVal == 0) ? 1 : 0;
      outRed[idx] = 0;

      if (x + 1 < PHOTO_OUT_W) lum[y][x + 1] += (err * 7) / 16;
      if (y + 1 < PHOTO_OUT_H) {
        if (x > 0) lum[y + 1][x - 1] += (err * 3) / 16;
        lum[y + 1][x] += (err * 5) / 16;
        if (x + 1 < PHOTO_OUT_W) lum[y + 1][x + 1] += err / 16;
      }
    }
  }
  return true;
}
