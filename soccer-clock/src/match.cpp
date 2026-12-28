#include "match.h"
#include <math.h>
#include <time.h>
#include <string.h>
#include <stdlib.h>

namespace {
constexpr float RUN_SPEED = 120;                     // px/s
constexpr float T_FOLLOW = 0.16f, T_BETWEEN = 0.40f; // after a kick / least time between two
constexpr int REACH = 9, KICK_Y = FLOOR_Y - 5, HEAD_Y = FLOOR_Y - 37, NET_Y = FLOOR_Y - 6;
constexpr float PI_F = 3.14159265f;

float mix(float a, float b, float f) { return a + (b - a) * f; }
float clamp01(float f) { return f < 0 ? 0 : f > 1 ? 1 : f; }
int popcount(uint32_t v) { int n = 0; for (; v; v &= v - 1) n++; return n; }

// Slot = column of the lattice (-21, -11, 0, 11, 21) and row 0..10, listed segment by segment.
constexpr int8_t SX[SLOTS] = {-11, 0, 11,  21, 21, 21, 21,  21, 21, 21, 21,  -11, 0, 11,
                              -21, -21, -21, -21,  -21, -21, -21, -21,  -11, 0, 11};
constexpr int8_t SR[SLOTS] = {0, 0, 0,  1, 2, 3, 4,  6, 7, 8, 9,  10, 10, 10,
                              6, 7, 8, 9,  1, 2, 3, 4,  5, 5, 5};
constexpr uint8_t FIRST[8] = {0, 3, 7, 11, 14, 18, 22, 25};
}  // namespace

uint8_t digitMask(int d) {
  static const uint8_t M[10] = {63, 6, 91, 79, 102, 109, 125, 7, 127, 111};
  return d < 0 || d > 9 ? 0 : M[d];
}

uint32_t digitBalls(int d) {
  uint32_t m = 0;
  for (int s = 0; s < 7; s++)
    if (digitMask(d) >> s & 1)
      for (int i = FIRST[s]; i < FIRST[s + 1]; i++) m |= 1u << i;
  return m;
}

void slotPos(int s, int& dx, int& y) { dx = SX[s]; y = ROW0 + SR[s] * PITCH; }

// ---------------------------------------------------------------- planning
// Earliest moment player p can play a ball while standing at x.
float Match::ready(int p, int x) const {
  int n = touches[p];
  if (!n) return 0.1f + fabsf((float)(x - COL_X[p])) / RUN_SPEED;
  const Touch& l = touch[p][n - 1];
  float run = T_FOLLOW + fabsf((float)(x - l.x)) / RUN_SPEED + 0.06f;
  return l.t + (run > T_BETWEEN ? run : T_BETWEEN);
}

void Match::addTouch(int p, float t, int x, int dir, bool head) {
  if (touches[p] >= MAX_TOUCH) { overflow = true; return; }
  touch[p][touches[p]++] = {t, (int16_t)x, (int8_t)dir, head};
}

// One ball from (a, s0) to (b, s1). Player a plays it, and player b too if that is another one.
void Match::play(int a, int s0, int b, int s1) {
  if (balls >= MAX_BALLS) { overflow = true; return; }
  const int n = balls;
  Ball& q = ball[balls++];
  int x0 = COL_X[a], y0 = NET_Y, x1 = COL_X[b], y1 = NET_Y, dx;
  if (s0 >= 0) { slotPos(s0, dx, y0); x0 += dx; }
  if (s1 >= 0) { slotPos(s1, dx, y1); x1 += dx; }
  auto keep = [](int p, int x) { return constrain(x, COL_X[p] - 20, COL_X[p] + 20); };

  int dir = x1 > x0 ? 1 : x1 < x0 ? -1 : (n & 1 ? 1 : -1);
  bool head = a == b && s0 >= 0 && s1 >= 0 && n % 3 == 1;   // now and then a header
  int pa = keep(a, head ? x0 : x0 - dir * REACH);
  q.xa = pa + (head ? 0 : dir * REACH);
  q.ya = head ? HEAD_Y : KICK_Y;
  float drop = s0 >= 0 ? 0.28f + (q.ya - y0) / 420.0f : 0.25f;
  float ta = ready(a, pa);
  if (ta < drop) ta = drop;

  q.tb = 0;
  if (a != b) {                                             // pass to the other player's feet
    int pb = COL_X[b] + dir * 4;
    float pass = 0.35f + abs(b - a) * 0.12f, rb = ready(b, pb);
    if (ta < rb - pass) ta = rb - pass;
    q.tb = ta + pass;
    q.xb = pb - dir * REACH;
    q.yb = KICK_Y;
    addTouch(b, q.tb, pb, -dir, false);
    passes++;
  } else {
    q.tb = ta;
    q.xb = q.xa;
    q.yb = q.ya;
  }
  addTouch(a, ta, pa, dir, head);
  q.ta = ta;
  q.t0 = ta - drop;
  q.t1 = q.tb + (s1 >= 0 ? 0.24f + (q.yb - y1) / 500.0f : 0.28f);
  q.c0 = a; q.s0 = s0; q.c1 = b; q.s1 = s1;
  if (q.t1 > settle) settle = q.t1;
}

