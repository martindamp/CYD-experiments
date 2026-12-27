#include "crew.h"
#include <math.h>
#include <time.h>

namespace {
enum Kind : int8_t { K_WALK, K_CLIMB, K_GRAB, K_PUT };

constexpr float WALK_SPEED = 62, CLIMB_SPEED = 95;   // px/s
constexpr float T_GRAB = 0.30f, T_PUT = 0.35f;
constexpr float HALF_PI_F = 1.5707963f;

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

// Where the bar sits relative to the worker's feet. Flat bars go over the head, upright
// bars are held beside the body on the side of their socket.
Column::Hold holdFor(int s) {
  if (!SEG[s].vert) return {0, -34, 0};
  return {SEG[s].x > 0 ? 12.f : -12.f, -18, HALF_PI_F};
}
float standX(int col, int s) { return COL_X[col] + SEG[s].x - holdFor(s).dx; }
float standFeet(int s) { return SEG[s].y - holdFor(s).dy; }

float ease(float t) { return t <= 0 ? 0 : t >= 1 ? 1 : t * t * (3 - 2 * t); }
float mix(float a, float b, float f) { return a + (b - a) * f; }
}  // namespace

uint8_t digitMask(int d) {
  static const uint8_t M[10] = {63, 6, 91, 79, 102, 109, 125, 7, 127, 111};
  return d < 0 || d > 9 ? 0 : M[d];
}

void Column::init(int index) {
  col = index;
  curX = COL_X[col];
}

void Column::add(int kind, float dur, float x, float f, Hold a, Hold b, int grab, int put) {
  if (count >= MAX_STEPS) return;
  steps[count++] = {dur, curX, curF, x, f, a, b, (int8_t)kind, (int8_t)grab, (int8_t)put};
  curX = x;
  curF = f;
  total += dur;
  if (grab >= 0) settle = total - dur;   // the wall changes when a bar is lifted off...
  if (put >= 0) settle = total;          // ...or when it has been hung up
}

// Climb down, walk over, climb up. `h` = bar carried on the way (nullptr = empty handed),
// h[0] at departure and h[1] on arrival.
void Column::move(float x, float f, const Hold* h) {
  Hold none = {0, -34, 0};
  Hold a = h ? h[0] : none, b = h ? h[1] : none;
  if (fabsf(x - curX) < 0.5f) {
    if (fabsf(f - curF) > 0.5f) add(K_CLIMB, fabsf(f - curF) / CLIMB_SPEED, x, f, a, b);
    else if (h) add(K_WALK, 0.15f, x, f, a, b);
    return;
  }
  if (curF < FLOOR_Y - 0.5f) add(K_CLIMB, (FLOOR_Y - curF) / CLIMB_SPEED, curX, FLOOR_Y, a, a);
  float walk = fabsf(x - curX) / WALK_SPEED;
  add(K_WALK, walk < 0.2f ? 0.2f : walk, x, FLOOR_Y, a, b);
  if (f < FLOOR_Y - 0.5f) add(K_CLIMB, (FLOOR_Y - f) / CLIMB_SPEED, x, f, b, b);
}

void Column::plan(uint8_t from, uint8_t to) {
  count = 0;
  total = settle = 0;
  uint8_t take = from & ~to, give = to & ~from;
  const float cx = COL_X[col];
  const Hold hatch = {0, 6, 0};                 // bar lying in the floor hatch

  // 1) move surplus bars straight to where new ones are needed (shortest moves first)
  while (take && give) {
    int br = -1, bg = -1;
    float best = 1e9f;
    for (int r = 0; r < 7; r++)
      for (int g = 0; g < 7; g++) {
        if (!(take >> r & 1) || !(give >> g & 1)) continue;
        float d = fabsf(standFeet(r) - standFeet(g)) + fabsf(standX(col, r) - standX(col, g));
        if (d < best) { best = d; br = r; bg = g; }
      }
    move(standX(col, br), standFeet(br), nullptr);
    Hold a = holdFor(br), b = holdFor(bg);
    add(K_GRAB, T_GRAB, curX, curF, a, a, br);
    Hold way[2] = {a, b};
    move(standX(col, bg), standFeet(bg), way);
    add(K_PUT, T_PUT, curX, curF, b, b, -1, bg);
    take &= ~(1 << br);
    give &= ~(1 << bg);
  }
  // 2) fetch missing bars from the hatch
  for (int g = 0; g < 7; g++) {
    if (!(give >> g & 1)) continue;
    Hold b = holdFor(g), flat = {0, -34, 0};
    move(cx, FLOOR_Y, nullptr);
    add(K_GRAB, T_GRAB + 0.15f, cx, FLOOR_Y, hatch, flat);
    Hold way[2] = {flat, b};
    move(standX(col, g), standFeet(g), way);
    add(K_PUT, T_PUT, curX, curF, b, b, -1, g);
  }
  // 3) take the rest down and drop them in the hatch
  for (int r = 0; r < 7; r++) {
    if (!(take >> r & 1)) continue;
    Hold a = holdFor(r), flat = {0, -34, 0};
    move(standX(col, r), standFeet(r), nullptr);
    add(K_GRAB, T_GRAB, curX, curF, a, a, r);
    Hold way[2] = {a, flat};
    move(cx, FLOOR_Y, way);
    add(K_PUT, T_GRAB + 0.15f, cx, FLOOR_Y, flat, hatch);
  }
  float done = settle;
  move(cx, FLOOR_Y, nullptr);   // back to the resting spot (does not change the wall)
  settle = done;
}

