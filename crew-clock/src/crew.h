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
  bool flying;                               // the bar is in the air, thrown by a neighbour
  bool cheering;
  int8_t reach;                              // -1/+1: arms out towards a neighbour
  uint8_t mask;                              // segments hanging on the wall right now
};

struct Hold { int8_t dx, dy; uint8_t upright; };   // bar position relative to the feet
struct Step {
  float dur;
  int16_t x0, f0, x1, f1;
  Hold h0, h1;
  int8_t kind, grab, put, carry, reach;      // grab/put: segment taken from / hung on the wall
};

class Column {
public:
  void init(int index);
  Pose pose(double now);                     // also finishes the plan when it is over
  bool busy() const { return running; }
  uint8_t mask() const { return wall; }
  void abort(double now);                    // stop where we are, keep what is on the wall

private:
  friend class Team;
  static constexpr int MAX_STEPS = 96;
  Step steps[MAX_STEPS];
  int count = 0, col = 0, curX = 0, curF = FLOOR_Y;
  uint8_t wall = 0, goal = 0;
  bool running = false, overflow = false;
  double start = 0;
  float total = 0, settle = 0;               // end of plan / last change of the wall

  void reset();
  void move(int x, int f, const Hold* h);
  void add(int kind, float dur, int x, int f, Hold a, Hold b, bool carry,
           int grab = -1, int put = -1, int reach = 0);
  void waitUntil(float t, bool carry, int reach);
};

// Plans one change for all four workers on a common timeline, so they can hand bars over.
class Team {
public:
  explicit Team(Column* c) : col(c) {}
  void plan(const uint8_t to[COLUMNS]);      // from the current wall; all columns must be idle
  void start(double now);
  float settleTime() const;                  // seconds until the wall shows the new time
  int throws = 0;                            // bars thrown between workers in this plan
  bool overflowed() const;

private:
  Column* col;
  void pass(int from, int to, Hold held);    // relay a bar through the neighbours
};

// Drives the four columns from wall-clock time so every change is finished at second 00.
class Director {
public:
  Director() : team(col) { for (int i = 0; i < COLUMNS; i++) col[i].init(i); }
  void update(double now);                   // now = Unix time with fraction
  void rebuild(double now);                  // tap: take the digits down and build them again
  bool busy() const;
  void abort(double now);
  Column col[COLUMNS];
  Team team;
  static void faceAt(long long epoch, uint8_t out[COLUMNS]);

private:
  bool prepared = false;                     // a plan for the next minute is waiting
  uint8_t preparedFor[COLUMNS] = {0};
};

// Hidden test mode: a fast tour of the animations with made-up times, day then night.
class Demo {
public:
  static constexpr float SPEED = 3.0f;
  bool active() const { return step >= 0; }
  void start(Director& d, double now);
  void stop(Director& d);
  void update(Director& d, double dt);       // dt = real seconds since the last call
  double clock() const { return t; }         // use this instead of `now` for Column::pose()
  Sky sky() const;

private:
  int step = -1;
  double t = 0;
  float pause = 0;
};

// Site container between the hour and minute workers: shows the alarm state, tap to set it.
constexpr int BOX_X = 142, BOX_Y = FLOOR_Y - 30, BOX_W = 36, BOX_H = 30;
inline bool hitsAlarmBox(int x, int y) {      // generous: a fingertip is wider than the box
  return x >= BOX_X - 17 && x < BOX_X + BOX_W + 17 && y >= BOX_Y - 20;
}

struct Header {
  char date[20] = "";
  char status[40] = "";
  char alarm[6] = "";                         // "07:00" when the alarm is armed
  bool online = false, synced = false;
  Sky sky;
};

// Draw one column (worker, ladder, bars) / the whole screen.
void drawColumn(Canvas& c, int index, const Pose& p, double now, bool daytime = false);
void drawScene(Canvas& c, const Pose pose[COLUMNS], const Header& h, double now);