// Everything comes down at once, bounces and rolls into the goals.
void Match::collapse() {
  for (int c = 0; c < COLUMNS; c++)
    for (int s = 0; s < SLOTS; s++) {
      if (!(wall[c] >> s & 1)) continue;
      Ball& q = ball[balls++];
      int dx, y;
      slotPos(s, dx, y);
      q.t0 = (10 - SR[s]) * 0.07f + ((s * 7 + c * 3) % 5) * 0.03f;
      q.ta = q.tb = q.t0 + 0.25f + (KICK_Y - y) / 420.0f;
      q.t1 = q.tb + 0.45f + (s % 4) * 0.08f;
      q.xa = q.xb = COL_X[c] + dx + (s % 3 - 1) * 4;
      q.ya = q.yb = KICK_Y;
      q.c0 = q.c1 = c;
      q.s0 = s;
      q.s1 = NET;
      if (q.t1 > settle) settle = q.t1;
    }
}

void Match::plan(const uint32_t to[COLUMNS]) {
  uint32_t take[COLUMNS], give[COLUMNS], any = 0;
  bool idle[COLUMNS];                                 // nothing to change: can help others
  balls = passes = 0;
  settle = total = 0;
  overflow = false;
  for (int i = 0; i < COLUMNS; i++) {
    touches[i] = 0;
    take[i] = wall[i] & ~to[i];
    give[i] = to[i] & ~wall[i];
    idle[i] = !take[i] && !give[i];
    any |= to[i];
  }
  if (!any) { collapse(); total = settle; return; }

  auto lowest = [](uint32_t m) {                      // the ball nearest the ground
    int best = -1;
    for (int s = 0; s < SLOTS; s++)
      if ((m >> s & 1) && (best < 0 || SR[s] > SR[best])) best = s;
    return best;
  };
  auto helperFor = [&](int i) {                       // a neighbour with nothing to do
    int h = -1;
    for (int k = i - 1; k <= i + 1; k += 2)
      if (k >= 0 && k < COLUMNS && idle[k] && (h < 0 || touches[k] < touches[h])) h = k;
    return h;
  };

  // 1) balls that can stay in their own digit, shortest way first
  for (int i = 0; i < COLUMNS; i++)
    while (take[i] && give[i]) {
      int br = 0, bg = 0, best = 1 << 30;
      for (int r = 0; r < SLOTS; r++) {
        if (!(take[i] >> r & 1)) continue;
        for (int g = 0; g < SLOTS; g++) {
          if (!(give[i] >> g & 1)) continue;
          int d = abs(SX[r] - SX[g]) + abs(SR[r] - SR[g]) * PITCH - SR[r];
          if (d < best) { best = d; br = r; bg = g; }
        }
      }
      play(i, br, i, bg);
      take[i] &= ~(1u << br);
      give[i] &= ~(1u << bg);
    }
  // 2) one digit has too many and another too few: pass them across, nearest first
  for (int dist = 1; dist < COLUMNS; dist++)
    for (int a = 0; a < COLUMNS; a++)
      for (int b = 0; b < COLUMNS; b++)
        while (abs(a - b) == dist && take[a] && give[b]) {
          int r = lowest(take[a]), g = lowest(give[b]);
          play(a, r, b, g);
          take[a] &= ~(1u << r);
          give[b] &= ~(1u << g);
        }
  // 3) still missing: out of the own goal, or an idle neighbour passes them over
  for (int i = 0; i < COLUMNS; i++)
    while (give[i]) {
      int g = lowest(give[i]), h = helperFor(i);
      play(h < 0 ? i : h, NET, i, g);
      give[i] &= ~(1u << g);
    }
  // 4) still too many: a shot at the own goal, or an idle neighbour finishes the move
  for (int i = 0; i < COLUMNS; i++)
    while (take[i]) {
      int r = lowest(take[i]), h = helperFor(i);
      play(i, r, h < 0 ? i : h, NET);
      take[i] &= ~(1u << r);
    }
  total = balls ? settle + (passes ? 1.7f : 0.5f) : 0;   // run home, cheer after teamwork
}

