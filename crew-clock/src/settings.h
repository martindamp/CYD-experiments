// Settings and the settings screen (hardware-free, also runs in tools/sim).
#pragma once
#include <stdint.h>
#include "canvas.h"

enum DimMode : uint8_t { DIM_CLOCK, DIM_SUN, DIM_OFF };
enum ThemeMode : uint8_t { THEME_AUTO, THEME_DAY, THEME_NIGHT };
enum ColorMode : uint8_t { COLOR_SOFT, COLOR_NORMAL, COLOR_VIVID };

struct Settings {
  uint8_t brightDay = 10, brightNight = 4;     // levels 1..10
  uint8_t dim = DIM_CLOCK, theme = THEME_AUTO, color = COLOR_NORMAL;
  uint8_t flip = 0;                            // picture turned 180 degrees
  void sanitize();                             // clamp values read from storage
};

uint8_t backlightDuty(int level);              // PWM duty for a level 1..10
bool isDimmed(const Settings& s, int hour, float daylight);

enum SettingsAction { ACT_NONE, ACT_CHANGED, ACT_PREVIEW_DAY, ACT_PREVIEW_NIGHT, ACT_UPDATE, ACT_DONE };

void drawSettings(Canvas& c, const Settings& s, const char* info);
SettingsAction tapSettings(Settings& s, int x, int y);

// Soft / vivid colours: changes a finished strip of byte-swapped RGB565 pixels.
void colorFilter(uint16_t* buf, int n, uint8_t mode);
