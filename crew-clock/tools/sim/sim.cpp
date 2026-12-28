// PC test + renderer for src/crew.cpp. Checks every minute change of a day plus both DST
// switches, then writes screenshots and animation frames to out/.
#include <cstdio>
#include <ctime>
#include <cstdlib>
#include <vector>
#include "Arduino.h"
uint32_t g_millis = 0;
HardwareSerial Serial; EspClass ESP;
#include "../../src/crew.cpp"
#include "../../src/scenery.cpp"
#include "../../src/settings.cpp"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { if (++fails < 20) { printf("FAIL " __VA_ARGS__); printf("\n"); } } } while (0)

static uint16_t fb[SCR_W * SCR_H];
static void save(const char* name, const Pose* p, const Header& h, double anim) {
  static uint16_t strip[SCR_W * STRIP_H];
  for (int y = 0; y < SCR_H; y += STRIP_H) {
    Canvas c; c.attach(strip, 0, y, SCR_W, STRIP_H);
    drawScene(c, p, h, anim);
    for (int i = 0; i < SCR_W * STRIP_H; i++) fb[y * SCR_W + i] = swap16(strip[i]);
  }
  FILE* f = fopen(name, "wb");
  fprintf(f, "P6\n%d %d\n255\n", SCR_W, SCR_H);
  for (uint16_t c : fb) {
    uint8_t rgb[3] = {(uint8_t)((c >> 11) << 3), (uint8_t)(((c >> 5) & 63) << 2), (uint8_t)((c & 31) << 3)};
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
}

// No pixel of a column may leave its own band.
static void checkBounds(int i, const Pose& p, double t) {
  static uint16_t full[SCR_W * SCR_H];
  memset(full, 0, sizeof full);
  Canvas c; c.attach(full, 0, 0, SCR_W, SCR_H);
  drawColumn(c, i, p, t);
  for (int y = 0; y < SCR_H; y++)
    for (int x = 0; x < SCR_W; x++)
      if (full[y * SCR_W + x]) CHECK(abs(x - COL_X[i]) <= COL_HALF, "column %d leaks at x=%d y=%d", i, x, y);
}

// Simulate the director around the minute boundary `b` and verify the wall at second 00.
static float worst = 0;
static int minutesWithThrows = 0;
static void checkMinute(Director& d, long long b, bool bounds) {
  uint8_t before[4], after[4];
  Director::faceAt(b - 60, before);
  Director::faceAt(b, after);
  int threw = 0;
  for (double t = b - 30; t < b + 12; t += 0.05) {
    d.update(t);
    if (d.busy()) {
      threw |= d.team.throws;
      if (d.team.settleTime() > worst) worst = d.team.settleTime();
      CHECK(!d.team.overflowed(), "plan too long at %lld", b);
    }
    for (int i = 0; i < 4; i++) {
      Pose p = d.col[i].pose(t);
      if (bounds) checkBounds(i, p, t);
      if (t < b - 25) CHECK(p.mask == before[i] && !d.col[i].busy(), "not settled before change col %d at %lld+%.2f mask %d want %d busy %d", i, b, t - b, p.mask, before[i], d.col[i].busy());
      if (t >= b + 0.06 && t < b + 1) CHECK(p.mask == after[i], "late at %lld col %d", b, i);
    }
  }
  if (threw) minutesWithThrows++;
  for (int i = 0; i < 4; i++) CHECK(!d.col[i].busy() && d.col[i].mask() == after[i], "not idle col %d", i);
}

int main() {
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
  tzset();
  // a whole day, minute by minute (27 Dec 2026, local midnight = 23:00 UTC the day before)
  const long long day = 1798326000LL;
  {
    Director d;
    for (double t = day - 100; t < day - 30; t += 0.1) d.update(t);
    for (int m = 0; m <= 1440; m++) checkMinute(d, day + m * 60LL, m % 97 == 0 || (m % 60 == 0));
  }
  // daylight saving: 28 Mar 2027 and 25 Oct 2026, both switch at 01:00 UTC
  for (long long sw : {1806195600LL, 1792890000LL}) {
    Director d;
    for (double t = sw - 200; t < sw - 30; t += 0.1) d.update(t);
    checkMinute(d, sw, true);
  }
  // tap: take everything down and build it up again
  {
    Director d;
    double t = day + 36610;                        // 10:10:10
    for (int i = 0; i < 400; i++, t += 0.1) d.update(t);
    d.rebuild(t);
    for (int i = 0; i < 100; i++, t += 0.05) {
      d.update(t);
      for (int k = 0; k < 4; k++) checkBounds(k, d.col[k].pose(t), t);
    }
  }
  // sun: Vejle, 27 Dec 2026: rises about 08:45, sets about 15:45 local time
  CHECK(sunElevation(day + 8 * 3600) < -3 && sunElevation(day + 12 * 3600) > 9, "sun elevation noon");
  for (long long t = day; t < day + 86400; t += 60)
    if ((sunElevation(t) > -0.83f) != (sunElevation(t + 60) > -0.83f))
      printf("sun %s %02lld:%02lld\n", sunElevation(t + 60) > -0.83f ? "up" : "down", (t + 60 - day) / 3600, (t + 60 - day) / 60 % 60);
  printf("longest change: %.1f s, minutes with throws: %d\n", worst, minutesWithThrows);
  CHECK(worst < 28, "a change takes too long");
  // hidden test mode: runs to the end, stays in its columns, can be stopped half way
  {
    Director d;
    Demo demo;
    demo.start(d, day);
    double real = 0;
    bool sawNight = false;
    for (; demo.active() && real < 300; real += 0.05) {
      demo.update(d, 0.05);
      if (!demo.active()) break;
      sawNight |= demo.sky().day == 0;
      for (int k = 0; k < 4; k++) checkBounds(k, d.col[k].pose(demo.clock()), demo.clock());
      CHECK(!d.team.overflowed(), "test tour overflows");
    }
    printf("test tour: %.0f s\n", real);
    CHECK(!demo.active() && sawNight, "test tour did not finish");
    demo.start(d, day);
    for (int i = 0; i < 100; i++) demo.update(d, 0.05);
    demo.stop(d);
    CHECK(!d.busy(), "stop left workers busy");
    uint8_t want[4];
    Director::faceAt(day + 36610, want);
    for (double t = day + 36610; t < day + 36650; t += 0.05) d.update(t);
    for (int k = 0; k < 4; k++) CHECK(d.col[k].mask() == want[k], "real time not restored col %d", k);
  }
  // settings screen: every control works and stays in range
  {
    Settings s;
    for (int i = 0; i < 15; i++) tapSettings(s, 180, 43);
    CHECK(s.brightDay == 1, "day brightness min");
    for (int i = 0; i < 15; i++) tapSettings(s, 295, 73);
    CHECK(s.brightNight == 10, "night brightness max");
    for (int row = 2; row < 6; row++) CHECK(tapSettings(s, 230, 43 + row * 30) == ACT_CHANGED, "row %d", row);
    CHECK(s.dim == DIM_SUN && s.theme == THEME_DAY && s.color == COLOR_VIVID && s.flip == 1, "cycle");
    CHECK(tapSettings(s, 40, 225) == ACT_UPDATE && tapSettings(s, 280, 225) == ACT_DONE, "footer");
    CHECK(isDimmed(Settings(), 23, 1) && !isDimmed(Settings(), 12, 0), "dim by clock");
    s = Settings(); s.brightDay = 200; s.color = 9; s.sanitize();
    CHECK(s.brightDay == 10 && s.color == COLOR_NORMAL, "sanitize");
    uint16_t px[2] = {rgbBE(255, 255, 255), rgbBE(0, 0, 0)};
    colorFilter(px, 2, COLOR_SOFT);
    CHECK(px[1] == 0 && swap16(px[0]) == 0xFFFF, "filter keeps black and white");
  }
  // alarm: page, ringing, weekdays, snooze, one-time
  {
    Settings s;
    CHECK(tapSettings(s, 270, 10) == ACT_ALARM, "alarm button");
    CHECK(hitsAlarmBox(160, 205) && !hitsAlarmBox(40, 205) && !hitsAlarmBox(212, 205) && !hitsAlarmBox(160, 100),
          "alarm container touch area");
    CHECK(tapAlarmSettings(s, 170, 73) == ACT_CHANGED && s.alarmHour == 6 && s.alarmOn, "hour -");
    CHECK(tapAlarmSettings(s, 300, 103) == ACT_CHANGED && s.alarmMin == 1, "minute +");
    auto at = [&](Alarm& a, long long e) { time_t t = (time_t)e; struct tm l; localtime_r(&t, &l); return a.update(s, e, l); };
    const long long sun = day + 6 * 3600 + 60, mon = sun + 86400;   // 27 Dec 2026 is a Sunday
    s.alarmDays = DAYS_WEEK;
    Alarm a;
    at(a, sun);
    CHECK(!a.ringing(), "weekday alarm on a Sunday");
    at(a, mon - 1);
    CHECK(!a.ringing(), "early");
    at(a, mon);
    CHECK(a.ringing(), "did not ring");
    a.snooze(mon + 5);
    at(a, mon + 20);
    CHECK(!a.ringing(), "snooze ignored / refired");
    at(a, mon + 5 + Alarm::SNOOZE_S);
    CHECK(a.ringing(), "no ring after snooze");
    a.stop();
    at(a, mon + 40);
    CHECK(!a.ringing(), "rang again after stop");
    at(a, mon + 86400);
    at(a, mon + 86400 + Alarm::GIVE_UP_S);
    CHECK(!a.ringing(), "never gives up");
    s.alarmDays = DAYS_ONCE;
    CHECK(at(a, mon + 2 * 86400) && a.ringing() && !s.alarmOn, "one-time alarm");
    CHECK(tapRinging(80, 60) == ACT_NONE && tapRinging(80, 200) == ACT_SNOOZE && tapRinging(240, 200) == ACT_STOP, "ring buttons");
  }
  if (fails) { printf("%d checks FAILED\n", fails); return 1; }
  printf("all checks passed\n");

  // screenshots + frames for the 09:59 -> 10:00 change
  Header h;
  h.online = h.synced = true;
  strcpy(h.date, "Sun 27 Dec 2026");
  const long long ten = day + 10 * 3600;
  Director d;
  for (double t = ten - 100; t < ten - 30; t += 0.1) d.update(t);
  int n = 0;
  for (double t = ten - 16; t < ten + 3; t += 1.0 / 20) {
    d.update(t);
    Pose p[4];
    for (int i = 0; i < 4; i++) p[i] = d.col[i].pose(t);
    char f[64];
    snprintf(f, sizeof f, "out/f%04d.ppm", n++);
    save(f, p, h, t);
  }
  // stills: the same clock by night, at dusk and by day
  const char* names[] = {"out/s_night.ppm", "out/s_dusk.ppm", "out/s_day.ppm"};
  const long long at[] = {day + 19 * 3600, day + 16 * 3600, day + 12 * 3600};
  for (int k = 0; k < 3; k++) {
    Director s;
    for (double t = at[k] - 100; t < at[k] + 30; t += 0.1) s.update(t);
    Pose p[4];
    for (int i = 0; i < 4; i++) p[i] = s.col[i].pose(at[k] + 30);
    h.sky = skyAt(at[k]);
    save(names[k], p, h, 1.2);
  }
  {
    static uint16_t full[SCR_W * SCR_H];
    Canvas c; c.attach(full, 0, 0, SCR_W, SCR_H);
    drawSettings(c, Settings(), "v1.4.0  192.168.1.23");
    FILE* f = fopen("out/settings.ppm", "wb");
    fprintf(f, "P6\n%d %d\n255\n", SCR_W, SCR_H);
    for (uint16_t be : full) {
      uint16_t v = swap16(be);
      uint8_t rgb[3] = {(uint8_t)((v >> 11) << 3), (uint8_t)(((v >> 5) & 63) << 2), (uint8_t)((v & 31) << 3)};
      fwrite(rgb, 1, 3, f);
    }
    fclose(f);
  }
  {
    Settings s;
    s.alarmOn = 1;
    static uint16_t full[SCR_W * SCR_H];
    Canvas c; c.attach(full, 0, 0, SCR_W, SCR_H);
    for (int k = 0; k < 2; k++) {
      if (k) drawRinging(c, "07:00", false); else drawAlarmSettings(c, s);
      FILE* f = fopen(k ? "out/ringing.ppm" : "out/alarm.ppm", "wb");
      fprintf(f, "P6\n%d %d\n255\n", SCR_W, SCR_H);
      for (uint16_t be : full) {
        uint16_t v = swap16(be);
        uint8_t rgb[3] = {(uint8_t)((v >> 11) << 3), (uint8_t)(((v >> 5) & 63) << 2), (uint8_t)((v & 31) << 3)};
        fwrite(rgb, 1, 3, f);
      }
      fclose(f);
    }
  }
  // the 09:59 -> 10:00 change by day
  {
    Director s;
    for (double t = ten - 100; t < ten - 30; t += 0.1) s.update(t);
    int m = 0;
    h.sky = skyAt(ten);
    for (double t = ten - 16; t < ten + 3; t += 1.0 / 20) {
      s.update(t);
      Pose p[4];
      for (int i = 0; i < 4; i++) p[i] = s.col[i].pose(t);
      char f[64];
      snprintf(f, sizeof f, "out/d%04d.ppm", m++);
      save(f, p, h, t - ten + 30);
    }
  }
  return 0;
}
