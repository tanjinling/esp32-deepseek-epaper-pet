#include "epd_canvas.h"
#include "secrets.h"
#include <U8g2lib.h>
#include <time.h>

namespace {

// Offscreen 296x128 monochrome buffer used purely for U8g2 UTF-8 font & shape rasterization.
U8G2_IL3820_V2_296X128_F_4W_SW_SPI u8g2(U8G2_R0, U8X8_PIN_NONE, U8X8_PIN_NONE, U8X8_PIN_NONE, U8X8_PIN_NONE, U8X8_PIN_NONE);

// 16x16 base pixel-art cat icons (drawn at 4x4 = 64x64) for crisp retro charm.
// '.' = white, '#' = black, 'R' = red
const char *const CAT_HAPPY[16] = {
    "..##........##..",
    ".#..#......#..#.",
    ".#...######...#.",
    ".#............#.",
    "#..............#",
    "#..##......##..#",
    "#.#..#....#..#.#",
    "#..............#",
    "#..R........R..#",
    "#......##......#",
    "#....#....#....#",
    ".#....####....#.",
    "..##........##..",
    ".#..########..#.",
    ".#............#.",
    "..############..",
};

const char *const CAT_NORMAL[16] = {
    "..##........##..",
    ".#..#......#..#.",
    ".#...######...#.",
    ".#............#.",
    "#..............#",
    "#...##....##...#",
    "#...##....##...#",
    "#..............#",
    "#..R........R..#",
    "#......##......#",
    "#.....####.....#",
    ".#............#.",
    "..##........##..",
    ".#..########..#.",
    ".#............#.",
    "..############..",
};

const char *const CAT_SLEEPY[16] = {
    "..##........##..",
    ".#..#......#..#.",
    ".#...######...#.",
    ".#............#.",
    "#..............#",
    "#..###....###..#",
    "#..............#",
    "#..............#",
    "#......##......#",
    "#.....####.....#",
    "#..............#",
    ".#....RRRR....#.",
    "..##........##..",
    ".#..########..#.",
    ".#............#.",
    "..############..",
};

const char *const CAT_HUNGRY[16] = {
    "..##........##..",
    ".#..#......#..#.",
    ".#...######...#.",
    ".#............#.",
    "#..............#",
    "#..###....###..#",
    "#..#.#....#.#..#",
    "#..............#",
    "#......##......#",
    "#.....RRRR.....#",
    "#....R....R....#",
    ".#....RRRR....#.",
    "..##........##..",
    ".#..########..#.",
    ".#............#.",
    "..############..",
};

const char *const CAT_EXCITED[16] = {
    "..##...RR...##..",
    ".#..#.RRRR.#..#.",
    ".#...######...#.",
    ".#............#.",
    "#..............#",
    "#..#.#....#.#..#",
    "#...#......#...#",
    "#..............#",
    "#..R........R..#",
    "#.....####.....#",
    "#....#....#....#",
    ".#....####....#.",
    "..##........##..",
    ".#..########..#.",
    ".#............#.",
    "..############..",
};

int utf8CharLen(uint8_t lead) {
  if ((lead & 0x80) == 0x00) return 1;
  if ((lead & 0xE0) == 0xC0) return 2;
  if ((lead & 0xF0) == 0xE0) return 3;
  if ((lead & 0xF8) == 0xF0) return 4;
  return 1;
}

void copyU8g2ToPlane(uint8_t *dstPlane) {
  const uint8_t *buf = u8g2.getBufferPtr();
  const int tileW = u8g2.getBufferTileWidth();
  const int stride = tileW * 8;
  for (int y = 0; y < EPD_H; ++y) {
    const int tileRowOffset = (y >> 3) * stride;
    const uint8_t bitMask = static_cast<uint8_t>(1U << (y & 7));
    for (int x = 0; x < EPD_W; ++x) {
      if (buf[tileRowOffset + x] & bitMask) {
        const int byteIdx = y * (EPD_W / 8) + (x >> 3);
        dstPlane[byteIdx] |= static_cast<uint8_t>(0x80U >> (x & 7));
      }
    }
  }
}

}  // namespace

void EpdCanvas::begin() {
  u8g2.begin();
  u8g2.enableUTF8Print();
  clear();
}

void EpdCanvas::clear() {
  memset(black_, 0, sizeof(black_));
  memset(red_, 0, sizeof(red_));
}

void EpdCanvas::setPixel(int x, int y, bool black, bool red) {
  if (x < 0 || x >= EPD_W || y < 0 || y >= EPD_H) return;
  const int byteIdx = y * (EPD_W / 8) + (x >> 3);
  const uint8_t mask = static_cast<uint8_t>(0x80U >> (x & 7));
  if (black) {
    black_[byteIdx] |= mask;
  } else {
    black_[byteIdx] &= static_cast<uint8_t>(~mask);
  }
  if (red) {
    red_[byteIdx] |= mask;
  } else {
    red_[byteIdx] &= static_cast<uint8_t>(~mask);
  }
}

