// The team: kit colours, club name and logo. Hardware-free; storage is in web.cpp / main.cpp.
#pragma once
#include <stdint.h>
#include "canvas.h"

enum Pattern : uint8_t { PAT_PLAIN, PAT_STRIPES, PAT_HOOPS, PAT_SLEEVES, PAT_HALVES, PATTERNS };
struct Rgb { uint8_t r, g, b; };

struct Kit {                                   // default: Vejle Boldklub, red and white
  Rgb shirt = {213, 20, 35}, second = {255, 255, 255}, shorts = {255, 255, 255}, socks = {213, 20, 35};
  uint8_t pattern = PAT_PLAIN;
  char initials[4] = "VB";                     // on the drawn crest, when there is no logo
  char name[32] = "Vejle Boldklub";            // UTF-8, scrolls on the boards beside the pitch
  void sanitize();
};

inline uint16_t be(Rgb c) { return rgbBE(c.r, c.g, c.b); }
inline Rgb shade(Rgb c, float f) { return {(uint8_t)(c.r * f), (uint8_t)(c.g * f), (uint8_t)(c.b * f)}; }
Rgb inkOn(Rgb background, Rgb wish);           // `wish` if it can be read there, else black/white
void fontText(const char* utf8, char* out, int len, bool upper = true);   // to the codes of font5x7.h

// Logo file: a small and a big square picture, 3 bytes per pixel (RGB565 big endian + alpha).
constexpr int LOGO_S = 40, LOGO_L = 96;
constexpr int LOGO_S_BYTES = LOGO_S * LOGO_S * 3, LOGO_L_BYTES = LOGO_L * LOGO_L * 3;
constexpr int LOGO_BYTES = LOGO_S_BYTES + LOGO_L_BYTES;
// `size` in pixels, LOGO_S and LOGO_L are the sharpest. `data` = the logo file, or nullptr: then a
// shield with the initials is drawn instead.
void drawLogo(Canvas& c, int cx, int cy, int size, const uint8_t* data, const Kit& k);

constexpr int PALETTE_N = 14;
extern const Rgb PALETTE[PALETTE_N];           // colours offered on the device's own team page
void cycleColour(Rgb& c, int step);
