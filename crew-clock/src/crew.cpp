#include "crew.h"
#include <math.h>
#include <time.h>
#include <string.h>
#include <stdlib.h>

namespace {
enum Kind : int8_t { K_WALK, K_CLIMB, K_GRAB, K_PUT, K_WAIT, K_THROW, K_CATCH, K_CHEER };

constexpr float WALK_SPEED = 62, CLIMB_SPEED = 95;   // px/s
constexpr float T_GRAB = 0.30f, T_PUT = 0.35f, T_THROW = 0.55f, T_CHEER = 0.9f;
constexpr float HALF_PI_F = 1.5707963f;
constexpr int SPOT = 9;                              // throwing spot, from the column centre

// Segment sockets relative to the column centre.
struct Seg { int8_t x; int16_t y; bool vert; };
constexpr Seg SEG[7] = {
  {0, 54, false},   // A
  {21, 82, true},   // B
  {21, 138, true},  // C
  {0, 166, false},  // D
  {-21, 138, true}, // E
  {-21, 82, true},  // F
  {0, 110, false},  // G
};

constexpr Hold FLAT = {0, -34, 0}, HATCH = {0, 6, 0};

// Where the bar sits relative to the worker's feet. Flat bars go over the head, upright
// bars are held beside the body on the side of their socket.
Hold holdFor(int s) {
  if (!SEG[s].vert) return FLAT;
  return {(int8_t)(SEG[s].x > 0 ? 12 : -12), -18, 1};
}
int standX(int col, int s) { return COL_X[col] + SEG[s].x - holdFor(s).dx; }
int standFeet(int s) { return SEG[s].y - holdFor(s).dy; }

float ease(float t) { return t <= 0 ? 0 : t >= 1 ? 1 : t * t * (3 - 2 * t); }
float mix(float a, float b, float f) { return a + (b - a) * f; }
}  // namespace

uint8_t digitMask(int d) {
  static const uint8_t M[10] = {63, 6, 91, 79, 102, 109, 125, 7, 127, 111};
  return d < 0 || d > 9 ? 0 : M[d];
}

// ---------------------------------------------------------------- one worker's plan
void Column::init(int index) {
  col = index;
  curX = COL_X[col];
}

void Column::reset() {
  count = 0;
  total = settle = 0;
  curX = COL_X[col];
  curF = FLOOR_Y;
  running = overflow = false;
  goal = wall;
}

void Column::add(int kind, float dur, int x, int f, Hold a, Hold b, bool carry, int grab, int put,
                 int reach) {
  if (count >= MAX_STEPS) { overflow = true; return; }
  steps[count++] = {dur, (int16_t)curX, (int16_t)curF, (int16_t)x, (int16_t)f, a, b,
                    (int8_t)kind, (int8_t)grab, (int8_t)put, (int8_t)carry, (int8_t)reach};
  curX = x;
  curF = f;
  total += dur;
  if (grab >= 0) settle = total - dur;   // the wall changes when a bar is lifted off...
  if (put >= 0) settle = total;          // ...or when it has been hung up
}

// Climb down, walk over, climb up. `h` = bar carried on the way (nullptr = empty handed),
// h[0] at departure and h[1] on arrival.
void Column::move(int x, int f, const Hold* h) {
  Hold a = h ? h[0] : FLAT, b = h ? h[1] : FLAT;
  bool c = h != nullptr;
  if (x == curX) {
    if (f != curF) add(K_CLIMB, fabsf((float)(f - curF)) / CLIMB_SPEED, x, f, a, b, c);
    else if (c && (a.dx != b.dx || a.dy != b.dy)) add(K_WALK, 0.15f, x, f, a, b, c);
    return;
  }
  if (curF < FLOOR_Y) add(K_CLIMB, (FLOOR_Y - curF) / CLIMB_SPEED, curX, FLOOR_Y, a, a, c);
  float walk = fabsf((float)(x - curX)) / WALK_SPEED;
  add(K_WALK, walk < 0.2f ? 0.2f : walk, x, FLOOR_Y, a, b, c);
  if (f < FLOOR_Y) add(K_CLIMB, (FLOOR_Y - f) / CLIMB_SPEED, x, f, b, b, c);
}

