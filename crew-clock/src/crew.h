// Crew Clock model + renderer (hardware-free, also runs in tools/sim).
//
// The screen is split in four columns, one per digit, and each column has exactly one worker.
// A worker, the ladder and the carried bar never leave their own column, so workers cannot
// overlap or collide - by construction, and checked by tools/sim for every minute of a day.
#pragma once
#include <stdint.h>
#include "canvas.h"
#include "board.h"
#include "scenery.h"

constexpr int COLUMNS = 4;
constexpr int COL_X[COLUMNS] = {40, 108, 212, 280};
constexpr int COL_HALF = 33;                 // nothing of a column is drawn further out
constexpr int FLOOR_Y = 220;

uint8_t digitMask(int digit);                // 7 segment bits A..G, -1 = blank

struct Pose {
  float x, feet;                             // worker position
  float barX, barY, barAngle;                // carried bar (angle in radians, 0 = flat)
  bool carrying, climbing, walking;
  uint8_t mask;                              // segments hanging on the wall right now
};

class Column {
public:
  void init(int index);
  void begin(uint8_t target, double now);    // plan the work from the current mask to target
  static float settleTime(uint8_t from, uint8_t to);   // seconds until the wall shows `to`
  Pose pose(double now);                     // also finishes the plan when it is over
  bool busy() const { return count > 0; }
  uint8_t mask() const { return wall; }
  uint8_t target() const { return goal; }
  float duration() const { return total; }

  struct Hold { float dx, dy, angle; };
  struct Step {
    float dur, x0, f0, x1, f1;
    Hold h0, h1;
    int8_t kind, grab, put;                  // grab/put: segment taken from / hung on the wall
  };

private:
  static constexpr int MAX_STEPS = 64;
  Step steps[MAX_STEPS];
  int count = 0, col = 0;
  uint8_t wall = 0, goal = 0;
  double start = 0;
  float total = 0, settle = 0, curX = 0, curF = FLOOR_Y;

  void plan(uint8_t from, uint8_t to);
  void move(float x, float f, const Hold* h);
  void add(int kind, float dur, float x, float f, Hold a, Hold b, int grab = -1, int put = -1);
};

// Drives the four columns from wall-clock time so every change is finished at second 00.
class Director {
public:
  Director() { for (int i = 0; i < COLUMNS; i++) col[i].init(i); }
  void update(double now);                   // now = Unix time with fraction
  void rebuild(double now);                  // tap: take the digits down and build them again
  Column col[COLUMNS];
  static void faceAt(long long epoch, uint8_t out[COLUMNS]);
};

struct Header {
  char date[20] = "";
  char status[40] = "";
  bool online = false, synced = false;
  Sky sky;
};

// Draw one column (worker, ladder, bars) / the whole screen.
void drawColumn(Canvas& c, int index, const Pose& p, double now, bool daytime = false);
void drawScene(Canvas& c, const Pose pose[COLUMNS], const Header& h, double now);