void Match::start(double now) {
  begun = now;
  running = balls > 0;
}

uint32_t Match::wallAt(int c, float t) const {
  uint32_t m = wall[c];
  for (int i = 0; i < balls; i++) {
    const Ball& q = ball[i];
    if (q.c0 == c && q.s0 >= 0 && t >= q.t0) m &= ~(1u << q.s0);
    if (q.c1 == c && q.s1 >= 0 && t >= q.t1) m |= 1u << q.s1;
  }
  return m;
}

void Match::retire(double now) {
  if (running && now - begun >= total) abort(now);
}

void Match::abort(double now) {
  if (!running) return;
  uint32_t m[COLUMNS];
  for (int i = 0; i < COLUMNS; i++) m[i] = wallAt(i, (float)(now - begun));
  memcpy(wall, m, sizeof wall);
  running = false;
}

void Match::frame(double now, Frame& f) {
  f.flying = 0;
  float t = (float)(now - begun);
  if (t < 0) t = 0;
  for (int i = 0; i < COLUMNS; i++) {
    f.wall[i] = running ? wallAt(i, t) : wall[i];
    Pose& p = f.pose[i];
    p = Pose();
    p.x = COL_X[i];
    if (!running || !touches[i]) continue;
    int k = 0;                                       // k = next touch
    while (k < touches[i] && touch[i][k].t <= t) k++;
    const Touch* last = k ? &touch[i][k - 1] : nullptr;
    const Touch* next = k < touches[i] ? &touch[i][k] : nullptr;
    float from = last ? last->x : COL_X[i], to = next ? next->x : COL_X[i];
    float go = last ? last->t + T_FOLLOW : 0;        // follow through, then run
    float d = to - from, need = fabsf(d) / RUN_SPEED;
    p.x = need > 0 ? mix(from, to, clamp01((t - go) / need)) : from;
    p.running = t > go && t < go + need;
    p.dir = d < 0 ? -1 : 1;
    const Touch* hit = last && t - last->t < T_FOLLOW ? last : next && next->t - t < 0.10f ? next : nullptr;
    if (hit) {
      float s = t < hit->t ? 1 - (hit->t - t) / 0.10f : 1 - (t - hit->t) / T_FOLLOW;
      (hit->head ? p.jump : p.kick) = s;
      if (!p.running || !hit->head) p.dir = hit->dir;
    }
    p.cheering = passes && t > settle + 0.45f;
  }
  if (!running) return;
  for (int i = 0; i < balls; i++) {
    const Ball& q = ball[i];
    if (t < q.t0 || t >= q.t1) continue;
    int dx, x0 = COL_X[q.c0], y0 = NET_Y, x1 = COL_X[q.c1], y1 = NET_Y;
    if (q.s0 >= 0) { slotPos(q.s0, dx, y0); x0 += dx; }
    if (q.s1 >= 0) { slotPos(q.s1, dx, y1); x1 += dx; }
    float x, y;
    if (t < q.ta) {                                  // falls faster and faster
      float s = (t - q.t0) / (q.ta - q.t0);
      x = mix(x0, q.xa, s);
      y = mix(y0, q.ya, s * s);
    } else if (t < q.tb) {                           // pass: a lob
      float s = (t - q.ta) / (q.tb - q.ta);
      x = mix(q.xa, q.xb, s);
      y = mix(q.ya, q.yb, s) - (16 + 0.10f * fabsf((float)(q.xb - q.xa))) * sinf(PI_F * s);
    } else {
      float s = (t - q.tb) / (q.t1 - q.tb);
      x = mix(q.xb, x1, s);
      if (q.s1 >= 0) y = mix(q.yb, y1, 1 - (1 - s) * (1 - s));   // slows down on the way up
      else y = mix(q.yb, y1, s) - 13 * sinf(PI_F * s);
    }
    f.fly[f.flying++] = {(int16_t)lroundf(x), (int16_t)lroundf(y), (uint8_t)((int)(t * 14) + i)};
  }
}

