#include "settings.h"
#include <stdio.h>
#include "board.h"
#include "match.h"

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
  alarmOn = alarmOn ? 1 : 0;
  sound = sound ? 1 : 0;
  if (alarmHour > 23) alarmHour = 7;
  if (alarmMin > 59) alarmMin = 0;
  if (alarmDays > DAYS_ONCE) alarmDays = DAYS_ALL;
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
  button(c, 112, 1, 64, "WI-FI", rgbBE(40, 62, 110));
  button(c, 180, 1, 64, "TEAM", rgbBE(150, 40, 45));
  button(c, 248, 1, 64, "ALARM", rgbBE(150, 90, 30));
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
  if (y < ROW_Y) return x >= 246 ? ACT_ALARM : x >= 178 ? ACT_TEAM : x >= 108 ? ACT_WIFI : ACT_NONE;
  if (x < BTN_X - 10) return ACT_NONE;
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

bool Alarm::update(Settings& s, long long epoch, const struct tm& t) {
  if (on && epoch - since >= GIVE_UP_S) stop();           // nobody home
  if (snoozeAt && epoch >= snoozeAt) {
    snoozeAt = 0;
    since = epoch;
    on = true;
  }
  if (!s.alarmOn || t.tm_hour != s.alarmHour || t.tm_min != s.alarmMin || epoch / 60 == firedMinute)
    return false;
  bool weekend = t.tm_wday == 0 || t.tm_wday == 6;
  if ((s.alarmDays == DAYS_WEEK && weekend) || (s.alarmDays == DAYS_WEEKEND && !weekend)) return false;
  firedMinute = epoch / 60;
  since = epoch;
  snoozeAt = 0;
  on = true;
  if (s.alarmDays != DAYS_ONCE) return false;
  s.alarmOn = 0;
  return true;
}

void drawAlarmSettings(Canvas& c, const Settings& s) {
  static const char* const NAME[] = {"Alarm", "Hour", "Minute", "Repeat", "Sound (speaker)"};
  static const char* const DAYS[] = {"Every day", "Monday - Friday", "Saturday + Sunday", "Once"};
  c.clear(rgbBE(14, 22, 42));
  c.text(8, 6, "ALARM", rgbBE(255, 210, 90), 2);
  for (int r = 0; r < 5; r++) {
    int y = ROW_Y + r * ROW_H;
    c.hline(0, y, SCR_W, rgbBE(36, 50, 84));
    c.text(8, y + 11, NAME[r], rgbBE(200, 212, 240));
    if (r == 1 || r == 2) {
      char v[4];
      snprintf(v, sizeof v, "%02d", r == 1 ? s.alarmHour : s.alarmMin);
      button(c, BTN_X, y + 2, STEP_W, "-", rgbBE(40, 62, 110));
      button(c, BTN_X + BTN_W - STEP_W, y + 2, STEP_W, "+", rgbBE(40, 62, 110));
      c.text(BTN_X + BTN_W / 2 - 12, y + 7, v, rgbBE(255, 255, 255), 2);
    } else {
      const char* v = r == 0 ? (s.alarmOn ? "ON" : "OFF") : r == 3 ? DAYS[s.alarmDays]
                    : (s.sound ? "Whistle" : "Off");
      button(c, BTN_X, y + 2, BTN_W, v,
             r == 0 && s.alarmOn ? rgbBE(40, 120, 70) : rgbBE(40, 62, 110));
    }
  }
  c.text(8, ROW_Y + 5 * ROW_H + 12, "Hold - or + to run through the numbers", rgbBE(140, 160, 200));
  button(c, 8, FOOT_Y, 70, "TEST", rgbBE(40, 62, 110));
  button(c, 242, FOOT_Y, 70, "BACK", rgbBE(40, 120, 70));
}

SettingsAction tapAlarmSettings(Settings& s, int x, int y) {
  if (y >= FOOT_Y - 2) return x < 90 ? ACT_TEST : x > 230 ? ACT_BACK : ACT_NONE;
  if (y < ROW_Y || x < BTN_X - 10) return ACT_NONE;
  int r = (y - ROW_Y) / ROW_H;
  if (r == 0) s.alarmOn = !s.alarmOn;
  else if (r == 1 || r == 2) {
    int step = x < BTN_X + STEP_W + 8 ? -1 : x > BTN_X + BTN_W - STEP_W - 8 ? 1 : 0;
    if (!step) return ACT_NONE;
    if (r == 1) s.alarmHour = (s.alarmHour + 24 + step) % 24;
    else s.alarmMin = (s.alarmMin + 60 + step) % 60;
    s.alarmOn = 1;                               // setting a time arms the alarm
  } else if (r == 3) s.alarmDays = (s.alarmDays + 1) % 4;
  else if (r == 4) s.sound = !s.sound;
  else return ACT_NONE;
  return ACT_CHANGED;
}