void Column::waitUntil(float t, bool carry, int reach) {
  if (t > total + 0.001f) add(K_WAIT, t - total, curX, curF, FLAT, FLAT, carry, -1, -1, reach);
}

Pose Column::pose(double now) {
  Pose p = {(float)COL_X[col], FLOOR_Y, 0, 0, 0, false, false, false, false, false, 0, wall};
  if (!running) return p;
  float t = (float)(now - start);
  if (t < 0) t = 0;
  uint8_t m = wall;
  for (int i = 0; i < count; i++) {
    const Step& s = steps[i];
    if (s.grab >= 0) m &= ~(1 << s.grab);
    if (t >= s.dur) {
      t -= s.dur;
      if (s.put >= 0) m |= 1 << s.put;
      continue;
    }
    bool steady = s.kind == K_WALK || s.kind == K_CLIMB || s.kind == K_CATCH;
    float f = steady ? t / s.dur : ease(t / s.dur);
    p.x = mix(s.x0, s.x1, f);
    p.feet = mix(s.f0, s.f1, f);
    p.climbing = s.kind == K_CLIMB;
    p.walking = s.kind == K_WALK;
    p.cheering = s.kind == K_CHEER;
    p.reach = s.reach;
    if (s.carry) {
      float r = ease(f);
      p.carrying = true;
      p.barX = p.x + mix(s.h0.dx, s.h1.dx, r);
      p.barY = p.feet + mix(s.h0.dy, s.h1.dy, r);
      p.barAngle = mix(s.h0.upright, s.h1.upright, r) * HALF_PI_F;
      if (s.kind == K_CATCH) {                   // flies over in an arc
        p.flying = true;
        p.barY -= 38 * sinf(3.14159265f * f);
        p.barAngle = 6.2831853f * f;             // one spin on the way
      }
    }
    p.mask = m;
    return p;
  }
  wall = goal;                                  // plan finished
  running = false;
  p.mask = wall;
  return p;
}

void Column::abort(double now) {
  if (!running) return;
  uint8_t shown = pose(now).mask;
  wall = shown;
  running = false;
}

// ---------------------------------------------------------------- the team
// `from` holds a bar (as `held`). It is thrown neighbour by neighbour until `to` has it flat.
void Team::pass(int from, int to, Hold held) {
  int dir = to > from ? 1 : -1;
  for (int a = from; a != to; a += dir) {
    Column &g = col[a], &r = col[a + dir];
    Hold way[2] = {held, FLAT};
    g.move(COL_X[a] + dir * SPOT, FLOOR_Y, way);
    r.move(COL_X[a + dir] - dir * SPOT, FLOOR_Y, nullptr);
    float t = g.total > r.total ? g.total : r.total;
    g.waitUntil(t, true, dir);
    r.waitUntil(t, false, -dir);
    Hold air = {(int8_t)(g.curX - r.curX), -34, 0};
    g.add(K_THROW, T_THROW, g.curX, FLOOR_Y, FLAT, FLAT, false, -1, -1, dir);
    r.add(K_CATCH, T_THROW, r.curX, FLOOR_Y, air, FLAT, true, -1, -1, -dir);
    held = FLAT;
    throws++;
  }
}

