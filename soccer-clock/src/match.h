// Soccer Clock model + renderer (hardware-free, also runs in tools/sim).
//
// Every segment is a row of footballs: 3 in a flat one, 4 in an upright one, 25 per digit.
// Four players, one per digit, never leave their own column. A change is planned ball by ball:
// a ball drops from the wall (or rolls out of a goal), is played first time by one or two
// players, and lands in its new place (or in the goal).
#pragma once
#include <stdint.h>
#include "canvas.h"
#include "board.h"
#include "kit.h"
#include "scenery.h"

constexpr int COLUMNS = 4, SLOTS = 25;
constexpr int COL_X[COLUMNS] = {40, 108, 212, 280};
constexpr int COL_HALF = 33;                 // no part of a player is drawn further out
constexpr int FLOOR_Y = 224;                 // where the players stand
constexpr int ROW0 = 62, PITCH = 11;         // ball rows of the digits: 11 rows, 11 px apart
constexpr int NET = -1;                      // "slot" of a ball that lies in the goal

uint8_t digitMask(int digit);                // 7 segment bits A..G, 0 = blank
uint32_t digitBalls(int digit);              // the same as 25 ball bits
void slotPos(int slot, int& dx, int& y);     // dx from the column centre

struct Pose {
  float x = 0;
  bool running = false, cheering = false;
  int8_t dir = 1;                            // foot used / direction of running
  float kick = 0, jump = 0;                  // 0..1: leg out / header
};
struct BallAt { int16_t x, y; uint8_t spin; };

struct Frame {                               // everything that moves, at one moment
  uint32_t wall[COLUMNS] = {0};
  Pose pose[COLUMNS];
  BallAt fly[COLUMNS * SLOTS];
  int flying = 0;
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
  int passes = 0;                            // balls played from player to player in this plan
  bool overflow = false;

private:
  static constexpr int MAX_BALLS = COLUMNS * SLOTS, MAX_TOUCH = 64;
  struct Ball {
    float t0, ta, tb, t1;                    // leaves, first touch, second touch (= ta if one), lands
    int16_t xa, ya, xb, yb;                  // where it is touched
    int8_t c0, s0, c1, s1;                   // from / to: column and slot (or NET)
  };
  struct Touch { float t; int16_t x; int8_t dir; bool head; };
  Ball ball[MAX_BALLS];
  Touch touch[COLUMNS][MAX_TOUCH];
  int balls = 0, touches[COLUMNS] = {0};
  float settle = 0, total = 0;
  bool running = false;
  double begun = 0;

  float ready(int p, int x) const;
  void addTouch(int p, float t, int x, int dir, bool head);
  void play(int a, int s0, int b, int s1);
  void collapse();
  uint32_t wallAt(int col, float t) const;
};

// Drives the match from wall-clock time so every change is finished at second 00.
class Director {
public:
  void update(double now);                   // now = Unix time with fraction
  void rebuild(double now);                  // tap: the digits fall down and are built again
  void abort(double now) { match.abort(now); prepared = false; }
  Match match;
  static void faceAt(long long epoch, uint32_t out[COLUMNS]);

private:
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
};

// Scoreboard between the hour and minute players: shows the alarm state, tap to set it.
constexpr int BOX_W = 54, BOX_H = 34, BOX_X = 160 - BOX_W / 2, BOX_Y = FLOOR_Y - BOX_H - 4;
inline bool hitsAlarmBox(int x, int y) {      // generous: a fingertip is wider than the board
  return x >= BOX_X - 10 && x < BOX_X + BOX_W + 10 && y >= BOX_Y - 10;
}

struct Header {
  char date[20] = "";
  char status[40] = "";
  char alarm[6] = "";                         // "07:00" when the alarm is armed
  bool online = false, synced = false;
  float party = -1;                           // seconds into a goal celebration, < 0 = none
  Sky sky;
};

void drawPlayer(Canvas& c, int index, const Pose& p, const Kit& k, double anim, int floorY = FLOOR_Y);
void drawBall(Canvas& c, int x, int y, uint8_t spin, bool day);
void drawScene(Canvas& c, const Frame& f, const Header& h, const Kit& k, const uint8_t* logo, double anim);