// ---------------------------------------------------------------- timing
void Director::faceAt(long long epoch, uint32_t out[COLUMNS]) {
  time_t t = (time_t)epoch;
  struct tm l;
  localtime_r(&t, &l);
  out[0] = digitBalls(l.tm_hour / 10);
  out[1] = digitBalls(l.tm_hour % 10);
  out[2] = digitBalls(l.tm_min / 10);
  out[3] = digitBalls(l.tm_min % 10);
}

void Director::update(double now) {
  match.retire(now);
  if (match.busy()) return;
  long long minute = (long long)(now / 60) * 60;
  float left = (float)(minute + 60 - now);
  uint32_t cur[COLUMNS], next[COLUMNS];
  faceAt(minute, cur);
  faceAt(minute + 60, next);
  const size_t n = sizeof cur;
  if (!memcmp(match.wall, next, n) && left < 45) return;   // already built for the next minute
  if (memcmp(match.wall, cur, n)) {                        // boot, tap or clock correction
    match.plan(cur);
    match.start(now);
    prepared = false;
    return;
  }
  if (!memcmp(cur, next, n)) return;
  if (!prepared || memcmp(preparedFor, next, n)) {
    match.plan(next);
    memcpy(preparedFor, next, n);
    prepared = true;
  }
  if (left <= match.settleTime() + 0.05f) {                // the last ball lands at second 00
    match.start(now);
    prepared = false;
  }
}

void Director::rebuild(double now) {
  if (match.busy()) return;
  const uint32_t blank[COLUMNS] = {0};
  match.plan(blank);
  match.start(now);
  prepared = false;
}

// ---------------------------------------------------------------- hidden test mode
namespace {
// HHMM shown one after the other; -1 = everything falls down. The second half is at night.
constexpr int16_t TOUR[] = {-1, 959, 1000, 1001, 1002, -1, 1959, 2000, 2359, 0};
constexpr int TOUR_STEPS = sizeof(TOUR) / sizeof(TOUR[0]);
constexpr int TOUR_NIGHT = 5;
}  // namespace

void Demo::start(Director& d, double now) {
  d.abort(now);
  step = 0;
  t = 0;
  pause = 0;
  celebrating = -1;
}

void Demo::stop(Director& d) {
  if (!active()) return;
  d.abort(t);
  step = -1;                                  // the director then builds the real time again
  celebrating = -1;
}

Sky Demo::sky() const {
  Sky s;
  s.day = step <= TOUR_NIGHT ? 1 : 0;
  return s;
}

void Demo::update(Director& d, double dt) {
  if (!active()) return;
  t += dt * SPEED;
  d.match.retire(t);
  if (d.match.busy()) return;
  if (celebrating >= 0) {                     // at normal speed
    celebrating += (float)dt;
    if (celebrating < PARTY_S) return;
    celebrating = -1;
  }
  pause += (float)(dt * SPEED);
  if (pause < 1.5f) return;                   // show the result for a moment
  if (step > 0 && TOUR[step - 1] >= 0 && TOUR[step - 1] % 100 == 0 && pause < 100) {
    pause = 100;                              // a full hour: celebrate it once
    celebrating = 0;
    return;
  }
  pause = 0;
  if (step >= TOUR_STEPS) { step = -1; return; }
  int v = TOUR[step];
  uint32_t face[COLUMNS] = {0};
  if (v >= 0) {
    const int digit[COLUMNS] = {v / 1000, v / 100 % 10, v / 10 % 10, v % 10};
    for (int i = 0; i < COLUMNS; i++) face[i] = digitBalls(digit[i]);
  }
  d.match.plan(face);
  d.match.start(t);
  step++;
}

