// Soccer Clock model + renderer (hardware-free, also runs in tools/sim).
//
// Every segment is a row of footballs lying on the pitch: 3 in a flat one, 5 in an upright one,
// 29 per digit. There is a goal at each end of the pitch with two players in front of it. For a
// change they run onto the pitch and kick every ball that is in the wrong place to a new place,
// or into a goal when it is not needed. Missing balls are fetched out of the goals.
#pragma once
#include <stdint.h>
#include "canvas.h"
#include "board.h"
#include "kit.h"
#include "scenery.h"
#include "view.h"

constexpr int COLUMNS = 4, SLOTS = 29, PLAYERS = 4;
constexpr int COL_X[COLUMNS] = {57, 116, 204, 263};
constexpr int ROW0 = 82, PITCH = 10;         // ball rows of the digits: 13 rows, 10 px apart
static_assert(ROW0 + 6 * PITCH == MID_Y, "digits are centred on the pitch");
constexpr int GOAL_W = 11, GOAL_H = 76;      // left goal at x 0..10, the right one mirrored
constexpr int HOME_X[PLAYERS] = {23, 23, SCR_W - 24, SCR_W - 24};     // feet, in front of the goal
constexpr int HOME_Y[PLAYERS] = {MID_Y - 2, MID_Y + 38, MID_Y - 2, MID_Y + 38};
constexpr int NET = -1;                      // "slot" of a ball that lies in a goal

uint8_t digitMask(int digit);                // 7 segment bits A..G, 0 = blank
uint32_t digitBalls(int digit);              // the same as 25 ball bits
float middle(const uint32_t wall[COLUMNS]);   // halfway between the outermost balls of the time
void slotPos(int slot, int& dx, int& y);     // dx from the column centre

struct Pose {
  float x = 0, y = 0;                        // feet
  bool running = false, cheering = false, home = false;
  int8_t dir = 1;                            // foot used / direction of running
  float kick = 0;                            // 0..1: leg out
};
struct BallAt { int16_t x, y; uint8_t spin; };

struct Frame {                               // everything that moves, at one moment
  uint32_t wall[COLUMNS] = {0};
  Pose pose[PLAYERS];
  BallAt fly[COLUMNS * SLOTS];
  int flying = 0;
  View view;
};

class Match {
public:
  void plan(const uint32_t to[COLUMNS]);     // from the current wall; must not be busy
  void start(double now);
  void frame(double now, Frame& f);
  void retire(double now);                   // finish the plan when it is over
  void abort(double now);                    // stop, keep what is on the wall
  bool busy() const { return running; }
  float settleTime() const { return settle; }   // seconds until the last ball is in place
  uint32_t wall[COLUMNS] = {0};
  bool overflow = false;

private:
  static constexpr int MAX_BALLS = COLUMNS * SLOTS, MAX_TOUCH = 80;
  struct Ball {
    float t0, ta, tb, t1;                    // leaves its place, at the foot, kicked, lands
    int16_t x0, y0, xa, ya, xb, yb, x1, y1;  // between ta and tb a player dribbles it from a to b
    int8_t c0, s0, c1, s1;                   // from / to: column and slot (or NET)
  };
  struct Touch { float t; int16_t x, y; int8_t dir; bool kick; };   // position of the feet
  Ball ball[MAX_BALLS];
  Touch touch[PLAYERS][MAX_TOUCH];
  int balls = 0, touches[PLAYERS] = {0};
  float settle = 0, total = 0;
  bool running = false, cheer = false;
  double begun = 0;

  float ready(int p, int x, int y) const;
  void addTouch(int p, float t, int x, int y, int dir, bool kick);
  void play(int c0, int s0, int c1, int s1, bool dribble);
  void collapse();
  uint32_t wallAt(int col, float t) const;
};

// Drives the match from wall-clock time so every change is finished at second 00.
class Director {
public:
  void update(double now);                   // now = Unix time with fraction
  void rebuild(double now);                  // tap: the digits fall down and are built again
  void abort(double now) { match.abort(now); prepared = wipe = false; }
  void frame(double now, Frame& f) { match.frame(now, f); f.view = camera.view(); f.view.mid = middle(f.wall); }
  Match match;
  Camera camera;
  bool hold = false;                         // stay zoomed out (goal celebration)
  static void faceAt(long long epoch, uint32_t out[COLUMNS]);

private:
  bool wipe = false;                         // tapped: clear the pitch once zoomed out
  bool prepared = false;                     // a plan for the next minute is waiting
  uint32_t preparedFor[COLUMNS] = {0};
};

constexpr float PARTY_S = 6;                 // length of the goal celebration on the hour

// Hidden test mode: a fast tour of the animations with made-up times, day then night.
class Demo {
public:
  static constexpr float SPEED = 2.0f;
  bool active() const { return step >= 0; }
  void start(Director& d, double now);
  void stop(Director& d);
  void update(Director& d, double dt);       // dt = real seconds since the last call
  double clock() const { return t; }         // use this instead of the real time
  float party() const { return celebrating; }
  Sky sky() const;

private:
  int step = -1;
  double t = 0;
  float pause = 0, celebrating = -1;
  bool partied = false;
};

// Scoreboard on the stand: shows the alarm state, tap to set it.
constexpr int BOX_W = 70, BOX_H = 35, BOX_X = 160 - BOX_W / 2, BOX_Y = 3;
inline bool hitsAlarmBox(int x, int y) {      // generous: a fingertip is wider than the board
  return x >= BOX_X - 14 && x < BOX_X + BOX_W + 14 && y < BOX_Y + BOX_H + 12;
}

// Settings button in the bottom right corner.
constexpr int GEAR_X = SCR_W - 15, GEAR_Y = SCR_H - 15;
inline bool hitsGear(int x, int y) { return x > GEAR_X - 30 && y > GEAR_Y - 25; }

struct Header {
  char date[20] = "";
  char status[40] = "";
  char alarm[6] = "";                         // "07:00" when the alarm is armed
  bool online = false, synced = false;
  float party = -1;                           // seconds into a goal celebration, < 0 = none
  Sky sky;
  const Ticker* news = nullptr;               // for the boards, in font codes
};

Pose seen(Pose p, const View& v);             // where the camera shows a player
void drawPlayer(Canvas& c, int index, const Pose& p, const Kit& k, double anim);
void drawBall(Canvas& c, int x, int y, uint8_t spin, bool day, bool big = false);
void drawScene(Canvas& c, const Frame& f, const Header& h, const Kit& k, const uint8_t* logo, double anim);
