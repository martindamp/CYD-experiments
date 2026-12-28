#include "scenery.h"
#include <math.h>
#include "match.h"

namespace {
constexpr float RAD = 0.017453293f;
constexpr int STAND_TOP = 18, BOARD_Y = 39, PITCH_Y = 54;   // top of the stand, boards and grass

Rgb blend(Rgb a, Rgb b, float f) {
  return {(uint8_t)(a.r + (b.r - a.r) * f), (uint8_t)(a.g + (b.g - a.g) * f), (uint8_t)(a.b + (b.b - a.b) * f)};
}

void floodlight(Canvas& c, int x, bool on, int foot) {
  const uint16_t steel = on ? rgbBE(80, 92, 120) : rgbBE(130, 140, 155);
  c.fillRect(x - 1, 8, 2, foot - 8, steel);
  c.fillRect(x - 9, 2, 18, 7, steel);
  for (int r = 0; r < 2; r++)
    for (int i = 0; i < 4; i++)
      c.fillRect(x - 7 + i * 4, 3 + r * 3, 2, 2, on ? rgbBE(255, 252, 215) : rgbBE(205, 215, 225));
}
}  // namespace

float sunElevation(long long epoch, float* hourAngleDeg) {
  double n = epoch / 86400.0 - 10957.5;                       // days since J2000.0
  double g = fmod(357.529 + 0.98560028 * n, 360.0) * RAD;
  double q = fmod(280.459 + 0.98564736 * n, 360.0);
  double L = (q + 1.915 * sin(g) + 0.020 * sin(2 * g)) * RAD;
  double e = 23.439 * RAD;
  double dec = asin(sin(e) * sin(L));
  double ra = atan2(cos(e) * sin(L), cos(L)) / RAD;
  double gmst = fmod(280.46061837 + 360.98564736629 * n, 360.0);
  double ha = fmod(gmst + SITE_LON - ra, 360.0);
  while (ha > 180) ha -= 360;
  while (ha < -180) ha += 360;
  if (hourAngleDeg) *hourAngleDeg = (float)ha;
  return (float)(asin(sin(SITE_LAT * RAD) * sin(dec) +
                      cos(SITE_LAT * RAD) * cos(dec) * cos(ha * RAD)) / RAD);
}

Sky skyAt(long long epoch) {
  Sky s;
  float ha;
  float el = sunElevation(epoch, &ha);
  float f = (el + 6.0f) / 8.0f;          // dark below -6 deg (civil twilight), day above +2
  s.day = f < 0 ? 0 : f > 1 ? 1 : f;
  float x = 0.5f + ha / 260.0f;
  s.sunX = x < 0 ? 0 : x > 1 ? 1 : x;
  return s;
}