void Team::plan(const uint8_t to[COLUMNS]) {
  uint8_t take[COLUMNS], give[COLUMNS];
  bool free[COLUMNS];                                 // nothing to change: can help others
  throws = 0;
  for (int i = 0; i < COLUMNS; i++) {
    Column& c = col[i];
    c.reset();
    c.goal = to[i];
    take[i] = c.wall & ~to[i];
    give[i] = to[i] & ~c.wall;
    free[i] = !take[i] && !give[i];
  }

  auto unhang = [&](int i, int seg) {                 // climb up and lift a bar off the wall
    Column& c = col[i];
    c.move(standX(i, seg), standFeet(seg), nullptr);
    c.add(K_GRAB, T_GRAB, c.curX, c.curF, holdFor(seg), holdFor(seg), true, seg);
    take[i] &= ~(1 << seg);
  };
  auto hang = [&](int i, int seg, Hold held) {        // carry a bar to its socket
    Column& c = col[i];
    Hold way[2] = {held, holdFor(seg)};
    c.move(standX(i, seg), standFeet(seg), way);
    c.add(K_PUT, T_PUT, c.curX, c.curF, holdFor(seg), holdFor(seg), true, -1, seg);
    give[i] &= ~(1 << seg);
  };
  auto fetch = [&](int i) {                           // new bar out of the own hatch
    Column& c = col[i];
    c.move(COL_X[i], FLOOR_Y, nullptr);
    c.add(K_GRAB, T_GRAB + 0.15f, COL_X[i], FLOOR_Y, HATCH, FLAT, true);
  };
  auto drop = [&](int i, Hold held) {                 // surplus bar into the own hatch
    Column& c = col[i];
    Hold way[2] = {held, FLAT};
    c.move(COL_X[i], FLOOR_Y, way);
    c.add(K_PUT, T_GRAB + 0.15f, COL_X[i], FLOOR_Y, FLAT, HATCH, true);
  };
  auto lowest = [](uint8_t m) { int s = 0; while (!(m >> s & 1)) s++; return s; };

  // 1) a worker moves his own surplus bars to where his digit needs them
  for (int i = 0; i < COLUMNS; i++)
    while (take[i] && give[i]) {
      int br = -1, bg = -1, best = 100000;
      for (int r = 0; r < 7; r++)
        for (int g = 0; g < 7; g++) {
          if (!(take[i] >> r & 1) || !(give[i] >> g & 1)) continue;
          int d = abs(standFeet(r) - standFeet(g)) + abs(standX(i, r) - standX(i, g));
          if (d < best) { best = d; br = r; bg = g; }
        }
      unhang(i, br);
      hang(i, bg, holdFor(br));
    }
  // 2) one digit has too many and another too few: throw them across, nearest first
  for (int dist = 1; dist < COLUMNS; dist++)
    for (int a = 0; a < COLUMNS; a++)
      for (int b = 0; b < COLUMNS; b++)
        while (abs(a - b) == dist && take[a] && give[b]) {
          int r = lowest(take[a]), g = lowest(give[b]);
          unhang(a, r);
          pass(a, b, holdFor(r));
          hang(b, g, FLAT);
        }
  // 3) still missing bars: a neighbour with nothing to do fetches them and throws them over
  for (int i = 0; i < COLUMNS; i++)
    while (give[i]) {
      int g = lowest(give[i]), helper = -1;
      for (int k = i - 1; k <= i + 1; k += 2)
        if (k >= 0 && k < COLUMNS && free[k] && (helper < 0 || col[k].total < col[helper].total))
          helper = k;
      if (helper >= 0) {
        fetch(helper);
        pass(helper, i, FLAT);
      } else {
        fetch(i);
      }
      hang(i, g, FLAT);
    }
  // 4) still too many: throw them to a free neighbour, who puts them away
  for (int i = 0; i < COLUMNS; i++)
    while (take[i]) {
      int r = lowest(take[i]), helper = -1;
      for (int k = i - 1; k <= i + 1; k += 2)
        if (k >= 0 && k < COLUMNS && free[k] && (helper < 0 || col[k].total < col[helper].total))
          helper = k;
      unhang(i, r);
      if (helper >= 0) {
        pass(i, helper, holdFor(r));
        drop(helper, FLAT);
      } else {
        drop(i, holdFor(r));
      }
    }
  // walk home, and cheer together when the last one is done
  float done = 0;
  for (int i = 0; i < COLUMNS; i++) {
    col[i].move(COL_X[i], FLOOR_Y, nullptr);
    if (col[i].count && col[i].total > done) done = col[i].total;
  }
  for (int i = 0; i < COLUMNS; i++) {
    Column& c = col[i];
    if (!c.count || !throws) continue;
    c.waitUntil(done, false, 0);
    c.add(K_CHEER, T_CHEER, c.curX, FLOOR_Y, FLAT, FLAT, false);
  }
}

void Team::start(double now) {
  for (int i = 0; i < COLUMNS; i++) {
    col[i].start = now;
    col[i].running = col[i].count > 0;
  }
}

float Team::settleTime() const {
  float s = 0;
  for (int i = 0; i < COLUMNS; i++)
    if (col[i].settle > s) s = col[i].settle;
  return s;
}

bool Team::overflowed() const {
  for (int i = 0; i < COLUMNS; i++)
    if (col[i].overflow) return true;
  return false;
}

