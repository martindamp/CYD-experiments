#include "match.h"
#include <math.h>
#include <time.h>
#include <string.h>
#include <stdlib.h>

namespace {
constexpr float RUN_SPEED = 130, DRIBBLE_SPEED = 95;  // px/s
constexpr float T_FOLLOW = 0.14f, T_BETWEEN = 0.34f;  // after a kick / least time between two
constexpr int REACH = 9, FOOT = 4;                    // ball next to / above the feet when kicked
constexpr float PI_F = 3.14159265f;

float mix(float a, float b, float f) { return a + (b - a) * f; }
float clamp01(float f) { return f < 0 ? 0 : f > 1 ? 1 : f; }
float dist(float dx, float dy) { return sqrtf(dx * dx + dy * dy); }

// Slot = column of the lattice (-18, -9, 0, 9, 18) and row 0..12, listed segment by segment.
constexpr int8_t SX[SLOTS] = {-9, 0, 9,  18, 18, 18, 18, 18,  18, 18, 18, 18, 18,  -9, 0, 9,
                              -18, -18, -18, -18, -18,  -18, -18, -18, -18, -18,  -9, 0, 9};
constexpr int8_t SR[SLOTS] = {0, 0, 0,  1, 2, 3, 4, 5,  7, 8, 9, 10, 11,  12, 12, 12,
                              7, 8, 9, 10, 11,  1, 2, 3, 4, 5,  6, 6, 6};
constexpr uint8_t FIRST[8] = {0, 3, 8, 13, 16, 21, 26, 29};

int netX(bool right) { return right ? SCR_W - 6 : 5; }
int netY(int n) { return MID_Y - 27 + n * 29 % 55; }  // spread over the goal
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
// Earliest moment player p can play a ball while standing at x, y.
float Match::ready(int p, int x, int y) const {
  int n = touches[p];
  if (!n) return 0.1f + dist(x - HOME_X[p], y - HOME_Y[p]) / RUN_SPEED;
  const Touch& l = touch[p][n - 1];
  float run = T_FOLLOW + dist(x - l.x, y - l.y) / RUN_SPEED + 0.05f;
  return l.t + (run > T_BETWEEN ? run : T_BETWEEN);
}

void Match::addTouch(int p, float t, int x, int y, int dir, bool kick) {
  if (touches[p] >= MAX_TOUCH) { overflow = true; return; }
  touch[p][touches[p]++] = {t, (int16_t)x, (int16_t)y, (int8_t)dir, kick};
}

// One ball from (c0, s0) to (c1, s1), by the player who gets there first. With `dribble` he fetches
// a ball out of the net, takes it along and shoots from close by.
void Match::play(int c0, int s0, int c1, int s1, bool dribble) {
  if (balls >= MAX_BALLS) { overflow = true; return; }
  const int n = balls;
  Ball& q = ball[balls++];
  int dx, x, y;
  if (s1 >= 0) { slotPos(s1, dx, y); q.x1 = COL_X[c1] + dx; q.y1 = y; }
  if (s0 >= 0) { slotPos(s0, dx, y); q.x0 = COL_X[c0] + dx; q.y0 = y; }
  if (s0 < 0) { q.x0 = netX(q.x1 > 160); q.y0 = netY(n); }
  if (s1 < 0) { q.x1 = netX(q.x0 > 160); q.y1 = netY(n); }
  const int dir = q.x1 > q.x0 ? 1 : q.x1 < q.x0 ? -1 : (n & 1 ? 1 : -1);
  const bool fetch = s0 < 0 && dribble;                      // he runs into the goal and brings it out
  q.xa = s0 >= 0 || fetch ? q.x0 : q.x0 + dir * 18;          // many balls: he stays in the goal and shoots
  q.ya = q.y0;
  x = q.xa + (fetch ? dir : -dir) * REACH;
  y = q.ya + FOOT;

  int who = 0;
  float best = 1e9f;
  for (int p = 0; p < PLAYERS; p++) {
    float cost = ready(p, x, y);
    if ((HOME_X[p] > 160) != (q.xa > 160)) cost += 0.8f;     // rather stay on the own half
    for (int o = 0; o < PLAYERS; o++) {                      // and out of each other's way
      if (o == p || !touches[o]) continue;
      const Touch& l = touch[o][touches[o] - 1];
      if (fabsf(l.t - ready(p, x, y)) < 0.6f && abs(l.x - x) < 18 && abs(l.y - y) < 26) cost += 0.5f;
    }
    if (cost < best) { best = cost; who = p; }
  }
  const float pull = s0 >= 0 ? 0 : 0.25f;                    // seen in the net this long before
  float ta = ready(who, x, y);
  if (ta < pull) ta = pull;
  addTouch(who, ta, x, y, dir, !fetch);
  q.ta = q.tb = ta;
  q.t0 = ta - pull;
  q.xb = q.xa;
  q.yb = q.ya;
  if (fetch) {
    const float ex = q.x1 - q.xa, ey = q.y1 - q.ya, d = dist(ex, ey);
    const float f = max((d - 36) / d, 18 / fabsf(ex));       // at least so far that he fits behind the ball
    q.xb = q.xa + (int)(ex * f);
    q.yb = q.ya + (int)(ey * f);
    q.tb = ta + max(d * f / DRIBBLE_SPEED, 0.25f);
    addTouch(who, q.tb, q.xb - dir * REACH, q.yb + FOOT, dir, true);
  }
  q.t1 = q.tb + 0.28f + dist(q.x1 - q.xb, q.y1 - q.yb) / 260;
  q.c0 = c0; q.s0 = s0; q.c1 = c1; q.s1 = s1;
  if (q.t1 > settle) settle = q.t1;
}

// Tap: all balls roll into the nearest goal, those closest to it first.
void Match::collapse() {
  for (int c = 0; c < COLUMNS; c++)
    for (int s = 0; s < SLOTS; s++) {
      if (!(wall[c] >> s & 1)) continue;
      Ball& q = ball[balls++];
      int dx, y;
      slotPos(s, dx, y);
      q.x0 = q.xa = q.xb = COL_X[c] + dx;
      q.y0 = q.ya = q.yb = y;
      const bool right = q.x0 > 160;
      q.x1 = netX(right);
      q.y1 = netY(s * 5 + c);
      const int far = abs(q.x1 - q.x0);
      q.t0 = q.ta = q.tb = far * 0.008f + (s * 7 % 5) * 0.06f;
      q.t1 = q.t0 + 0.35f + far / 150.0f;
      q.c0 = q.c1 = c;
      q.s0 = s;
      q.s1 = NET;
      if (q.t1 > settle) settle = q.t1;
    }
}

void Match::plan(const uint32_t to[COLUMNS]) {
  uint32_t take[COLUMNS], give[COLUMNS], any = 0;
  balls = 0;
  settle = total = 0;
  overflow = cheer = false;
  for (int p = 0; p < PLAYERS; p++) touches[p] = 0;
  for (int i = 0; i < COLUMNS; i++) {
    take[i] = wall[i] & ~to[i];
    give[i] = to[i] & ~wall[i];
    any |= to[i];
  }
  if (!any) { collapse(); total = settle; return; }

  // 1) balls that are only in the wrong place: shortest way first, also to another digit
  for (;;) {
    int ca = -1, cb = 0, r = 0, g = 0, best = 1 << 30;
    for (int a = 0; a < COLUMNS; a++)
      for (int b = 0; b < COLUMNS; b++) {
        if (!take[a] || !give[b]) continue;
        if (a != b && (give[a] || take[b])) continue;        // every digit helps itself first
        for (int i = 0; i < SLOTS; i++) {
          if (!(take[a] >> i & 1)) continue;
          for (int j = 0; j < SLOTS; j++) {
            if (!(give[b] >> j & 1)) continue;
            int d = abs(COL_X[a] + SX[i] - COL_X[b] - SX[j]) + abs(SR[i] - SR[j]) * PITCH;
            if (d < best) { best = d; ca = a; cb = b; r = i; g = j; }
          }
        }
      }
    if (ca < 0) break;
    play(ca, r, cb, g, false);
    take[ca] &= ~(1u << r);
    give[cb] &= ~(1u << g);
  }
  // 2) not needed: into a goal. 3) still missing: out of a goal. The digits take turns.
  int missing = 0;
  for (int i = 0; i < COLUMNS; i++)
    for (uint32_t m = give[i]; m; m &= m - 1) missing++;
  for (int s = 0; s < SLOTS; s++)
    for (int i = 0; i < COLUMNS; i++)
      if (take[i] >> s & 1) play(i, s, i, NET, false);
  for (int s = 0; s < SLOTS; s++)
    for (int i = 0; i < COLUMNS; i++)
      if (give[i] >> s & 1) play(i, NET, i, s, missing <= 12);
  if (!balls) return;
  float back = 0;                                            // everybody home, then cheer
  for (int p = 0; p < PLAYERS; p++) {
    if (!touches[p]) continue;
    const Touch& l = touch[p][touches[p] - 1];
    float t = l.t + T_FOLLOW + dist(l.x - HOME_X[p], l.y - HOME_Y[p]) / RUN_SPEED;
    if (t > back) back = t;
  }
  cheer = balls >= 6;
  if (back < settle) back = settle;
  total = back + (cheer ? 1.4f : 0.1f);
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
  for (int i = 0; i < COLUMNS; i++) f.wall[i] = running ? wallAt(i, t) : wall[i];
  for (int i = 0; i < PLAYERS; i++) {
    Pose& p = f.pose[i];
    p = Pose();
    p.x = HOME_X[i];
    p.y = HOME_Y[i];
    p.dir = p.x > 160 ? -1 : 1;
    p.home = !running || !touches[i];
    if (!running) continue;
    p.cheering = cheer && t > total - 1.2f;
    if (!touches[i]) continue;
    int k = 0;                                       // k = next touch
    while (k < touches[i] && touch[i][k].t <= t) k++;
    const Touch* last = k ? &touch[i][k - 1] : nullptr;
    const Touch* next = k < touches[i] ? &touch[i][k] : nullptr;
    const float x0 = last ? last->x : HOME_X[i], y0 = last ? last->y : HOME_Y[i];
    const float x1 = next ? next->x : HOME_X[i], y1 = next ? next->y : HOME_Y[i];
    const bool dribbling = last && next && !last->kick;
    const float go = last ? last->t + (dribbling ? 0 : T_FOLLOW) : 0;   // follow through, then run
    const float need = dribbling ? next->t - last->t : dist(x1 - x0, y1 - y0) / RUN_SPEED;
    const float s = need > 0 ? clamp01((t - go) / need) : 1;
    p.x = mix(x0, x1, s);
    p.y = mix(y0, y1, s);
    p.running = t > go && t < go + need;
    if (p.running && x1 != x0) p.dir = x1 < x0 ? -1 : 1;
    const Touch* hit = last && last->kick && t - last->t < T_FOLLOW ? last
                     : next && next->kick && next->t - t < 0.08f ? next : nullptr;
    if (hit) {
      p.kick = t < hit->t ? 1 - (hit->t - t) / 0.08f : 1 - (t - hit->t) / T_FOLLOW;
      p.dir = hit->dir;
    }
  }
  if (!running) return;
  for (int i = 0; i < balls; i++) {
    const Ball& q = ball[i];
    if (t < q.t0 || t >= q.t1) continue;
    float x, y;
    if (t < q.ta) {                                  // out of the goal
      float s = (t - q.t0) / (q.ta - q.t0);
      x = mix(q.x0, q.xa, s);
      y = mix(q.y0, q.ya, s);
    } else if (t < q.tb) {                           // dribbled, a little ahead of the foot
      float s = (t - q.ta) / (q.tb - q.ta);
      x = mix(q.xa, q.xb, s) + (q.x1 > q.x0 ? 2 : -2) * fabsf(sinf(t * 12));
      y = mix(q.ya, q.yb, s);
    } else {                                         // kicked: a low lob
      float s = (t - q.tb) / (q.t1 - q.tb), d = dist(q.x1 - q.xb, q.y1 - q.yb);
      bool rolls = q.ta == q.t0 && q.s1 == NET && !touches[0] && !touches[1] && !touches[2] && !touches[3];
      x = mix(q.xb, q.x1, s);
      y = mix(q.yb, q.y1, s) - (rolls ? 0 : (d < 90 ? 0.22f * d : 20) * sinf(PI_F * s));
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

void Camera::update(double now, bool out) {
  float dt = (float)(now - last);
  last = now;
  if (!(dt > 0)) return;
  if (dt > 0.1f) dt = 0.1f;                                // first call, clock correction
  quiet = out ? 0 : quiet + dt;
  if (out) pos -= dt / ZOOM_S;
  else if (quiet > STAY_S) pos += dt / ZOOM_S;
  pos = pos < 0 ? 0 : pos > 1 ? 1 : pos;
}

void Director::update(double now) {
  match.retire(now);
  bool out = true;                                         // see the whole pitch
  if (!match.busy()) {
    long long minute = (long long)(now / 60) * 60;
    float left = (float)(minute + 60 - now);
    uint32_t cur[COLUMNS], next[COLUMNS];
    faceAt(minute, cur);
    faceAt(minute + 60, next);
    const size_t n = sizeof cur;
    if (wipe) {
      if (camera.isOut()) {
        const uint32_t blank[COLUMNS] = {0};
        match.plan(blank);
        match.start(now);
        wipe = prepared = false;
      }
    } else if (!memcmp(match.wall, next, n) && left < 45) {
      out = false;                                         // already built for the next minute
    } else if (memcmp(match.wall, cur, n)) {               // boot, tap or clock correction
      if (camera.isOut()) {
        match.plan(cur);
        match.start(now);
        prepared = false;
      }
    } else if (!memcmp(cur, next, n)) {
      out = false;
    } else {
      if (!prepared || memcmp(preparedFor, next, n)) {
        match.plan(next);
        memcpy(preparedFor, next, n);
        prepared = true;
      }
      const float kickOff = match.settleTime() + 0.05f;    // the last ball lands at second 00
      if (left <= kickOff) {
        match.start(now);
        prepared = false;
      }
      out = left <= kickOff + Camera::LEAD_S;
    }
  }
  camera.update(now, out || hold);
}

void Director::rebuild(double) {
  if (!match.busy()) wipe = true;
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
  partied = false;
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
  if (d.match.busy()) { d.camera.update(t, true); return; }
  if (celebrating >= 0) {                     // at normal speed
    d.camera.update(t, true);
    celebrating += (float)dt;
    if (celebrating < PARTY_S) return;
    celebrating = -1;
    pause = 0;
    partied = true;
  }
  const int shown = step > 0 ? TOUR[step - 1] : -1;
  if (shown >= 0 && shown % 100 == 0 && !partied) {   // a full hour: celebrate it once
    celebrating = 0;
    return;
  }
  pause += (float)(dt * SPEED);
  const float show = shown < 0 ? 0.6f : Camera::STAY_S + Camera::ZOOM_S + 2;   // zoom in and look at it
  d.camera.update(t, shown < 0 || pause > show);
  if (pause <= show || !d.camera.isOut()) return;
  partied = false;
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
void drawBall(Canvas& c, int x, int y, uint8_t spin, bool day, bool big) {
  // 9x9: . nothing, o rim, w white, k black patch. Four turns, so a flying ball rolls.
  static const char* const ART[2][9] = {
    {"..ooooo..", ".owwwwwo.", "owwwwwwwo", "owwkkkwwo", "owwkkkwwo", "owwwkwwwo", "owwwwwwwo", ".okwwwko.", "..ooooo.."},
    {"..ooooo..", ".owkkwwo.", "owwwkwwwo", "owwwwwwwo", "okwwwwwko", "okkwwwkko", "owwwwwwwo", ".owwkwwo.", "..ooooo.."}};
  static const char* const BIG[11] = {
    "...ooooo...", "..owwwwwo..", ".owwwwwwwo.", "owwwwwwwwwo", "owwwkkkwwwo", "owwwkkkwwwo",
    "owwwwkwwwwo", "owwwwwwwwwo", ".owkwwwkwo.", "..owwwwwo..", "...ooooo..."};
  if (y + 5 < c.y0 || y - 5 >= c.y0 + c.h) return;
  const uint16_t rim = day ? rgbBE(32, 62, 34) : rgbBE(10, 32, 22);
  const uint16_t white = day ? rgbBE(255, 255, 255) : rgbBE(250, 246, 226), black = rgbBE(35, 38, 48);
  if (big) {                                         // zoomed in
    for (int r = 0; r < 11; r++)
      for (int k = 0; k < 11; k++) {
        char a = BIG[r][k];
        if (a != '.') c.fillRect(x - 5 + k, y - 5 + r, 1, 1, a == 'w' ? white : a == 'o' ? rim : black);
      }
    return;
  }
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

// A goal at the end of the pitch, seen from the side line: the mouth faces the middle.
void goal(Canvas& c, bool right, bool day, const View& v) {
  const uint16_t post = day ? rgbBE(250, 250, 250) : rgbBE(215, 222, 235);
  const uint16_t net = day ? rgbBE(150, 200, 142) : rgbBE(78, 118, 96);
  const int off = v.edgeX(0), y = v.Y(MID_Y) - GOAL_H / 2;    // off = how far it slid out
  if (off <= -GOAL_W - 2) return;
  auto box = [&](int x, int yy, int w, int h, uint16_t col) { c.fillRect(right ? SCR_W - x - off - w : x + off, yy, w, h, col); };
  box(0, y, GOAL_W, GOAL_H, day ? rgbBE(46, 122, 50) : rgbBE(14, 58, 36));
  for (int x = 2; x < GOAL_W - 2; x += 4) box(x, y, 1, GOAL_H, net);
  for (int j = 4; j < GOAL_H; j += 4) box(0, y + j, GOAL_W, 1, net);
  box(0, y - 2, GOAL_W, 2, post);
  box(0, y + GOAL_H, GOAL_W, 2, post);
  box(GOAL_W - 1, y - 2, 3, GOAL_H + 4, post);
}

// Scoreboard on the stand. Lit amber when the alarm is armed.
void scoreboard(Canvas& c, const char* alarm, bool day, const Kit& k) {
  const uint16_t frame = day ? rgbBE(52, 58, 72) : rgbBE(74, 84, 104), glass = rgbBE(12, 14, 20);
  const uint16_t lit = alarm[0] ? rgbBE(255, 190, 40) : rgbBE(140, 146, 158);
  c.fillRect(BOX_X, BOX_Y, BOX_W, BOX_H, frame);
  c.fillRect(BOX_X + 2, BOX_Y + 2, BOX_W - 4, 2, be(k.shirt));
  c.fillRect(BOX_X + 2, BOX_Y + 5, BOX_W - 4, BOX_H - 7, glass);
  const char* s = alarm[0] ? alarm : "OFF";
  c.text(160 - (Canvas::textW("ALARM", 1) - 1) / 2, BOX_Y + 7, "ALARM", lit);
  c.text(160 - (Canvas::textW(s, 2) - 2) / 2, BOX_Y + 17, s, lit, 2);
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
  float y = MID_Y;                                     // the logo drops in, bounces, and leaves
  if (t < 0.5f) y = mix(-60, MID_Y, (t / 0.5f) * (t / 0.5f));
  else if (t < 1.3f) y = MID_Y - 26 * sinf(PI_F * (t - 0.5f) / 0.8f) * (1.3f - t) / 0.8f;
  else if (t > PARTY_S - 0.5f) y = mix(MID_Y, -60, clamp01((t - PARTY_S + 0.5f) / 0.5f));
  drawLogo(c, 160, (int)y, LOGO_L, logo, k);
}
}  // namespace

void drawPlayer(Canvas& c, int index, const Pose& p, const Kit& k, double now) {
  static const Rgb HAIR[PLAYERS] = {{90, 55, 30}, {235, 195, 90}, {30, 25, 25}, {175, 80, 35}};
  static const Rgb SKIN[PLAYERS] = {{245, 195, 155}, {250, 205, 170}, {135, 85, 55}, {225, 170, 125}};
  static const uint8_t NUMBER[PLAYERS] = {7, 10, 9, 11};
  const uint16_t hair = be(HAIR[index]), skin = be(SKIN[index]), ink = rgbBE(15, 15, 25);
  const uint16_t shirt = be(k.shirt), second = be(k.second), shorts = be(k.shorts), socks = be(k.socks);
  const uint16_t sleeve = k.pattern == PAT_SLEEVES ? second : shirt, boot = rgbBE(20, 20, 25);
  int x = (int)lroundf(p.x), y = (int)lroundf(p.y);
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

  bool wave = p.home && !p.running && !p.cheering && p.kick < 0.05f && fmod(now + index * 5.7, 29.0) < 1.6;
  for (int s = -1; s <= 1; s += 2) {                 // arms
    int hx = x + s * 10, hy = y - 14 + s * step * 3;
    if (p.cheering) {
      hx = x + s * 11;
      hy = y - 35;
    } else if (p.kick > 0.05f) {   // out for balance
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

float middle(const uint32_t wall[COLUMNS]) {
  int lo = SCR_W, hi = 0;
  for (int i = 0; i < COLUMNS; i++)
    for (int s = 0; s < SLOTS; s++)
      if (wall[i] >> s & 1) {
        lo = min(lo, COL_X[i] + SX[s]);
        hi = max(hi, COL_X[i] + SX[s]);
      }
  return hi ? (lo + hi) / 2.0f : 160;
}

Pose seen(Pose p, const View& v) {
  p.x = p.home ? v.edgeX(p.x) : v.X(p.x);
  p.y = v.Y(p.y);
  return p;
}

void drawScene(Canvas& c, const Frame& f, const Header& h, const Kit& k, const uint8_t* logo, double now) {
  const bool day = h.sky.day >= 0.5f, party = h.party >= 0, big = f.view.z > 0.6f;
  const View& v = f.view;
  drawScenery(c, h.sky, k, v, now, party, h.news);
  drawLogo(c, v.X(160), v.Y(MID_Y), LOGO_S + (int)lroundf(4 * v.z) * 2, logo, k);
  goal(c, false, day, v);
  goal(c, true, day, v);
  scoreboard(c, h.alarm, day, k);
  if (h.synced && fmod(now, 2.0) < 1.0) {            // colon: two balls, blinking
    drawBall(c, v.X(160), v.Y(ROW0 + 3 * PITCH), 0, day, big);
    drawBall(c, v.X(160), v.Y(ROW0 + 9 * PITCH), 0, day, big);
  }
  for (int i = 0; i < COLUMNS; i++)
    for (int s = 0; s < SLOTS; s++) {
      int dx, y;
      slotPos(s, dx, y);
      if (f.wall[i] >> s & 1) drawBall(c, v.X(COL_X[i] + dx), v.Y(y), 0, day, big);
    }
  int order[PLAYERS] = {0, 1, 2, 3};                 // the nearest player is drawn last
  for (int i = 1; i < PLAYERS; i++)
    for (int j = i; j > 0 && f.pose[order[j]].y < f.pose[order[j - 1]].y; j--) std::swap(order[j], order[j - 1]);
  for (int i : order) {
    Pose p = seen(f.pose[i], v);
    if (p.x < -20 || p.x > SCR_W + 20) continue;     // zoomed in
    if (party && p.home) p.cheering = true;
    float jug = (float)fmod(now + i * 13.0, 52.0);   // somebody with nothing to do juggles a ball
    if (p.home && !party && !p.cheering && jug < 4.2f) {
      float s = (float)fmod(jug, 0.7) / 0.7f;
      p.kick = s < 0.15f ? 1 - s / 0.15f : s > 0.88f ? (s - 0.88f) / 0.12f : 0;
      drawPlayer(c, i, p, k, now);
      drawBall(c, (int)p.x + p.dir * 12, (int)p.y - 9 - (int)(80 * s * (1 - s)), (uint8_t)(now * 8), day);
      continue;
    }
    drawPlayer(c, i, p, k, now);
  }
  for (int i = 0; i < f.flying; i++) drawBall(c, v.X(f.fly[i].x), v.Y(f.fly[i].y), f.fly[i].spin, day);
  if (party) celebration(c, h.party, k, logo);

  const uint16_t ink = day ? rgbBE(15, 40, 80) : rgbBE(200, 210, 232);
  c.text(6, 5, h.date, ink);
  c.fillCircle(310, 9, 3, h.online ? rgbBE(60, 220, 110) : rgbBE(110, 110, 120));
  gear(c, GEAR_X, GEAR_Y, day ? rgbBE(240, 248, 240) : rgbBE(200, 210, 232));
  if (h.status[0]) {
    int w = Canvas::textW(h.status, 1);
    c.fillRect(160 - w / 2 - 4, 222, w + 8, 13, rgbBE(14, 18, 32));
    c.text(160 - w / 2, 225, h.status, rgbBE(255, 220, 120));
  }
}
