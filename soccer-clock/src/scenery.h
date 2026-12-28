// Background scenery: a stadium seen from the side line, floodlit at night and sunny by day.
// Hardware-free, like match.cpp.
#pragma once
#include "canvas.h"
#include "feed.h"
#include "kit.h"
#include "view.h"

struct Sky {
  float day = 0;      // 0 = night, 1 = full daylight, in between at dawn/dusk
  float sunX = 0.5f;  // 0..1, morning to evening
};
Sky skyAt(long long epoch);                       // from the sun's elevation at SITE_LAT/LON
float sunElevation(long long epoch, float* hourAngleDeg = nullptr);   // degrees
void drawScenery(Canvas& c, const Sky& sky, const Kit& kit, const View& v, double anim, bool party,
                 const Ticker* news = nullptr);