// ---------------------------------------------------------------- timing
void Director::faceAt(long long epoch, uint8_t out[COLUMNS]) {
  time_t t = (time_t)epoch;
  struct tm l;
  localtime_r(&t, &l);
  out[0] = digitMask(l.tm_hour / 10);
  out[1] = digitMask(l.tm_hour % 10);
  out[2] = digitMask(l.tm_min / 10);
  out[3] = digitMask(l.tm_min % 10);
}

bool Director::busy() const {
  for (int i = 0; i < COLUMNS; i++)
    if (col[i].busy()) return true;
  return false;
}

void Director::abort(double now) {
  for (int i = 0; i < COLUMNS; i++) col[i].abort(now);
  prepared = false;
}

void Director::update(double now) {
  for (int i = 0; i < COLUMNS; i++) col[i].pose(now);   // retire finished plans
  if (busy()) return;
  long long minute = (long long)(now / 60) * 60;
  float left = (float)(minute + 60 - now);
  uint8_t cur[COLUMNS], next[COLUMNS], wall[COLUMNS];
  faceAt(minute, cur);
  faceAt(minute + 60, next);
  for (int i = 0; i < COLUMNS; i++) wall[i] = col[i].mask();
  if (!memcmp(wall, next, COLUMNS) && left < 45) return;  // already built for next minute
  if (memcmp(wall, cur, COLUMNS)) {                       // boot, tap or clock correction
    team.plan(cur);
    team.start(now);
    prepared = false;
    return;
  }
  if (!memcmp(cur, next, COLUMNS)) return;
  if (!prepared || memcmp(preparedFor, next, COLUMNS)) {
    team.plan(next);
    memcpy(preparedFor, next, COLUMNS);
    prepared = true;
  }
  // start early enough that the wall is right at second 00
  if (left <= team.settleTime()) {
    team.start(now);
    prepared = false;
  }
}

void Director::rebuild(double now) {
  if (busy()) return;
  const uint8_t blank[COLUMNS] = {0};
  team.plan(blank);
  team.start(now);
  prepared = false;
}

// ---------------------------------------------------------------- hidden test mode
namespace {
// HHMM shown one after the other; -1 = take everything down. The second half is at night.
constexpr int16_t TOUR[] = {-1, 959, 1000, 1001, 1002, -1, 1959, 2000, 2359, 0};
constexpr int TOUR_STEPS = sizeof(TOUR) / sizeof(TOUR[0]);
constexpr int TOUR_NIGHT = 5;
}  // namespace

void Demo::start(Director& d, double now) {
  d.abort(now);
  step = 0;
  t = 0;
  pause = 0;
}

void Demo::stop(Director& d) {
  if (!active()) return;
  d.abort(t);
  step = -1;                                  // the director then builds the real time again
}

Sky Demo::sky() const {
  Sky s;
  s.day = step < TOUR_NIGHT ? 1 : 0;
  return s;
}

void Demo::update(Director& d, double dt) {
  if (!active()) return;
  t += dt * SPEED;
  for (int i = 0; i < COLUMNS; i++) d.col[i].pose(t);
  if (d.busy()) return;
  pause += (float)(dt * SPEED);
  if (pause < 1.5f) return;                   // show the result for a moment
  pause = 0;
  if (step >= TOUR_STEPS) { step = -1; return; }
  int v = TOUR[step];
  uint8_t face[COLUMNS] = {0};
  if (v >= 0) {
    const int digit[COLUMNS] = {v / 1000, v / 100 % 10, v / 10 % 10, v % 10};
    for (int i = 0; i < COLUMNS; i++) face[i] = digitMask(digit[i]);
  }
  d.team.plan(face);
  d.team.start(t);
  step++;
}

