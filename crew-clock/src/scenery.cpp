#include "scenery.h"
#include <math.h>
#include "crew.h"

namespace {
constexpr float RAD = 0.017453293f;

uint16_t blend(int r0, int g0, int b0, int r1, int g1, int b1, float f) {
  return rgbBE(r0 + (int)((r1 - r0) * f), g0 + (int)((g1 - g0) * f), b0 + (int)((b1 - b0) * f));
}
#define NIGHT_DAY(nr, ng, nb, dr, dg, db) blend(nr, ng, nb, dr, dg, db, d)

void cloud(Canvas& c, int x, int y, uint16_t col) {
  c.fillCircle(x, y, 6, col);
  c.fillCircle(x + 9, y - 4, 8, col);
  c.fillCircle(x + 19, y, 6, col);
  c.fillRect(x, y, 20, 7, col);
}

void crane(Canvas& c, float d, double anim) {
  uint16_t col = NIGHT_DAY(52, 82, 128, 230, 165, 20);
  c.fillRect(6, 36, 2, FLOOR_Y - 36, col);       // lattice mast
  c.fillRect(17, 36, 2, FLOOR_Y - 36, col);
  for (int y = 40; y < FLOOR_Y - 10; y += 11) {
    c.thickLine(7, y, 17, y + 10, 1, col);
    c.thickLine(17, y, 7, y + 10, 1, col);
  }
  c.fillRect(1, 36, 128, 2, col);                // jib
  c.fillRect(19, 42, 110, 1, col);
  for (int x = 19; x < 125; x += 8) {
    c.thickLine(x, 42, x + 4, 37, 1, col);
    c.thickLine(x + 4, 37, x + 8, 42, 1, col);
  }
  c.thickLine(12, 22, 100, 36, 1, col);
  c.thickLine(12, 22, 2, 36, 1, col);
  c.fillRect(11, 22, 2, 14, col);
  c.fillRect(11, 20, 3, 3, rgbBE(255, 80, 60));
  c.fillRect(19, 43, 9, 8, col);                 // cabin with window
  c.fillRect(21, 45, 5, 3, NIGHT_DAY(220, 180, 100, 180, 220, 250));
  int hx = 74 + (int)lroundf(1.6f * sinf((float)fmod(anim, 6.2831853)));   // swaying hook
  c.thickLine(74, 42, hx, 62, 1, col);
  c.fillRect(hx - 3, 62, 7, 4, rgbBE(200, 150, 70));
}

void cone(Canvas& c, int x) {
  for (int i = 0; i < 11; i++)
    c.fillRect(x - 1 - i / 3, FLOOR_Y - 12 + i, 3 + 2 * (i / 3), 1,
               (i == 4 || i == 5) ? rgbBE(250, 245, 230) : rgbBE(240, 110, 30));
  c.fillRect(x - 6, FLOOR_Y - 2, 13, 2, rgbBE(200, 85, 20));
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

void drawScenery(Canvas& c, const Sky& sky, double anim) {
  const float d = sky.day;
  const float glow = 1 - fabsf(2 * d - 1);       // strongest in the middle of dawn/dusk

  // sky gradient (only the rows of this strip)
  for (int y = max(0, c.y0); y < min(FLOOR_Y, c.y0 + c.h); y++) {
    float v = (y / 4) * 4 / (float)FLOOR_Y;
    int nr = 12 + (int)(32 * v), ng = 24 + (int)(56 * v), nb = 48 + (int)(72 * v);
    int dr = 80 + (int)(100 * v), dg = 160 + (int)(70 * v), db = 235 + (int)(18 * v);
    int r = nr + (int)((dr - nr) * d) + (int)(150 * glow * v * v);
    int g = ng + (int)((dg - ng) * d) + (int)(30 * glow * v * v);
    int b = nb + (int)((db - nb) * d) - (int)(40 * glow * v * v);
    c.hline(0, y, SCR_W, rgbBE(constrain(r, 0, 255), constrain(g, 0, 255), constrain(b, 0, 255)));
  }

  static int8_t hill[SCR_W];
  static bool ready = false;
  if (!ready) {
    for (int x = 0; x < SCR_W; x++)
      hill[x] = (int8_t)(34 + 12 * sinf(x * 0.021f + 1.0f) + 6 * sinf(x * 0.057f));
    ready = true;
  }

  if (d < 0.4f) {                                // stars, a few of them twinkling
    uint32_t r = 12345;
    for (int i = 0; i < 70; i++) {
      r = r * 1664525u + 1013904223u;
      int x = (r >> 8) % SCR_W;
      r = r * 1664525u + 1013904223u;
      int y = 18 + (r >> 8) % 160;
      bool bright = i % 7 == 0 && fmod(anim + i * 0.37, 2.4) < 1.4;
      c.fillRect(x, y, bright ? 2 : 1, bright ? 2 : 1,
                 bright ? rgbBE(230, 240, 255) : rgbBE(120, 140, 180));
    }
  }

  if (d < 0.5f) {                                // crescent moon
    c.fillCircle(218, 30, 13, rgbBE(250, 225, 165));
    c.fillCircle(224, 25, 12, rgbBE(14, 27, 54));
  } else {                                       // sun travelling across the sky
    int sx = 140 + (int)(100 * sky.sunX), sy = 30;
    for (int k = 0; k < 8; k++) {
      float a = k * 0.785398f + (float)fmod(anim * 0.2, 6.2831853);
      c.thickLine(sx + (int)(13 * cosf(a)), sy + (int)(13 * sinf(a)),
                  sx + (int)(18 * cosf(a)), sy + (int)(18 * sinf(a)), 2, rgbBE(255, 200, 40));
    }
    c.fillCircle(sx, sy, 10, rgbBE(255, 220, 50));
  }

  // drifting clouds
  uint16_t cc = NIGHT_DAY(30, 48, 82, 250, 252, 255);
  if (d >= 0.4f) {
    cloud(c, (int)fmod(anim * 3 + 60, 380.0) - 40, 44, cc);
    cloud(c, (int)fmod(anim * 2 + 250, 380.0) - 40, 24, cc);
  } else {
    c.fillRect(110 + (int)fmod(anim * 1.5, 40.0), 26, 44, 3, cc);
    c.fillRect(250, 50, 50, 3, cc);
  }

  if (d < 0.4f) {                                // city silhouette with lit windows
    static const int16_t B[][3] = {{26, 26, 24}, {92, 30, 30}, {134, 18, 20}, {172, 34, 26},
                                   {232, 22, 34}, {290, 28, 40}};
    for (auto& b : B) {
      c.fillRect(b[0], FLOOR_Y - b[2], b[1], b[2], rgbBE(22, 36, 66));
      for (int y = FLOOR_Y - b[2] + 4; y < FLOOR_Y - 5; y += 8)
        for (int x = b[0] + 4; x < b[0] + b[1] - 4; x += 8)
          c.fillRect(x, y, 2, 3, ((x * 7 + y * 3) % 5 == 0) ? rgbBE(235, 190, 90) : rgbBE(45, 66, 105));
    }
  } else {                                       // green hills and trees
    for (int x = 0; x < SCR_W; x++) {
      c.fillRect(x, FLOOR_Y - hill[x], 1, hill[x], NIGHT_DAY(20, 50, 40, 105, 190, 75));
      int h2 = 16 + hill[(x + 140) % SCR_W] / 3;
      c.fillRect(x, FLOOR_Y - h2, 1, h2, NIGHT_DAY(16, 42, 32, 70, 160, 60));
    }
    static const int16_t TREE[] = {32, 140, 180, 246, 312};
    for (int x : TREE) {
      c.fillRect(x - 1, FLOOR_Y - 20, 3, 20, rgbBE(115, 75, 40));
      c.fillCircle(x, FLOOR_Y - 26, 9, rgbBE(40, 125, 50));
      c.fillCircle(x - 3, FLOOR_Y - 29, 4, rgbBE(75, 165, 65));
    }
  }

  crane(c, d, anim);

  if (d < 0.4f) {                                // steel deck with hazard stripes
    c.fillRect(0, FLOOR_Y, SCR_W, SCR_H - FLOOR_Y, rgbBE(24, 34, 58));
    c.fillRect(0, FLOOR_Y, SCR_W, 2, rgbBE(120, 145, 180));
    for (int x = 0; x < SCR_W; x += 14)
      for (int k = 0; k < 5; k++) c.fillRect(x + 4 - k, 235 + k, 7, 1, rgbBE(210, 160, 70));
  } else {                                       // grass with flowers, soil below
    c.fillRect(0, FLOOR_Y, SCR_W, SCR_H - FLOOR_Y, rgbBE(130, 90, 55));
    c.fillRect(0, FLOOR_Y, SCR_W, 5, rgbBE(70, 170, 55));
    for (int x = 3; x < SCR_W; x += 9) c.fillRect(x, FLOOR_Y - 2, 2, 2, rgbBE(70, 170, 55));
    for (int x = 16; x < SCR_W; x += 47) {
      c.fillRect(x, FLOOR_Y - 3, 3, 3, (x & 1) ? rgbBE(255, 255, 255) : rgbBE(255, 120, 170));
      c.fillRect(x + 1, FLOOR_Y - 2, 1, 1, rgbBE(255, 210, 40));
    }
  }
  cone(c, 147);
  cone(c, 161);
  c.fillRect(169, FLOOR_Y - 8, 14, 8, rgbBE(190, 80, 40));     // toolbox
  c.fillRect(173, FLOOR_Y - 11, 6, 3, rgbBE(190, 80, 40));
  c.fillRect(169, FLOOR_Y - 5, 14, 2, rgbBE(240, 190, 90));
}
