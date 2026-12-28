// PC test + renderer for src/match.cpp. Checks every minute change of a day plus both DST
// switches, then writes screenshots and animation frames to out/.
#include <cstdio>
#include <ctime>
#include <cstdlib>
#include <vector>
#include "Arduino.h"
uint32_t g_millis = 0;
HardwareSerial Serial; EspClass ESP;
#include "../../src/kit.cpp"
#include "../../src/match.cpp"
#include "../../src/scenery.cpp"
#include "../../src/settings.cpp"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { if (++fails < 20) { printf("FAIL " __VA_ARGS__); printf("\n"); } } } while (0)

static Kit kit;
static const uint8_t* logo = nullptr;

// Draw in strips, like the device does, and save.
template <class F> static void save(const char* name, F draw) {
  static uint16_t strip[SCR_W * STRIP_H], fb[SCR_W * SCR_H];
  for (int y = 0; y < SCR_H; y += STRIP_H) {
    Canvas c; c.attach(strip, 0, y, SCR_W, STRIP_H);
    draw(c);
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
static void scene(const char* name, const Frame& f, const Header& h, double anim) {
  save(name, [&](Canvas& c) { drawScene(c, f, h, kit, logo, anim); });
}

// No pixel of a player may leave the pitch: not off the screen, and not over the scoreboard.
static void checkPlayer(int i, const Pose& p, double t) {
  static uint16_t full[SCR_W * SCR_H];
  memset(full, 0, sizeof full);
  Canvas c; c.attach(full, 0, 0, SCR_W, SCR_H);
  drawPlayer(c, i, p, kit, t);
  for (int y = 0; y < SCR_H; y++)
    for (int x = 0; x < SCR_W; x++)
      if (full[y * SCR_W + x]) CHECK(x > 0 && x < SCR_W - 1 && y > BOX_Y + BOX_H - 5 && y < SCR_H - 1, "player %d leaks at x=%d y=%d", i, x, y);
}

// Nobody teleports, and every ball in the air stays on the screen.
static long frames = 0, crowded = 0;             // how often players stand on top of each other
static void checkMotion(const Frame& a, const Frame& b, double dt) {
  for (int i = 0; i < PLAYERS; i++) {
    double d = hypot(a.pose[i].x - b.pose[i].x, a.pose[i].y - b.pose[i].y);
    CHECK(d <= 135 * dt + 0.5, "player %d jumps %.1f px", i, d);
  }
  frames++;
  for (int i = 0; i < PLAYERS; i++)
    for (int j = 0; j < i; j++)
      if (fabs(b.pose[i].x - b.pose[j].x) < 9 && fabs(b.pose[i].y - b.pose[j].y) < 14) { crowded++; i = PLAYERS; break; }
  for (int i = 0; i < b.flying; i++)
    CHECK(b.fly[i].x > 3 && b.fly[i].x < SCR_W - 4 && b.fly[i].y > 3 && b.fly[i].y < SCR_H - 4, "ball off screen %d,%d", b.fly[i].x, b.fly[i].y);
}

static float worst = 0;
static void checkMinute(Director& d, long long b, bool bounds) {
  uint32_t before[4], after[4];
  Director::faceAt(b - 60, before);
  Director::faceAt(b, after);
  Frame last, f;
  for (double t = b - 30; t < b + 12; t += 0.05) {
    d.update(t);
    if (d.match.busy()) {
      if (d.match.settleTime() > worst) worst = d.match.settleTime();
      CHECK(!d.match.overflow, "plan too long at %lld", b);
    }
    d.frame(t, f);
    if (t > b - 30) checkMotion(last, f, 0.05);
    last = f;
    if (d.match.busy()) CHECK(d.camera.isOut(), "playing while zoomed in at %lld", b);
    if (t > b - 28 && t < b - 12) CHECK(d.camera.isIn(), "not zoomed in at %lld%+.1f", b, t - b);
    if (t > b + 10) CHECK(d.camera.isIn(), "zooms in too late at %lld", b);
    for (int i = 0; i < 4; i++) {
      if (bounds) checkPlayer(i, f.pose[i], t);
      if (t < b - 25) CHECK(f.wall[i] == before[i] && !d.match.busy(), "not settled before change %lld col %d", b, i);
      if (t >= b + 0.06 && t < b + 1) CHECK(f.wall[i] == after[i], "late at %lld col %d", b, i);
    }
  }
  for (int i = 0; i < 4; i++) CHECK(!d.match.busy() && d.match.wall[i] == after[i], "not idle col %d", i);
}

int main(int argc, char** argv) {
  const char what = argc > 1 ? argv[1][0] : 'c';    // c = checks, d / n = day / night film, s = stills
  static uint8_t file[LOGO_BYTES];                 // LOGO=/path/logo.bin draws an uploaded logo
  if (const char* path = getenv("LOGO"))
    if (FILE* f = fopen(path, "rb")) {
      if (fread(file, 1, sizeof file, f) == sizeof file) logo = file;
      fclose(f);
    }
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
  tzset();
  const long long day = 1798326000LL;              // 27 Dec 2026 00:00 local time
  if (what == 'c') {
  // a whole day, minute by minute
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
  // tap: everything falls down and is built up again before the next change
  {
    Director d;
    double t = day + 36610;                        // 10:10:10
    for (int i = 0; i < 200; i++, t += 0.1) d.update(t);
    CHECK(!d.match.busy(), "first build takes over 20 s");
    d.rebuild(t);
    double from = t;
    bool sawBlank = false;
    uint32_t want[4];
    Director::faceAt(day + 36610, want);
    Frame f;
    do {
      t += 0.05;
      d.update(t);
      d.frame(t, f);
      for (int k = 0; k < 4; k++) checkPlayer(k, f.pose[k], t);
      sawBlank |= !(f.wall[0] | f.wall[1] | f.wall[2] | f.wall[3]);
    } while (t < from + 40 && (!sawBlank || memcmp(f.wall, want, sizeof want)));
    printf("tap to rebuild: %.1f s\n", t - from);
    CHECK(sawBlank && t < from + 25, "rebuild");
  }
  CHECK(sunElevation(day + 8 * 3600) < -3 && sunElevation(day + 12 * 3600) > 9, "sun elevation noon");
  printf("longest change: %.1f s, players on top of each other: %.2f %% of the time\n", worst, 100.0 * crowded / frames);
  CHECK(worst < 24, "a change takes too long");
  // hidden test mode: runs to the end, celebrates, can be stopped half way
  {
    Director d;
    Demo demo;
    demo.start(d, day);
    double real = 0;
    bool sawNight = false, sawParty = false;
    Frame f;
    for (; demo.active() && real < 300; real += 0.05) {
      demo.update(d, 0.05);
      if (!demo.active()) break;
      sawNight |= demo.sky().day == 0;
      sawParty |= demo.party() >= 0;
      d.frame(demo.clock(), f);
      for (int k = 0; k < 4; k++) checkPlayer(k, f.pose[k], demo.clock());
      CHECK(!d.match.overflow, "test tour overflows");
    }
    printf("test tour: %.0f s\n", real);
    CHECK(!demo.active() && sawNight && sawParty, "test tour did not finish");
    demo.start(d, day);
    for (int i = 0; i < 100; i++) demo.update(d, 0.05);
    demo.stop(d);
    CHECK(!d.match.busy(), "stop left players busy");
    uint32_t want[4];
    Director::faceAt(day + 36610, want);
    for (double t = day + 36610; t < day + 36650; t += 0.05) d.update(t);
    CHECK(!memcmp(d.match.wall, want, sizeof want), "real time not restored");
  }
  // zoomed in: nothing of the goals or the waiting players on the screen, all balls are
  {
    View v;
    v.z = 1;
    static uint16_t full[SCR_W * SCR_H];
    memset(full, 0, sizeof full);
    Canvas c; c.attach(full, 0, 0, SCR_W, SCR_H);
    for (int i = 0; i < PLAYERS; i++)
      for (int k = 0; k < 400; k++) {
        Pose p;
        p.x = HOME_X[i]; p.y = HOME_Y[i]; p.home = true;
        p.cheering = k & 1; p.kick = (k >> 1 & 1); p.dir = k & 4 ? 1 : -1;
        drawPlayer(c, i, seen(p, v), kit, k * 0.1);
      }
    goal(c, false, true, v);
    goal(c, true, true, v);
    for (uint16_t px : full) CHECK(!px, "player or goal in the close-up");
    for (int s = 0; s < SLOTS; s++) {
      int dx, y;
      slotPos(s, dx, y);
      CHECK(v.X(COL_X[0] + dx) >= 9 && v.X(COL_X[3] + dx) <= SCR_W - 10 && v.Y(y) >= 60 && v.Y(y) < GEAR_Y - 14, "ball %d off", s);
    }
  }
  // team page and kit
  {
    Kit k;
    CHECK(tapSettings(*new Settings, 200, 10) == ACT_TEAM, "team button");
    for (int i = 0; i < PALETTE_N; i++) CHECK(tapTeam(k, 300, 43) == ACT_CHANGED, "shirt >");
    CHECK(k.shirt.r == 213 && k.shirt.g == 20, "palette goes round");
    tapTeam(k, 170, 103);
    CHECK(k.pattern == PATTERNS - 1, "pattern <");
    CHECK(tapTeam(k, 280, 225) == ACT_BACK && tapTeam(k, 40, 225) == ACT_NONE, "team footer");
    char t[32];
    fontText("Vejle Bk", t, sizeof t);
    CHECK(!strcmp(t, "VEJLE BK"), "upper case");
    fontText("S\xc3\xb8nder\xc3\xa5 \xc3\x86", t, sizeof t);
    CHECK(!strcmp(t, "SONDER\x8F \x92"), "Danish letters: %s", t);
    fontText("\xc3", t, sizeof t);                  // cut in the middle of a letter
    Rgb white = {255, 255, 255}, w2 = inkOn(white, white);
    CHECK(w2.r < 60, "white on white");
    // half transparent logo pixel
    uint8_t px[3] = {0xFF, 0xFF, 128};
    uint16_t one = 0;
    Canvas c; c.attach(&one, 0, 0, 1, 1);
    c.image(0, 0, 1, 1, px);
    CHECK(abs((swap16(one) & 31) - 15) <= 1, "alpha");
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
    CHECK(hitsAlarmBox(160, 28) && !hitsAlarmBox(160, 142) && !hitsAlarmBox(100, 8) && !hitsAlarmBox(262, 10) && hitsGear(308, 228) && !hitsGear(296, 184),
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
  return 0;
  }

  Header h;
  h.online = h.synced = true;
  strcpy(h.date, "Sun 27 Dec 2026");
  const long long ten = day + 10 * 3600;
  char name[64];
  if (what != 's') {
    const bool night = what == 'n';                  // 09:59 -> 10:00 with the celebration
    Director d;
    for (double t = ten - 100; t < ten - 30; t += 0.1) d.update(t);
    h.sky = Sky();
    h.sky.day = night ? 0 : 1;
    int n = 0;
    for (double t = ten - 10; t < ten + 10.5; t += 1.0 / 20) {
      d.hold = t >= ten + 0.5 && t - ten - 0.5 < PARTY_S;
      d.update(t);
      Frame f;
      d.frame(t, f);
      h.party = t >= ten + 0.5 && t - ten - 0.5 < PARTY_S ? (float)(t - ten - 0.5) : -1;
      snprintf(name, sizeof name, "out/%c%04d.ppm", night ? 'n' : 'd', n++);
      scene(name, f, h, t - ten + 31.2);
    }
  }
  if (what != 's') return 0;
  auto still = [&](const char* file, long long at, float light, double anim) {
    Director d;
    for (double t = at - 100; t < at + 30; t += 0.1) d.update(t);
    Frame f;
    d.frame(at + 30, f);
    h.sky.day = light;
    scene(file, f, h, anim);
  };
  still("out/s_day.ppm", day + 12 * 3600 + 34 * 60, 1, 15.3);
  strcpy(h.alarm, "07:00");
  still("out/s_dusk.ppm", day + 15 * 3600 + 58 * 60, 0.5f, 40.2);
  still("out/s_night.ppm", day + 20 * 3600 + 46 * 60, 0, 28.6);
  Settings s;
  save("out/settings.ppm", [&](Canvas& c) { drawSettings(c, s, "v1.0.0  192.168.1.23"); });
  save("out/team.ppm", [&](Canvas& c) { drawTeam(c, kit, "http://192.168.1.23", logo, 1); });
  s.alarmOn = 1;
  save("out/alarm.ppm", [&](Canvas& c) { drawAlarmSettings(c, s); });
  save("out/ringing.ppm", [&](Canvas& c) { drawRinging(c, "07:00", false); });
  save("out/kits.ppm", [&](Canvas& c) {              // every pattern, for looking at (not in docs/)
    c.clear(rgbBE(58, 150, 58));
    for (int i = 0; i < PATTERNS * 2; i++) {
      Kit k;
      k.pattern = i % PATTERNS;
      if (i >= PATTERNS) { k.shirt = {255, 205, 30}; k.second = {30, 80, 200}; k.shorts = k.second; }
      Pose p;
      p.x = 30 + (i % PATTERNS) * 60;
      p.y = 80 + i / PATTERNS * 80;
      if (i == 6) p.kick = 1;
      if (i == 7) p.cheering = true;
      if (i == 8) p.running = true;
      drawPlayer(c, i & 3, p, k, 1);
    }
  });
  return 0;
}