// ---------------------------------------------------------------- rendering
namespace {
void hexBar(Canvas& c, float x, float y, float a, float len, float th, uint16_t color) {
  float ux = cosf(a), uy = sinf(a), nx = -uy, ny = ux;
  float h = len / 2, w = th / 2;
  const float along[6] = {-h, -h + w, h - w, h, h - w, -h + w};
  const float side[6] = {0, -w, -w, 0, w, w};
  int px[6], py[6];
  for (int i = 0; i < 6; i++) {
    px[i] = (int)lroundf(x + ux * along[i] + nx * side[i]);
    py[i] = (int)lroundf(y + uy * along[i] + ny * side[i]);
  }
  for (int i = 1; i < 5; i++) c.fillTriangle(px[0], py[0], px[i], py[i], px[i + 1], py[i + 1], color);
}

float barLen(float angle) { return mix(34, 48, fabsf(sinf(angle))); }

void litBar(Canvas& c, float x, float y, float a, bool daytime) {
  float len = barLen(a);
  if (daytime) {                                   // dark rim so it stands out on a bright sky
    hexBar(c, x, y, a, len, 10, rgbBE(110, 50, 0));
    hexBar(c, x, y, a, len - 3, 7, rgbBE(255, 165, 0));
    hexBar(c, x, y, a, len - 9, 2, rgbBE(255, 232, 140));
  } else {                                         // soft cream glow at night
    hexBar(c, x, y, a, len, 10, rgbBE(170, 150, 110));
    hexBar(c, x, y, a, len - 2, 8, rgbBE(252, 240, 200));
  }
}

void ladder(Canvas& c, int x, int top) {
  const uint16_t rail = rgbBE(120, 135, 165);
  c.fillRect(x - 7, top, 2, FLOOR_Y - top, rail);
  c.fillRect(x + 6, top, 2, FLOOR_Y - top, rail);
  for (int y = FLOOR_Y - 6; y > top; y -= 8) c.fillRect(x - 5, y, 11, 2, rail);
}

void worker(Canvas& c, int index, const Pose& p, double now) {
  static const uint8_t HAT[COLUMNS][3] = {{255, 210, 40}, {240, 80, 60}, {245, 245, 245}, {80, 160, 255}};
  const uint16_t hat = rgbBE(HAT[index][0], HAT[index][1], HAT[index][2]);
  const uint16_t skin = rgbBE(245, 190, 150), suit = rgbBE(50, 100, 200), vest = rgbBE(255, 120, 20);
  const uint16_t boot = rgbBE(70, 45, 30), ink = rgbBE(15, 15, 25), glove = rgbBE(230, 230, 230);
  int x = (int)lroundf(p.x), y = (int)lroundf(p.feet);
  bool moving = p.walking || p.climbing;
  int step = moving ? ((int)(now * 8) & 1 ? 1 : -1) : 0;
  int bob = step > 0 ? 1 : 0;

  for (int s = -1; s <= 1; s += 2) {             // legs
    int lift = s == step ? 3 : 0;
    c.fillRect(x + s * 3 - 2, y - 9, 4, 7 - lift, suit);
    c.fillRect(x + s * 3 - 3, y - 3 - lift, 6, 3, boot);
  }
  y -= bob;
  c.fillRect(x - 6, y - 18, 12, 10, suit);       // body + vest
  c.fillRect(x - 6, y - 18, 4, 9, vest);
  c.fillRect(x + 2, y - 18, 4, 9, vest);
  c.fillRect(x - 6, y - 13, 12, 2, rgbBE(250, 250, 180));
  c.fillRect(x - 4, y - 25, 9, 7, skin);         // head
  bool blink = fmod(now + index * 1.3, 4.1) < 0.12;
  if (!blink) {
    c.fillRect(x - 2, y - 23, 2, 2, ink);
    c.fillRect(x + 2, y - 23, 2, 2, ink);
  }
  c.fillRect(x - 4, y - 29, 9, 4, hat);          // hard hat
  c.fillRect(x - 6, y - 26, 13, 2, hat);
  c.fillRect(x - 2, y - 30, 5, 1, hat);

  bool wave = !p.carrying && !moving && p.feet >= FLOOR_Y - 0.5f && fmod(now + index * 5.7, 23.0) < 1.6;
  for (int s = -1; s <= 1; s += 2) {             // arms
    int sx = x + s * 6, sy = y - 16, hx = x + s * 9, hy = y - 9 + s * step * 2;
    if (p.carrying && !p.flying) {
      float ba = p.barAngle;
      float flatX = p.barX + s * 9, flatY = p.barY + 4;
      float upX = p.barX, upY = p.barY + s * 6;
      float f = fabsf(sinf(ba));
      hx = (int)lroundf(mix(flatX, upX, f));
      hy = (int)lroundf(mix(flatY, upY, f));
      if (hx > x + 12) hx = x + 12;
      if (hx < x - 12) hx = x - 12;
      if (hy < y - 31) hy = y - 31;
      if (hy > y - 4) hy = y - 4;
    } else if (p.cheering) {
      hx = x + s * 11;
      hy = y - 28 - (((int)(now * 8) + (s > 0)) & 1) * 3;
    } else if (p.reach) {                          // throwing / ready to catch
      hx = x + p.reach * 10 + s * 2;
      hy = y - 23 + s * 3;
    } else if (p.climbing) {
      hx = x + s * 7;
      hy = y - 22 + s * step * 5;
    } else if (wave && s == 1) {
      hx = x + 10 + ((int)(now * 6) & 1) * 2;
      hy = y - 27;
    }
    c.thickLine(sx, sy, hx, hy, 3, suit);
    c.fillRect(hx - 1, hy - 1, 3, 3, glove);
  }
}
}  // namespace

