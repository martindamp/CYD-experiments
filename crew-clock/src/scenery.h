// Background scenery: construction site under stars and moon at night, sun and green hills
// by day. Hardware-free, like crew.cpp.
#pragma once
#include "canvas.h"

struct Sky {
  float day = 0;      // 0 = night, 1 = full daylight, in between at dawn/dusk
  float sunX = 0.5f;  // 0..1, morning to evening
};
Sky skyAt(long long epoch);                       // from the sun's elevation at SITE_LAT/LON
float sunElevation(long long epoch, float* hourAngleDeg = nullptr);   // degrees
void drawScenery(Canvas& c, const Sky& sky, double anim);