// ---------------------------------------------------------------- rendering
void drawBall(Canvas& c, int x, int y, uint8_t spin, bool day) {
  // 9x9: . nothing, o rim, w white, k black patch. Four turns, so a flying ball rolls.
  static const char* const ART[2][9] = {
    {"..ooooo..", ".owwwwwo.", "owwwwwwwo", "owwkkkwwo", "owwkkkwwo", "owwwkwwwo", "owwwwwwwo", ".okwwwko.", "..ooooo.."},
    {"..ooooo..", ".owkkwwo.", "owwwkwwwo", "owwwwwwwo", "okwwwwwko", "okkwwwkko", "owwwwwwwo", ".owwkwwo.", "..ooooo.."}};
  if (y + 4 < c.y0 || y - 4 >= c.y0 + c.h) return;
  const uint16_t rim = day ? rgbBE(32, 62, 34) : rgbBE(10, 32, 22);
  const uint16_t white = day ? rgbBE(255, 255, 255) : rgbBE(250, 246, 226), black = rgbBE(35, 38, 48);
  const char* const* art = ART[spin & 1];
  const bool flip = spin & 2;
  for (int r = 0; r < 9; r++)
    for (int k = 0; k < 9; k++) {
      char a = art[flip ? 8 - r : r][flip ? 8 - k : k];
      if (a != '.') c.fillRect(x - 4 + k, y - 4 + r, 1, 1, a == 'w' ? white : a == 'o' ? rim : black);
    }
}

namespace {
void gear(Canvas& c, int x, int y, uint16_t col) {   // settings button
  for (int k = 0; k < 8; k++) {
    float a = k * 0.785398f;
    c.thickLine(x, y, x + (int)lroundf(8 * cosf(a)), y + (int)lroundf(8 * sinf(a)), 3, col);
  }
  c.fillCircle(x, y, 6, col);
  c.fillCircle(x, y, 2, rgbBE(20, 30, 50));
}

void tinyNumber(Canvas& c, int cx, int y, int n, uint16_t col) {   // 3x5 digits
  static const uint16_t D[10] = {0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF};
  int x = n > 9 ? cx - 3 : cx - 1;
  for (int k = n > 9 ? 10 : 1; k; k /= 10, x += 4)
    for (int i = 0; i < 15; i++)
      if (D[n / k % 10] >> (14 - i) & 1) c.fillRect(x + i % 3, y + i / 3, 1, 1, col);
}

void goal(Canvas& c, int cx, bool day) {
  const uint16_t post = day ? rgbBE(250, 250, 250) : rgbBE(205, 212, 225);
  const uint16_t net = day ? rgbBE(138, 190, 130) : rgbBE(70, 108, 88);
  const int w = 50, h = 30, x = cx - w / 2, y = FLOOR_Y - h;
  for (int i = 4; i < w; i += 5) c.fillRect(x + i, y + 2, 1, h - 2, net);
  for (int j = 5; j < h; j += 5) c.fillRect(x + 2, y + j, w - 4, 1, net);
  c.fillRect(x, y, w, 2, post);
  c.fillRect(x, y, 2, h, post);
  c.fillRect(x + w - 2, y, 2, h, post);
}

// Scoreboard on two legs. Lit amber when the alarm is armed.
void scoreboard(Canvas& c, const char* alarm, bool day, const Kit& k) {
  const uint16_t frame = day ? rgbBE(60, 66, 80) : rgbBE(74, 84, 104), glass = rgbBE(12, 14, 20);
  const uint16_t lit = alarm[0] ? rgbBE(255, 190, 40) : rgbBE(128, 132, 142);
  c.fillRect(BOX_X + 8, BOX_Y + BOX_H, 3, 6, frame);
  c.fillRect(BOX_X + BOX_W - 11, BOX_Y + BOX_H, 3, 6, frame);
  c.fillRect(BOX_X, BOX_Y, BOX_W, BOX_H, frame);
  c.fillRect(BOX_X + 2, BOX_Y + 2, BOX_W - 4, 4, be(k.shirt));
  c.fillRect(BOX_X + 2, BOX_Y + 7, BOX_W - 4, BOX_H - 9, glass);
  const char* s = alarm[0] ? alarm : "OFF";
  c.text(160 - (Canvas::textW("ALARM", 1) - 1) / 2, BOX_Y + 11, "ALARM", lit);
  c.text(160 - (Canvas::textW(s, 1) - 1) / 2, BOX_Y + 21, s, lit);
}

void celebration(Canvas& c, float t, const Kit& k, const uint8_t* logo) {
  uint32_t r = 99;                                   // confetti in the team's colours
  for (int i = 0; i < 90; i++) {
    r = r * 1664525u + 1013904223u;
    int x = (r >> 8) % SCR_W;
    float delay = ((r >> 17) % 100) / 45.0f, speed = 70 + (r >> 25) % 60;
    int y = (int)((t - delay) * speed);
    if (y < 0) continue;
    x += (int)(6 * sinf(t * 4 + i));
    c.fillRect(x, y, 3, 1 + ((int)(t * 9 + i) & 3), i % 3 == 0 ? rgbBE(255, 215, 60)
                                                   : be(i % 3 == 1 ? k.shirt : k.second));
  }
  float y = 118;                                     // the logo drops in, bounces, and leaves
  if (t < 0.5f) y = mix(-60, 118, (t / 0.5f) * (t / 0.5f));
  else if (t < 1.3f) y = 118 - 26 * sinf(PI_F * (t - 0.5f) / 0.8f) * (1.3f - t) / 0.8f;
  else if (t > PARTY_S - 0.5f) y = mix(118, -60, clamp01((t - PARTY_S + 0.5f) / 0.5f));
  drawLogo(c, 160, (int)y, true, logo, k);
}
}  // namespace