void EpdCanvas::drawPetSprite(int x0, int y0, PetEmotion emotion) {
  const char *const *sprite = CAT_NORMAL;
  switch (emotion) {
    case PetEmotion::Happy: sprite = CAT_HAPPY; break;
    case PetEmotion::Sleepy: sprite = CAT_SLEEPY; break;
    case PetEmotion::Hungry: sprite = CAT_HUNGRY; break;
    case PetEmotion::Excited: sprite = CAT_EXCITED; break;
    case PetEmotion::Thinking:
    case PetEmotion::Normal:
    default: sprite = CAT_NORMAL; break;
  }

  constexpr int SCALE = 4;
  for (int row = 0; row < 16; ++row) {
    for (int col = 0; col < 16; ++col) {
      char ch = sprite[row][col];
      if (ch == '.') continue;
      bool isBlack = (ch == '#');
      bool isRed = (ch == 'R');
      for (int dy = 0; dy < SCALE; ++dy) {
        for (int dx = 0; dx < SCALE; ++dx) {
          setPixel(x0 + col * SCALE + dx, y0 + row * SCALE + dy, isBlack, isRed);
        }
      }
    }
  }
}

void EpdCanvas::drawWrappedChinese(int x0, int y0, int maxW, int lineH, int maxLines, const String &utf8) {
  int line = 0;
  int idx = 0;
  const int len = static_cast<int>(utf8.length());
  while (idx < len && line < maxLines) {
    String currentLine;
    while (idx < len) {
      int clen = utf8CharLen(static_cast<uint8_t>(utf8[idx]));
      if (idx + clen > len) clen = len - idx;
      String nextChar = utf8.substring(idx, idx + clen);
      if (nextChar == "\n") {
        idx += clen;
        break;
      }
      String candidate = currentLine + nextChar;
      if (u8g2.getUTF8Width(candidate.c_str()) > maxW && currentLine.length() > 0) {
        break;
      }
      currentLine = candidate;
      idx += clen;
    }
    u8g2.drawUTF8(x0, y0 + line * lineH, currentLine.c_str());
    ++line;
  }
}

void EpdCanvas::renderPetScreen(const PetState &state,
                                const uint8_t *photoBlack,
                                const uint8_t *photoRed,
                                int photoW,
                                int photoH) {
  clear();

  // 1. Render black layer using U8g2
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_wqy12_t_gb2312a);

  // Header bar
  u8g2.drawUTF8(6, 14, PET_NAME);

  time_t now = time(nullptr);
  char timeBuf[24] = "--/-- --:--";
  if (now >= 1735689600) {
    time_t local = now + 8 * 3600;
    struct tm tmNow;
    gmtime_r(&local, &tmNow);
    snprintf(timeBuf, sizeof(timeBuf), "%02d/%02d %02d:%02d",
             tmNow.tm_mon + 1, tmNow.tm_mday, tmNow.tm_hour, tmNow.tm_min);
  }
  u8g2.drawUTF8(180, 14, timeBuf);

  char statBuf[40];
  snprintf(statBuf, sizeof(statBuf), "心情%d 饿%d", state.mood, state.hunger);
  u8g2.drawUTF8(46, 14, statBuf);
  u8g2.drawHLine(4, 18, EPD_W - 8);

  // Left frame (keep within 120px height so 122px glass never clips bottom border)
  u8g2.drawRFrame(4, 22, 90, 96, 4);
  if (!state.hasPhoto || !photoBlack || !photoRed) {
    u8g2.drawUTF8(14, 112, emotionToString(state.emotion));
  } else {
    u8g2.drawUTF8(22, 112, "CAM SNAP");
  }

  // Right speech bubble
  u8g2.drawRFrame(98, 22, 154, 96, 6);
  drawWrappedChinese(104, 38, 142, 16, 5, state.lastReply);
  copyU8g2ToPlane(black_);

  // 2. Render red accents (ASCII + crisp pixel heart, avoiding missing Unicode glyphs)
  if (state.hasPhoto && photoBlack && photoRed) {
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_wqy12_t_gb2312a);
    u8g2.drawUTF8(220, 112, "NEW");
    copyU8g2ToPlane(red_);
  }

  // Crisp 7x6 pixel red heart next to pet name
  static const char *const HEART[6] = {
      ".##.##.",
      "#######",
      "#######",
      ".#####.",
      "..###..",
      "...#...",
  };
  for (int hy = 0; hy < 6; ++hy) {
    for (int hx = 0; hx < 7; ++hx) {
      if (HEART[hy][hx] == '#') {
        setPixel(34 + hx, 7 + hy, false, true);
      }
    }
  }

  // 3. Draw either pixel pet sprite or dithered camera photo in the left frame
  if (state.hasPhoto && photoBlack && photoRed && photoW > 0 && photoH > 0) {
    const int xOff = 9;
    const int yOff = 24;
    for (int y = 0; y < photoH && yOff + y < EPD_H; ++y) {
      for (int x = 0; x < photoW && xOff + x < EPD_W; ++x) {
        const int idx = y * photoW + x;
        const bool b = photoBlack[idx] != 0;
        const bool r = photoRed[idx] != 0;
        if (b || r) {
          setPixel(xOff + x, yOff + y, b, r);
        }
      }
    }
  } else {
    drawPetSprite(17, 27, state.emotion);
  }
}