void Column::begin(uint8_t target, double now) {
  if (busy() || target == wall) return;
  curX = COL_X[col];
  curF = FLOOR_Y;
  goal = target;
  start = now;
  plan(wall, target);
}

float Column::settleTime(uint8_t from, uint8_t to) {
  if (from == to) return 0;
  static Column c;                  // scratch plan; all columns have identical geometry
  c.init(0);
  c.curF = FLOOR_Y;
  c.plan(from, to);
  return c.settle;
}

Pose Column::pose(double now) {
  Pose p = {(float)COL_X[col], FLOOR_Y, 0, 0, 0, false, false, false, wall};
  if (!busy()) return p;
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
    float f = s.kind == K_WALK || s.kind == K_CLIMB ? t / s.dur : ease(t / s.dur);
    p.x = mix(s.x0, s.x1, f);
    p.feet = mix(s.f0, s.f1, f);
    p.climbing = s.kind == K_CLIMB;
    p.walking = s.kind == K_WALK;
    // A step carries a bar if it is a grab/put, or a move between a grab and its put.
    bool carry = s.kind == K_GRAB || s.kind == K_PUT;
    if (!carry) {
      for (int k = i - 1; k >= 0; k--) {
        if (steps[k].kind == K_GRAB) { carry = true; break; }
        if (steps[k].kind == K_PUT) break;
      }
    }
    if (carry) {
      float r = ease(f);
      p.carrying = true;
      p.barX = p.x + mix(s.h0.dx, s.h1.dx, r);
      p.barY = p.feet + mix(s.h0.dy, s.h1.dy, r);
      p.barAngle = mix(s.h0.angle, s.h1.angle, r);
    }
    p.mask = m;
    return p;
  }
  wall = goal;                                  // plan finished
  count = 0;
  p.mask = wall;
  return p;
}

void Director::faceAt(long long epoch, uint8_t out[COLUMNS]) {
  time_t t = (time_t)epoch;
  struct tm l;
  localtime_r(&t, &l);
  out[0] = digitMask(l.tm_hour / 10);
  out[1] = digitMask(l.tm_hour % 10);
  out[2] = digitMask(l.tm_min / 10);
  out[3] = digitMask(l.tm_min % 10);
}

void Director::update(double now) {
  long long minute = (long long)(now / 60) * 60;
  float left = (float)(minute + 60 - now);
  uint8_t cur[COLUMNS], next[COLUMNS];
  faceAt(minute, cur);
  faceAt(minute + 60, next);
  for (int i = 0; i < COLUMNS; i++) {
    Column& c = col[i];
    c.pose(now);                                // retire finished plans
    if (c.busy()) continue;
    // Start early enough that the wall is right at second 00.
    bool early = next[i] != cur[i] && left <= Column::settleTime(cur[i], next[i]);
    if (early) {
      if (c.mask() != next[i]) c.begin(next[i], now);
    } else if (c.mask() != cur[i]) {
      c.begin(cur[i], now);                     // boot, tap or clock correction: catch up
    }
  }
}

void Director::rebuild(double now) {
  for (int i = 0; i < COLUMNS; i++)
    if (!col[i].busy()) col[i].begin(0, now);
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
    if (p.carrying) {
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
  if (p.carrying) {                               // keep the bar inside its column
    float ext = fabsf(cosf(p.barAngle)) * barLen(p.barAngle) / 2 + fabsf(sinf(p.barAngle)) * 5;
    float bx = constrain(p.barX, cx - COL_HALF + ext, cx + COL_HALF - ext);
    litBar(c, bx, p.barY, p.barAngle, daytime);
  }
}

void drawScene(Canvas& c, const Pose pose[COLUMNS], const Header& h, double now) {
  const bool daytime = h.sky.day >= 0.5f;
  drawScenery(c, h.sky, now);
  for (int i = 0; i < COLUMNS; i++) drawColumn(c, i, pose[i], now, daytime);
  if (h.synced) {                                 // colon blinks once per second
    uint16_t col = fmod(now, 2.0) < 1.0 ? (daytime ? rgbBE(255, 165, 0) : rgbBE(245, 205, 120))
                                        : (daytime ? rgbBE(200, 120, 20) : rgbBE(110, 95, 70));
    c.fillCircle(160, 90, 5, col);
    c.fillCircle(160, 132, 5, col);
  }
  const uint16_t ink = daytime ? rgbBE(15, 40, 80) : rgbBE(190, 200, 225);
  c.text(6, 5, h.date, ink);
  c.fillCircle(252, 8, 3, h.online ? rgbBE(60, 220, 110) : rgbBE(110, 110, 120));
  c.rect(264, 1, 52, 15, ink);
  c.text(272, 5, "UPDATE", ink);
  if (h.status[0]) {
    int w = Canvas::textW(h.status, 1);
    c.fillRect(160 - w / 2 - 4, 19, w + 8, 13, rgbBE(14, 18, 32));
    c.text(160 - w / 2, 22, h.status, rgbBE(255, 220, 120));
  }
}
