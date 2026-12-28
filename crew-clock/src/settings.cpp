#include "settings.h"
#include <stdio.h>
#include "board.h"

namespace {
constexpr int ROW_Y = 28, ROW_H = 30, ROWS = 6, FOOT_Y = 212;
constexpr int BTN_X = 160, BTN_W = 154, STEP_W = 40;

const char* const LABEL[ROWS] = {"Brightness day", "Brightness night", "Dim at night",
                                 "Scenery", "Colours", "Flip screen"};

void button(Canvas& c, int x, int y, int w, const char* s, uint16_t fill) {
  c.fillRect(x, y, w, ROW_H - 4, fill);
  c.rect(x, y, w, ROW_H - 4, rgbBE(110, 130, 170));
  c.text(x + (w - Canvas::textW(s, 1)) / 2, y + 9, s, rgbBE(235, 240, 255));
}
}  // namespace

void Settings::sanitize() {
  auto level = [](uint8_t v) { return (uint8_t)(v < 1 ? 1 : v > 10 ? 10 : v); };
  brightDay = level(brightDay);
  brightNight = level(brightNight);
  if (dim > DIM_OFF) dim = DIM_CLOCK;
  if (theme > THEME_NIGHT) theme = THEME_AUTO;
  if (color > COLOR_VIVID) color = COLOR_NORMAL;
  flip = flip ? 1 : 0;
}

uint8_t backlightDuty(int level) {
  static const uint8_t DUTY[10] = {8, 16, 28, 48, 66, 90, 120, 160, 205, 255};  // even to the eye
  return DUTY[level < 1 ? 0 : level > 10 ? 9 : level - 1];
}

bool isDimmed(const Settings& s, int hour, float daylight) {
  if (s.dim == DIM_OFF) return false;
  if (s.dim == DIM_SUN) return daylight < 0.5f;
  return hour >= 22 || hour < 7;
}

void drawSettings(Canvas& c, const Settings& s, const char* info) {
  c.clear(rgbBE(14, 22, 42));
  c.text(8, 6, "SETTINGS", rgbBE(255, 210, 90), 2);
  for (int r = 0; r < ROWS; r++) {
    int y = ROW_Y + r * ROW_H;
    c.hline(0, y, SCR_W, rgbBE(36, 50, 84));
    c.text(8, y + 11, LABEL[r], rgbBE(200, 212, 240));
    if (r < 2) {                                 // - level bar +
      int v = r == 0 ? s.brightDay : s.brightNight;
      button(c, BTN_X, y + 2, STEP_W, "-", rgbBE(40, 62, 110));
      button(c, BTN_X + BTN_W - STEP_W, y + 2, STEP_W, "+", rgbBE(40, 62, 110));
      for (int i = 0; i < 10; i++)
        c.fillRect(BTN_X + STEP_W + 4 + i * 7, y + 20 - i, 5, 4 + i,
                   i < v ? rgbBE(255, 190, 50) : rgbBE(52, 66, 100));
    } else {
      static const char* const DIM[] = {"22:00 - 07:00", "Sunset to sunrise", "Never"};
      static const char* const THEME[] = {"Follows the sun", "Always day", "Always night"};
      static const char* const COLOR[] = {"Soft", "Normal", "Vivid"};
      const char* v = r == 2 ? DIM[s.dim] : r == 3 ? THEME[s.theme]
                    : r == 4 ? COLOR[s.color] : (s.flip ? "On" : "Off");
      button(c, BTN_X, y + 2, BTN_W, v, rgbBE(40, 62, 110));
    }
  }
  button(c, 8, FOOT_Y, 70, "UPDATE", rgbBE(40, 62, 110));
  button(c, 242, FOOT_Y, 70, "DONE", rgbBE(40, 120, 70));
  c.text(160 - Canvas::textW(info, 1) / 2, FOOT_Y + 9, info, rgbBE(140, 160, 200));
}

SettingsAction tapSettings(Settings& s, int x, int y) {
  if (y >= FOOT_Y - 2) {
    if (x < 90) return ACT_UPDATE;
    if (x > 230) return ACT_DONE;
    return ACT_NONE;
  }
  if (y < ROW_Y || x < BTN_X - 10) return ACT_NONE;
  int r = (y - ROW_Y) / ROW_H;
  if (r >= ROWS) return ACT_NONE;
  if (r < 2) {
    uint8_t& v = r == 0 ? s.brightDay : s.brightNight;
    if (x < BTN_X + STEP_W + 8) { if (v > 1) v--; }
    else if (x > BTN_X + BTN_W - STEP_W - 8) { if (v < 10) v++; }
    else return ACT_NONE;
    return r == 0 ? ACT_PREVIEW_DAY : ACT_PREVIEW_NIGHT;
  }
  if (r == 2) s.dim = (s.dim + 1) % 3;
  if (r == 3) s.theme = (s.theme + 1) % 3;
  if (r == 4) s.color = (s.color + 1) % 3;
  if (r == 5) s.flip = !s.flip;
  return ACT_CHANGED;
}

void colorFilter(uint16_t* buf, int n, uint8_t mode) {
  if (mode == COLOR_NORMAL) return;
  const int k = mode == COLOR_SOFT ? 3 : 6;      // saturation in quarters
  uint16_t last = 0, out = 0;                    // neighbouring pixels are often equal
  for (int i = 0; i < n; i++) {
    if (buf[i] != last) {
      last = buf[i];
      uint16_t c = swap16(last);
      int r5 = c >> 11, b5 = c & 31, g = (c >> 5) & 63;
      int r = r5 << 1 | r5 >> 4, b = b5 << 1 | b5 >> 4;           // all 0..63
      int lum = (r * 77 + g * 150 + b * 29) >> 8;
      r = constrain(lum + (r - lum) * k / 4, 0, 63);
      g = constrain(lum + (g - lum) * k / 4, 0, 63);
      b = constrain(lum + (b - lum) * k / 4, 0, 63);
      out = swap16((uint16_t)(((r >> 1) << 11) | (g << 5) | (b >> 1)));
    }
    buf[i] = out;
  }
}
