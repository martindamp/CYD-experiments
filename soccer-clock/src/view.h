// The camera. Zoomed out (0) the whole pitch is on the screen; zoomed in (1) only the digits,
// the grass and the stand. Everything on the pitch is placed with X() and Y().
#pragma once
#include <math.h>
#include "board.h"

constexpr int MID_Y = 142;                   // middle of the pitch, the goals and the digits

struct View {
  float z = 0;                               // 0 = whole pitch, 1 = close to the digits
  float mid = 160;                           // what to centre when zoomed in (a 1 is narrow: see frame())
  int X(float x) const { return (int)lroundf(160 + (x - 160) * (1 + 0.22f * z) - (mid - 160) * 1.22f * z); }
  int Y(float y) const { return (int)lroundf(MID_Y - 10 * z + (y - MID_Y) * (1 + 0.15f * z)); }
  // Goals and waiting players ignore `mid` and slide a little further, so nothing of them is left when zoomed in.
  int edgeX(float x) const { return (int)lroundf(160 + (x - 160) * (1 + 0.22f * z) + (x > 160 ? 14 : -14) * z); }
};

class Camera {
public:
  static constexpr float ZOOM_S = 1.1f, STAY_S = 0.6f;   // length of a zoom / wait before zooming in
  static constexpr float LEAD_S = ZOOM_S + 0.25f;        // zoom out this long before kick-off
  void update(double now, bool out);
  bool isOut() const { return pos <= 0; }
  bool isIn() const { return pos >= 1; }
  View view() const { View v; v.z = pos * pos * (3 - 2 * pos); return v; }

private:
  float pos = 0, quiet = 0;
  double last = 0;
};