void drawTeam(Canvas& c, const Kit& k, const char* address, const uint8_t* logo, double now) {
  static const char* const NAME[] = {"Shirt", "Second colour", "Pattern", "Shorts", "Socks"};
  static const char* const PAT[] = {"Plain", "Stripes", "Hoops", "Sleeves", "Halves"};
  const Rgb* const col[] = {&k.shirt, &k.second, nullptr, &k.shorts, &k.socks};
  c.clear(rgbBE(14, 22, 42));
  c.text(8, 6, "TEAM", rgbBE(255, 210, 90), 2);
  for (int r = 0; r < 5; r++) {
    int y = ROW_Y + r * ROW_H;
    c.hline(0, y, SCR_W, rgbBE(36, 50, 84));
    c.text(8, y + 11, NAME[r], rgbBE(200, 212, 240));
    button(c, BTN_X, y + 2, STEP_W, "<", rgbBE(40, 62, 110));
    button(c, BTN_X + BTN_W - STEP_W, y + 2, STEP_W, ">", rgbBE(40, 62, 110));
    if (col[r]) {
      c.fillRect(BTN_X + STEP_W + 6, y + 5, BTN_W - 2 * STEP_W - 12, 20, be(*col[r]));
      c.rect(BTN_X + STEP_W + 6, y + 5, BTN_W - 2 * STEP_W - 12, 20, rgbBE(110, 130, 170));
    } else {
      c.text(BTN_X + (BTN_W - Canvas::textW(PAT[k.pattern], 1)) / 2, y + 11, PAT[k.pattern], rgbBE(255, 255, 255));
    }
  }
  c.fillRect(6, 183, 86, 53, rgbBE(58, 150, 58));   // how it looks
  Pose p;
  p.x = 24;
  p.y = 232;
  drawPlayer(c, 1, p, k, now);
  drawLogo(c, 66, 210, LOGO_S, logo, k);
  c.text(100, 186, "Logo + club name: open", rgbBE(140, 160, 200));
  c.text(100, 198, address, rgbBE(255, 220, 120));
  button(c, 242, FOOT_Y, 70, "BACK", rgbBE(40, 120, 70));
}

SettingsAction tapTeam(Kit& k, int x, int y) {
  if (y >= FOOT_Y - 2) return x > 230 ? ACT_BACK : ACT_NONE;
  if (y < ROW_Y || x < BTN_X - 10) return ACT_NONE;
  int r = (y - ROW_Y) / ROW_H;
  int step = x < BTN_X + STEP_W + 8 ? -1 : x > BTN_X + BTN_W - STEP_W - 8 ? 1 : 0;
  if (r > 4 || !step) return ACT_NONE;
  if (r == 0) cycleColour(k.shirt, step);
  if (r == 1) cycleColour(k.second, step);
  if (r == 2) k.pattern = (k.pattern + PATTERNS + step) % PATTERNS;
  if (r == 3) cycleColour(k.shorts, step);
  if (r == 4) cycleColour(k.socks, step);
  return ACT_CHANGED;
}

void drawRinging(Canvas& c, const char* hhmm, bool flash) {
  c.clear(flash ? rgbBE(255, 255, 255) : rgbBE(190, 30, 20));
  uint16_t ink = flash ? rgbBE(190, 30, 20) : rgbBE(255, 255, 255);
  c.text(160 - Canvas::textW("ALARM", 3) / 2, 24, "ALARM", ink, 3);
  c.text(160 - Canvas::textW(hhmm, 8) / 2, 70, hhmm, ink, 8);
  const uint16_t btn = rgbBE(14, 22, 42), white = rgbBE(255, 255, 255);
  c.fillRect(10, 165, 145, 65, btn);
  c.fillRect(165, 165, 145, 65, btn);
  c.text(82 - Canvas::textW("SNOOZE", 2) / 2, 182, "SNOOZE", white, 2);
  c.text(82 - Canvas::textW("9 min", 1) / 2, 208, "9 min", white);
  c.text(237 - Canvas::textW("STOP", 3) / 2, 186, "STOP", white, 3);
}

SettingsAction tapRinging(int x, int y) {
  if (y < 150) return ACT_NONE;                  // only the buttons, not a stray touch
  return x < 160 ? ACT_SNOOZE : ACT_STOP;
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