namespace {
void gear(Canvas& c, int x, int y, uint16_t col) {   // settings button
  for (int k = 0; k < 8; k++) {
    float a = k * 0.785398f;
    c.thickLine(x, y, x + (int)lroundf(8 * cosf(a)), y + (int)lroundf(8 * sinf(a)), 3, col);
  }
  c.fillCircle(x, y, 6, col);
  c.fillCircle(x, y, 2, rgbBE(20, 30, 50));
}
}  // namespace

void drawColumn(Canvas& c, int index, const Pose& p, double now, bool daytime) {
  const int cx = COL_X[index];
  for (int s = 0; s < 7; s++)                     // empty sockets
    hexBar(c, cx + SEG[s].x, SEG[s].y, SEG[s].vert ? HALF_PI_F : 0, SEG[s].vert ? 48 : 34, 4,
           daytime ? rgbBE(100, 162, 224) : rgbBE(26, 42, 70));
  c.fillRect(cx - 21, FLOOR_Y + 3, 42, 9, daytime ? rgbBE(75, 48, 28) : rgbBE(8, 8, 14));      // hatch
  c.rect(cx - 22, FLOOR_Y + 2, 44, 11, daytime ? rgbBE(175, 130, 80) : rgbBE(90, 100, 130));
  if (p.feet < FLOOR_Y - 0.5f) ladder(c, (int)lroundf(p.x), (int)lroundf(p.feet) - 2);
  for (int s = 0; s < 7; s++)
    if (p.mask >> s & 1) litBar(c, cx + SEG[s].x, SEG[s].y, SEG[s].vert ? HALF_PI_F : 0, daytime);
  worker(c, index, p, now);
  if (p.carrying && !p.flying) {                  // keep the bar inside its column
    float ext = fabsf(cosf(p.barAngle)) * barLen(p.barAngle) / 2 + fabsf(sinf(p.barAngle)) * 5;
    float bx = constrain(p.barX, cx - COL_HALF + ext, cx + COL_HALF - ext);
    litBar(c, bx, p.barY, p.barAngle, daytime);
  }
}