void drawPlayer(Canvas& c, int index, const Pose& p, const Kit& k, double now, int floorY) {
  static const Rgb HAIR[COLUMNS] = {{90, 55, 30}, {235, 195, 90}, {30, 25, 25}, {175, 80, 35}};
  static const Rgb SKIN[COLUMNS] = {{245, 195, 155}, {250, 205, 170}, {135, 85, 55}, {225, 170, 125}};
  static const uint8_t NUMBER[COLUMNS] = {7, 10, 9, 11};
  const uint16_t hair = be(HAIR[index]), skin = be(SKIN[index]), ink = rgbBE(15, 15, 25);
  const uint16_t shirt = be(k.shirt), second = be(k.second), shorts = be(k.shorts), socks = be(k.socks);
  const uint16_t sleeve = k.pattern == PAT_SLEEVES ? second : shirt, boot = rgbBE(20, 20, 25);
  int x = (int)lroundf(p.x), y = floorY - (int)lroundf(6 * p.jump);
  if (p.cheering) y -= (int)(4 * fabs(sin(now * 9 + index)));
  if (y < c.y0 || y - 36 >= c.y0 + c.h) return;
  int step = p.running ? ((int)(now * 11) & 1 ? 1 : -1) : 0;

  for (int s = -1; s <= 1; s += 2) {                 // legs: skin, socks, boots
    int lx = x + s * 3;
    if (p.kick > 0.05f && s == p.dir) {              // swings at the ball
      int fx = lx + (int)lroundf(6 * p.kick) * s, fy = y - 2 - (int)lroundf(4 * p.kick);
      c.thickLine(lx, y - 10, (lx + fx) / 2, y - 6 - (int)lroundf(p.kick), 3, skin);
      c.thickLine((lx + fx) / 2, y - 6 - (int)lroundf(p.kick), fx, fy, 3, socks);
      c.fillRect(s > 0 ? fx - 1 : fx - 3, fy, 5, 3, boot);
      continue;
    }
    int lift = s == step ? 3 : 0;
    c.fillRect(lx - 1, y - 11, 3, 5, skin);
    c.fillRect(lx - 1, y - 7 - lift, 3, 5, socks);
    c.fillRect(s > 0 ? lx - 1 : lx - 3, y - 2 - lift, 5, 2, boot);
  }
  c.fillRect(x - 5, y - 14, 11, 5, shorts);
  c.fillRect(x, y - 10, 1, 1, ink);

  c.fillRect(x - 6, y - 25, 13, 12, shirt);          // shirt
  if (k.pattern == PAT_STRIPES) for (int i = -4; i <= 4; i += 4) c.fillRect(x + i - 1, y - 25, 2, 12, second);
  if (k.pattern == PAT_HOOPS) for (int i = 0; i < 3; i++) c.fillRect(x - 6, y - 23 + i * 4, 13, 2, second);
  if (k.pattern == PAT_HALVES) c.fillRect(x, y - 25, 7, 12, second);
  if (k.pattern == PAT_PLAIN) c.fillRect(x - 6, y - 14, 13, 1, second);
  c.fillRect(x - 2, y - 25, 5, 1, second);           // collar
  Rgb ground = k.shirt;
  if (k.pattern != PAT_PLAIN && k.pattern != PAT_SLEEVES)   // number on a patch, else unreadable
    c.fillRect(x - 4, y - 23, 9, 7, shirt);
  tinyNumber(c, x, y - 22, NUMBER[index], be(inkOn(ground, k.second)));

  c.fillRect(x - 4, y - 32, 9, 7, skin);             // head
  c.fillRect(x - 5, y - 35, 11, 4, hair);
  c.fillRect(x - 5, y - 32, 1, 3, hair);
  c.fillRect(x + 5, y - 32, 1, 3, hair);
  if (fmod(now + index * 1.3, 4.1) >= 0.12) {
    c.fillRect(x - 2, y - 30, 2, 2, ink);
    c.fillRect(x + 2, y - 30, 2, 2, ink);
  }
  if (p.cheering) c.fillRect(x - 1, y - 27, 3, 1, ink);

  bool wave = !p.running && !p.cheering && p.kick < 0.05f && fmod(now + index * 5.7, 29.0) < 1.6;
  for (int s = -1; s <= 1; s += 2) {                 // arms
    int hx = x + s * 10, hy = y - 14 + s * step * 3;
    if (p.cheering) {
      hx = x + s * 11;
      hy = y - 35;
    } else if (p.kick > 0.05f || p.jump > 0.05f) {   // out for balance
      hx = x + s * 12;
      hy = y - 21;
    } else if (wave && s == 1) {
      hx = x + 10 + ((int)(now * 6) & 1) * 2;
      hy = y - 33;
    }
    int ex = (x + s * 7 + hx) / 2, ey = (y - 23 + hy) / 2;
    c.thickLine(ex, ey, hx, hy, 2, skin);
    c.thickLine(x + s * 7, y - 23, ex, ey, 3, sleeve);
  }
}