void drawScenery(Canvas& c, const Sky& sky, const Kit& kit, const View& v, double anim, bool party,
                 const Ticker* news) {
  const int STAND_Y = STAND_TOP - (int)lroundf(5 * v.z);   // the stand comes closer too
  const float d = sky.day;
  const float glow = 1 - fabsf(2 * d - 1);       // strongest in the middle of dawn/dusk

  for (int y = max(0, c.y0); y < min(STAND_Y, c.y0 + c.h); y++) {
    float h = y / (float)STAND_Y;
    Rgb s = blend({10, 18, 42}, {(uint8_t)(110 + 50 * h), (uint8_t)(185 + 25 * h), 245}, d);
    s = blend(s, {240, 130, 80}, glow * (0.3f + 0.5f * h));
    c.hline(0, y, SCR_W, be(s));
  }
  if (c.y0 < STAND_Y) {
    if (d < 0.4f) {
      uint32_t r = 12345;
      for (int i = 0; i < 26; i++) {
        r = r * 1664525u + 1013904223u;
        c.fillRect((r >> 8) % SCR_W, (r >> 20) % STAND_Y, 1, 1, rgbBE(140, 155, 190));
      }
      c.fillCircle(212, 9, 6, rgbBE(250, 225, 165));
      c.fillCircle(215, 7, 5, rgbBE(12, 22, 48));
    } else {
      c.fillCircle(200 + (int)(40 * sky.sunX), 10, 6, rgbBE(255, 225, 70));
    }
    floodlight(c, 111, d < 0.5f, STAND_Y);
    floodlight(c, 262, d < 0.5f, STAND_Y);
  }

  // the stand: rows of supporters in the team's colours, jumping when there is a goal
  const float light = 0.42f + 0.58f * d;
  if (c.y0 < BOARD_Y && c.y0 + c.h > STAND_Y) {
    c.fillRect(0, STAND_Y, SCR_W, BOARD_Y - STAND_Y, be(blend({24, 28, 44}, {92, 98, 112}, d)));
    c.fillRect(0, STAND_Y, SCR_W, 2, be(blend({70, 80, 105}, {190, 196, 205}, d)));
    const uint16_t coat[4] = {be(shade(kit.shirt, light)), be(shade(kit.second, light)),
                              be(shade(kit.shirt, light * 0.8f)), be(shade({70, 80, 110}, light))};
    const float grow = 1 + 0.2f * v.z;
    const int body = v.z > 0.6f ? 5 : 4;
    const uint16_t face = be(shade({240, 190, 150}, light));
    for (int row = 0; row < 3; row++)
      for (int i = 0; i < 64; i++) {
        uint32_t r = (uint32_t)(row * 64 + i + 1) * 2654435761u;
        if ((r >> 28) == 0) continue;                       // an empty seat
        int x = v.X(i * 5 + (row & 1) * 2), y = BOARD_Y - (int)lroundf((20 - row * 7) * grow);
        if (x < -8 || x > SCR_W) continue;
        double beat = fmod(anim * (party ? 3.5 : 0.35) + (r >> 8 & 255) / 256.0, 1.0);
        if (beat < (party ? 0.5 : 0.04)) y -= party ? 2 : 1;
        c.fillRect(x + 1, y, body - 2, 2, face);
        c.fillRect(x, y + 2, body, body, coat[r >> 16 & 3]);
        if (d < 0.5f && party && beat < 0.06) c.fillRect(x, y, 3, 3, rgbBE(255, 255, 255));   // camera
      }
  }

  // boards beside the pitch: the club's name and news roll past
  if (c.y0 < PITCH_Y && c.y0 + c.h > BOARD_Y) {
    const Rgb board = shade(kit.shirt, 0.6f + 0.4f * d);
    c.fillRect(0, BOARD_Y, SCR_W, PITCH_Y - BOARD_Y, be(board));
    char name[sizeof kit.name];
    fontText(kit.name, name, sizeof name);
    const uint16_t ink = be(inkOn(board, kit.second));
    const Rgb gold = inkOn(board, {255, 220, 90});
    const int items = news ? news->count : 0;
    int w = Canvas::textMidW(name) + 42;               // the name, then the news
    auto width = [&](int i) { return Canvas::textMidW(news->item[i].label) + 8 + Canvas::textMidW(news->item[i].text) + 42; };
    for (int i = 0; i < items; i++) w += width(i);
    int x = -(int)fmod(anim * (items ? 46 : 20), (double)w);
    auto dot = [&](int end) { c.fillCircle(end - 22, BOARD_Y + 7, 2, ink); };
    while (x < SCR_W && w > 42) {
      c.textMid(x, BOARD_Y + 2, name, ink);
      x += Canvas::textMidW(name) + 42;
      dot(x);
      for (int i = 0; i < items && x < SCR_W; i++) {
        int end = x + width(i);
        if (end > 0) {
          c.textMid(x, BOARD_Y + 2, news->item[i].label, be(gold));
          c.textMid(x + Canvas::textMidW(news->item[i].label) + 8, BOARD_Y + 2, news->item[i].text, ink);
          dot(end);
        }
        x = end;
      }
    }
  }

  // the pitch: mown stripes, wider towards the viewer
  const Rgb g0 = blend({18, 78, 44}, {58, 150, 58}, d), g1 = blend({22, 90, 50}, {68, 164, 66}, d);
  for (int y = PITCH_Y, k = 0, n = 15; y < SCR_H; k++) {
    int end = v.Y(PITCH_Y + 15 * (k + 1) + 3 * k * (k + 1) / 2);
    n = end > y ? end - y : 1;
    c.fillRect(0, y, SCR_W, n, be(k & 1 ? g1 : g0));
    y += n;
  }
  const uint16_t line = be(blend(g1, {255, 255, 255}, 0.45f));
  c.fillRect(0, PITCH_Y + 1, SCR_W, 1, line);
  c.fillRect(v.X(160), PITCH_Y + 1, 1, SCR_H - PITCH_Y, line);
  if (v.z < 0.8f) c.fillRect(0, v.Y(SCR_H - 5), SCR_W, 1, line);
  const int left = v.edgeX(34), right = v.edgeX(SCR_W - 35), top = v.Y(MID_Y - 54), bottom = v.Y(MID_Y + 54);
  if (left >= 0) {                               // goal area in front of each goal
    c.fillRect(left, top, 1, bottom - top, line);
    c.fillRect(right, top, 1, bottom - top, line);
    for (int y : {top, bottom}) {
      c.fillRect(0, y, left + 1, 1, line);
      c.fillRect(right, y, SCR_W - right, 1, line);
    }
  }
  const int r = 26 + (int)lroundf(5 * v.z), cx = v.X(160), cy = v.Y(MID_Y);
  c.fillCircle(cx, cy, r, line);
  c.fillCircle(cx, cy, r - 1, be(g0));
}