namespace {
// A corrugated site container standing on the deck, lit like the rest of the scenery. The warning
// sign on its wall says whether the alarm is armed; the beacon on the roof blinks when it is.
void alarmBox(Canvas& c, bool armed, bool day, double now) {
  const uint16_t wall  = day ? rgbBE(196, 84, 48)   : rgbBE(66, 48, 66);
  const uint16_t rib   = day ? rgbBE(160, 62, 36)   : rgbBE(48, 36, 54);
  const uint16_t light = day ? rgbBE(224, 112, 70)  : rgbBE(84, 66, 88);
  const uint16_t frame = day ? rgbBE(112, 42, 28)   : rgbBE(32, 28, 44);
  const uint16_t rim   = day ? rgbBE(244, 150, 100) : rgbBE(120, 145, 180);   // sun / moonlight
  const int x = BOX_X, y = BOX_Y, w = BOX_W, h = BOX_H - 2;   // 2 px of blocks under it

  c.fillRect(x + 2, y + h, 7, 2, rgbBE(60, 56, 60));                // wooden blocks
  c.fillRect(x + w - 9, y + h, 7, 2, rgbBE(60, 56, 60));
  c.fillRect(x, y, w, h, wall);
  for (int i = x + 4; i < x + w - 4; i += 4) {                      // corrugation
    c.fillRect(i, y + 3, 1, h - 6, light);
    c.fillRect(i + 1, y + 3, 2, h - 6, rib);
  }
  c.fillRect(x, y, w, 3, frame);                                    // top and bottom rails
  c.fillRect(x, y + h - 3, w, 3, frame);
  c.fillRect(x, y, w, 1, rim);
  c.fillRect(x, y, 3, h, frame);                                    // corner posts
  c.fillRect(x + w - 3, y, 3, h, frame);
  for (int cx : {x, x + w - 3})                                     // corner castings
    for (int cy : {y, y + h - 3}) c.fillRect(cx + 1, cy + 1, 1, 1, rim);

  const bool blink = armed && fmod(now, 1.6) < 0.8;                 // roof beacon
  c.fillRect(x + w - 13, y - 2, 7, 2, frame);
  c.fillRect(x + w - 12, y - 6, 5, 4, blink ? rgbBE(255, 190, 40)
                                      : armed ? rgbBE(200, 120, 20) : rgbBE(105, 100, 105));
  if (blink) {
    c.fillRect(x + w - 16, y - 5, 2, 1, rgbBE(255, 210, 90));
    c.fillRect(x + w - 5, y - 5, 2, 1, rgbBE(255, 210, 90));
    c.fillRect(x + w - 10, y - 10, 1, 2, rgbBE(255, 210, 90));
  }

  const uint16_t plate = armed ? (day ? rgbBE(255, 200, 30) : rgbBE(226, 176, 50))
                               : (day ? rgbBE(232, 230, 220) : rgbBE(140, 146, 164));
  const uint16_t ink = rgbBE(28, 24, 24);
  const int pw = 33, ph = 21, px = x + (w - pw) / 2, py = y + 4;    // sign bolted to the wall
  c.fillRect(px, py, pw, ph, plate);
  c.rect(px, py, pw, ph, ink);
  const char* state = armed ? "ON" : "OFF";
  c.text(px + (pw - Canvas::textW("ALARM", 1) + 1) / 2, py + 3, "ALARM", ink);
  c.text(px + (pw - Canvas::textW(state, 1) + 1) / 2, py + 12, state, ink);
}
}  // namespace

void drawScene(Canvas& c, const Pose pose[COLUMNS], const Header& h, double now) {
  const bool daytime = h.sky.day >= 0.5f;
  drawScenery(c, h.sky, now);
  alarmBox(c, h.alarm[0] != 0, daytime, now);
  for (int i = 0; i < COLUMNS; i++) drawColumn(c, i, pose[i], now, daytime);
  for (int i = 0; i < COLUMNS; i++)               // thrown bars go in front of everything
    if (pose[i].flying) litBar(c, pose[i].barX, pose[i].barY, pose[i].barAngle, daytime);
  if (h.synced) {                                 // colon blinks once per second
    uint16_t col = fmod(now, 2.0) < 1.0 ? (daytime ? rgbBE(255, 165, 0) : rgbBE(245, 205, 120))
                                        : (daytime ? rgbBE(200, 120, 20) : rgbBE(110, 95, 70));
    c.fillCircle(160, 90, 5, col);
    c.fillCircle(160, 132, 5, col);
  }
  const uint16_t ink = daytime ? rgbBE(15, 40, 80) : rgbBE(190, 200, 225);
  c.text(6, 5, h.date, ink);
  if (h.alarm[0]) {                               // small bell + alarm time
    c.fillCircle(105, 7, 3, ink);
    c.fillRect(102, 7, 7, 4, ink);
    c.fillRect(100, 11, 11, 1, ink);
    c.fillRect(104, 13, 3, 2, ink);
    c.text(115, 5, h.alarm, ink);
  }
  c.fillCircle(284, 10, 3, h.online ? rgbBE(60, 220, 110) : rgbBE(110, 110, 120));
  gear(c, 306, 10, ink);
  if (h.status[0]) {
    int w = Canvas::textW(h.status, 1);
    c.fillRect(160 - w / 2 - 4, 19, w + 8, 13, rgbBE(14, 18, 32));
    c.text(160 - w / 2, 22, h.status, rgbBE(255, 220, 120));
  }
}