void drawScene(Canvas& c, const Frame& f, const Header& h, const Kit& k, const uint8_t* logo, double now) {
  const bool day = h.sky.day >= 0.5f, party = h.party >= 0;
  drawScenery(c, h.sky, k, now, party);
  drawLogo(c, 160, ROW0 + 5 * PITCH, false, logo, k);
  for (int i = 0; i < COLUMNS; i++) goal(c, COL_X[i], day);
  scoreboard(c, h.alarm, day, k);
  if (h.synced && fmod(now, 2.0) < 1.0) {            // colon: two balls, blinking
    drawBall(c, 160, ROW0 + 2 * PITCH, 0, day);
    drawBall(c, 160, ROW0 + 8 * PITCH, 0, day);
  }
  for (int i = 0; i < COLUMNS; i++)
    for (int s = 0; s < SLOTS; s++) {
      int dx, y;
      slotPos(s, dx, y);
      if (f.wall[i] >> s & 1) drawBall(c, COL_X[i] + dx, y, 0, day);
    }
  for (int i = 0; i < COLUMNS; i++) {
    Pose p = f.pose[i];
    bool idle = p.x == COL_X[i] && !p.kick && !p.jump && !p.running && !p.cheering;
    if (party && idle) p.cheering = true;
    float jug = (float)fmod(now + i * 13.0, 52.0);   // somebody with nothing to do juggles a ball
    if (idle && !party && jug < 4.2f) {
      float s = (float)fmod(jug, 0.7) / 0.7f;
      p.dir = i & 1 ? 1 : -1;
      p.kick = s < 0.15f ? 1 - s / 0.15f : s > 0.88f ? (s - 0.88f) / 0.12f : 0;
      drawPlayer(c, i, p, k, now);
      drawBall(c, COL_X[i] + p.dir * 12, FLOOR_Y - 9 - (int)(80 * s * (1 - s)), (uint8_t)(now * 8), day);
      continue;
    }
    drawPlayer(c, i, p, k, now);
  }
  for (int i = 0; i < f.flying; i++) drawBall(c, f.fly[i].x, f.fly[i].y, f.fly[i].spin, day);
  if (party) celebration(c, h.party, k, logo);

  const uint16_t ink = day ? rgbBE(15, 40, 80) : rgbBE(200, 210, 232);
  c.text(6, 5, h.date, ink);
  c.fillCircle(284, 10, 3, h.online ? rgbBE(60, 220, 110) : rgbBE(110, 110, 120));
  gear(c, 306, 10, ink);
  if (h.status[0]) {
    int w = Canvas::textW(h.status, 1);
    c.fillRect(160 - w / 2 - 4, 19, w + 8, 13, rgbBE(14, 18, 32));
    c.text(160 - w / 2, 22, h.status, rgbBE(255, 220, 120));
  }
}
