#include "kit.h"
#include <stdlib.h>
#include <string.h>

const Rgb PALETTE[PALETTE_N] = {
  {213, 20, 35}, {130, 15, 35}, {240, 110, 20}, {255, 205, 30}, {20, 130, 60}, {120, 200, 60}, {0, 150, 150},
  {110, 185, 240}, {30, 80, 200}, {15, 30, 90}, {100, 40, 140}, {240, 130, 180}, {25, 25, 30}, {255, 255, 255}};

static int distance(Rgb a, Rgb b) { return abs(a.r - b.r) + abs(a.g - b.g) + abs(a.b - b.b); }

void cycleColour(Rgb& c, int step) {
  int best = 0;                                // a colour from the web page: start at the nearest
  for (int i = 1; i < PALETTE_N; i++)
    if (distance(c, PALETTE[i]) < distance(c, PALETTE[best])) best = i;
  c = PALETTE[(best + PALETTE_N + step) % PALETTE_N];
}

void Kit::sanitize() {
  if (pattern >= PATTERNS) pattern = PAT_PLAIN;
  initials[sizeof initials - 1] = 0;
  name[sizeof name - 1] = 0;
}

Rgb inkOn(Rgb bg, Rgb wish) {
  auto lum = [](Rgb c) { return (c.r * 77 + c.g * 150 + c.b * 29) >> 8; };
  if (abs(lum(bg) - lum(wish)) > 70) return wish;
  return lum(bg) > 120 ? Rgb{20, 20, 25} : Rgb{255, 255, 255};
}

void fontText(const char* s, char* out, int len) {
  int n = 0;
  while (*s && n < len - 1) {
    uint8_t c = (uint8_t)*s++;
    if (c >= 'a' && c <= 'z') c -= 32;
    if (c >= 0x80) {
      uint8_t d = 0;
      if ((c & 0xC0) == 0xC0) {
        d = (uint8_t)*s;
        while (((uint8_t)*s & 0xC0) == 0x80) s++;
      }
      if (c != 0xC3) { out[n++] = '?'; continue; }
      if (d >= 0xA0) d -= 0x20;                // lower case -> upper case
      switch (d) {
        case 0x86: c = 0x92; break;            // AE
        case 0x98: c = 'O'; break;             // O with a slash is not in the font
        case 0x85: c = 0x8F; break;            // A with a ring
        case 0x84: c = 0x8E; break;
        case 0x96: c = 0x99; break;
        case 0x9C: c = 0x9A; break;
        case 0x89: c = 0x90; break;
        default: c = '?';
      }
    }
    out[n++] = (char)c;
  }
  out[n] = 0;
}

void drawLogo(Canvas& c, int cx, int cy, int s, const uint8_t* data, const Kit& k) {
  const int x = cx - s / 2, y = cy - s / 2;
  if (data) {
    if (s == LOGO_S) c.image(x, y, s, s, data);
    else if (s == LOGO_L) c.image(x, y, s, s, data + LOGO_S_BYTES);
    else c.imageScaled(x, y, s, data + LOGO_S_BYTES, LOGO_L);
    return;
  }
  const Rgb ink = inkOn(k.shirt, k.second);
  const int edge = s / 19, straight = s / 2;
  for (int pass = 0; pass < 2; pass++) {       // shield: border, then the inside
    int in = pass ? edge : 0;
    for (int r = in; r < s - in; r++) {
      float half = s * 0.43f - in;
      if (r > straight) {
        float f = (float)(r - straight) / (s - in - straight);
        half *= sqrtf(1 - f * f);
      }
      c.hline(cx - (int)half, y + r, 2 * (int)half + 1, pass ? be(k.shirt) : be(ink));
    }
  }
  char t[4];
  fontText(k.initials, t, sizeof t);
  int n = (int)strlen(t);
  if (!n) return;
  int size = (int)(s * 0.68f) / (n * 6);
  c.text(cx - (Canvas::textW(t, size) - size) / 2, y + (int)(s * 0.44f) - size * 7 / 2, t, be(ink), size);
}
