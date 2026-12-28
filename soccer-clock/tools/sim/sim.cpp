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
#include "../../src/feed.cpp"
#include "../../src/match.cpp"
#include "../../src/scenery.cpp"
#include "../../src/settings.cpp"
#include "../../src/wifipage.cpp"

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
  // zoomed in: every time has the same margin on both sides
  for (int m = 0; m < 1440; m++) {
    const int digit[COLUMNS] = {m / 600, m / 60 % 10, m % 60 / 10, m % 10};
    uint32_t w[COLUMNS];
    for (int i = 0; i < COLUMNS; i++) w[i] = digitBalls(digit[i]);
    View v;
    v.z = 1;
    v.mid = middle(w);
    int lo = SCR_W, hi = 0;
    for (int i = 0; i < COLUMNS; i++)
      for (int s = 0; s < SLOTS; s++)
        if (w[i] >> s & 1) {
          int dx, y;
          slotPos(s, dx, y);
          lo = min(lo, v.X(COL_X[i] + dx));
          hi = max(hi, v.X(COL_X[i] + dx));
        }
    CHECK(lo >= 9 && abs(lo - (SCR_W - hi)) <= 1, "%02d:%02d margins %d %d", m / 60, m % 60, lo, SCR_W - hi);
  }
  // club news: parsing, picking the right match, text
  {
    const long long now = isoTime("2026-12-28T09:00:00");
    CHECK(now == 1798448400LL && rssTime("Fri, 25 Dec 2026 11:56:00 GMT") == isoTime("2026-12-25T11:56:00"), "times");
    auto pump = [](Sink& s, const char* t) { while (*t) s.feed(*t++); };
    const uint32_t LIV = 133602;
    MatchReader home(LIV, now), next(LIV, now), round(LIV, now);
    pump(home, R"({"results":[{"idEvent":"1","strSeason":"2026-2027","idLeague":"4328","strDescriptionEN":"a \"quoted\" } { , text: that is much longer than the buffer for a value can ever hold","strHomeTeam":"Liverpool","strAwayTeam":"Tottenham Hotspur","intHomeScore":"2","intRound":"16","intAwayScore":"1","dateEvent":"2026-12-19","strTimestamp":"2026-12-19T17:30:00","idHomeTeam":"133602","idAwayTeam":"133616","strThumb":null}]})");
    CHECK(home.best.when && home.best.homeGoals == 2 && home.best.round == 16 && !strcmp(home.best.away, "Tottenham Hotspur"), "last home match");
    pump(next, R"({"events":[{"strSeason":"2026-2027","idLeague":"4328","strHomeTeam":"Aston Villa","strAwayTeam":"Liverpool","intHomeScore":null,"intAwayScore":null,"intRound":18,"dateEvent":"2026-12-30","strTimestamp":"2026-12-30T20:15:00","idHomeTeam":"133601","idAwayTeam":"133602"}]})");
    CHECK(next.coming.when && !next.best.when && next.coming.homeGoals == -1 && next.coming.round == 18, "next match");
    CHECK(roundToCheck(home.best, next.coming, 4328) == 17, "round of the last away match");
    MatchInfo same = home.best, old = home.best;
    same.round = 17; strcpy(old.season, "2025-2026"); old.round = 17;
    CHECK(roundToCheck(same, next.coming, 4328) == 0 && roundToCheck(old, next.coming, 4328) == 17 &&
          roundToCheck(home.best, MatchInfo(), 4328) == 17 && roundToCheck(MatchInfo(), MatchInfo(), 4328) == 0, "round rules");
    pump(round, R"({"events":[{"idLeague":"4328","strHomeTeam":"Fulham","strAwayTeam":"Brighton","intHomeScore":"0","intAwayScore":"4","intRound":"17","strTimestamp":"2026-12-26T15:00:00","idHomeTeam":"1","idAwayTeam":"2"},{"idLeague":"4328","strHomeTeam":"Hull City","strAwayTeam":"Liverpool","intHomeScore":"1","intAwayScore":"1","intRound":"17","strTimestamp":"2026-12-26T15:00:00","idHomeTeam":"3","idAwayTeam":"133602"}]})");
    CHECK(round.best.when > home.best.when && !strcmp(round.best.home, "Hull City"), "away match wins");
    MatchReader during(LIV, isoTime("2026-12-26T15:30:00"));
    pump(during, R"([{"strHomeTeam":"Hull City","strAwayTeam":"Liverpool","intHomeScore":"1","intAwayScore":"0","strTimestamp":"2026-12-26T15:00:00","idHomeTeam":"3","idAwayTeam":"133602"}])");
    CHECK(!during.best.when, "a match being played is not a result");
    TableReader table;
    pump(table, R"({"table":[{"intRank":"1","strTeam":"Hvidovre","intPoints":"37"},{"intRank":"2","strTeam":"Br\u00f8ndby","intPoints":"34"}]})");
    CHECK(table.rows == 2 && table.row[1].points == 34 && !strcmp(table.row[1].team, "Br\xc3\xb8ndby"), "table");
    NewsReader news(now);
    pump(news, "<rss><channel><title>Search</title><pubDate>Mon, 28 Dec 2026 08:00:00 GMT</pubDate><item><title>&quot;H&#229;rd&quot; periode &amp; mere</title><link>x</link><pubDate>Fri, 25 Dec 2026 11:56:00 GMT</pubDate></item>"
               "<item><title>Too old</title><pubDate>Thu, 18 Dec 2025 10:00:00 GMT</pubDate></item><item><title><![CDATA[Newest \xe2\x80\x93 one]]></title><pubDate>Mon, 28 Dec 2026 07:00:00 GMT</pubDate></item>"
               "<item><title>Newest \xe2\x80\x93 one</title><pubDate>Mon, 28 Dec 2026 06:00:00 GMT</pubDate></item></channel></rss>");
    CHECK(news.count == 2 && !strcmp(news.news[0].text, "Newest \xe2\x80\x93 one") && !strcmp(news.news[1].text, "\"H\xc3\xa5rd\" periode & mere"), "headlines %d '%s'", news.count, news.news[1].text);
    NewsReader many(now);
    for (int i = 0; i < 20; i++) {
      char t[400];
      snprintf(t, sizeof t, "<item><title>%d %0200d</title><pubDate>Sun, %02d Dec 2026 11:56:00 GMT</pubDate></item>", i, 0, 1 + i * 7 % 20);
      pump(many, t);
    }
    CHECK(many.count == FeedData::NEWS && strstr(many.news[0].text, "..."), "many long headlines");
    for (int i = 1; i < many.count; i++) CHECK(many.news[i].when < many.news[i - 1].when, "news order");
    FeedData d;
    d.last = round.best; d.next = next.coming; d.rows = 2; d.table[0] = table.row[0]; d.table[1] = table.row[1];
    d.headlines = 2; d.news[0] = news.news[0]; d.news[1] = news.news[1];
    Ticker t;
    Club club;
    buildTicker(d, club, now, t);
    CHECK(t.count == 5 && !strcmp(t.item[0].text, "Hull City 1-1 Liverpool (26 Dec)") && !strcmp(t.item[1].text, "Aston Villa - Liverpool, Wed 30 Dec 21:15") &&
          !strcmp(t.item[2].text, "1. Hvidovre 37  2. Br\xc3\xb8ndby 34"), "ticker: %s | %s | %s", t.item[0].text, t.item[1].text, t.item[2].text);
    t.toFont();
    CHECK(!strcmp(t.item[3].text, "NEWEST - ONE"), "font text %s", t.item[3].text);
    club.show = SHOW_NEWS;
    buildTicker(d, club, now, t);
    CHECK(t.count == 2, "news only");
    buildTicker(FeedData(), Club(), now, t);
    CHECK(t.count == 0, "nothing known");
    srand(1);                                        // garbage must not crash the readers
    for (int k = 0; k < 300000; k++) {
      static const char JUNK[] = "{}[]\":,\\u<>&;#x/item title0\xc3\xe2";
      char c = JUNK[rand() % (sizeof JUNK - 1)];
      home.feed(c); table.feed(c); many.feed(c);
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
    CHECK(!strcmp(t, "S\x9DNDER\x8F \x92"), "Danish letters: %s", t);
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
  // Wi-Fi page: worked only through the drawn buttons, found by their colour while held
  {
    CHECK(tapSettings(*new Settings, 140, 10) == ACT_WIFI, "wifi button");
    static uint16_t px[SCR_W * SCR_H];
    Canvas c; c.attach(px, 0, 0, SCR_W, SCR_H);
    WifiPage w;
    auto tap = [&](int x, int y) { w.press(x, y); w.press(x, y); return w.release(); };
    const WifiNet nets[] = {{"Weak", -85, WIFI_PASSWORD}, {"Home", -70, WIFI_PASSWORD}, {"", -20, WIFI_PASSWORD},
                            {"Home", -50, WIFI_PASSWORD}, {"Cafe", -60, WIFI_FREE}, {"Work", -65, WIFI_COMPANY},
                            {"n5", -86, WIFI_FREE}, {"n6", -87, WIFI_FREE}};
    w.open("Old");
    CHECK(tap(100, 40) == WifiPage::NOTHING, "tap while searching");
    w.found(nets, 8);
    CHECK(tap(290, 220) == WifiPage::NOTHING && tap(100, 40) == WifiPage::JOIN && !strcmp(w.ssid(), "n6"), "second page, open network");
    w.joined(false, "x");
    w.found(nets, 8);
    CHECK(tap(100, 40 + 2 * 33) == WifiPage::NOTHING, "company network");
    CHECK(tap(100, 40) == WifiPage::NOTHING && !strcmp(w.ssid(), "Home"), "strongest first");
    CHECK(tap(280, 220) == WifiPage::NOTHING, "empty password accepted");
    // every character can be typed: sweep all keys in all four layers
    bool can[128] = {false};
    for (int layer = 0; layer < 4; layer++) {
      for (int y = 60; y < 235; y += 12)
        for (int x = 4; x < SCR_W; x += 8) {
          if (y > 200 && !(x > 60 && x < 150)) continue;               // only the space bar
          if (y > 164 && y < 204 && (x < 48 || x >= 272)) continue;    // shift, delete
          if (layer == 1) { while (w.pass()[0]) tap(300, 180); }
          size_t n = strlen(w.pass());
          if (n > 60) { while (w.pass()[0]) tap(300, 180); n = 0; }
          if (layer == 1) { tap(20, 180); }
          tap(x, y);
          if (strlen(w.pass()) == n + 1) can[(int)w.pass()[n]] = true;
          else if (layer == 1) { tap(20, 180); tap(20, 180); }
        }
      while (w.pass()[0]) tap(300, 180);
      if (layer == 1) { tap(20, 180); tap(20, 180); }                  // capitals stay on
      if (layer == 2) tap(20, 220);                                    // signs
    }
    for (int ch = 32; ch < 127; ch++) CHECK(can[ch], "cannot type %c", ch);
    for (int i = 0; i < 80; i++) tap(100, 220);
    CHECK(strlen(w.pass()) == 63, "length %d", (int)strlen(w.pass()));
    w.press(100, 220); w.press(300, 70);                               // one stray reading
    while (strlen(w.pass()) > 62) tap(300, 180);
    CHECK(tap(280, 220) == WifiPage::JOIN && w.busy() && tap(280, 220) == WifiPage::NOTHING, "join");
    w.joined(false, "Wrong password?");
    CHECK(!w.busy() && strlen(w.pass()) == 62, "password kept after a mistake");
    tap(280, 220);
    w.joined(true, "http://1.2.3.4");
    CHECK(!w.pass()[0] && tap(160, 210) == WifiPage::CLOSE, "done");
    w.open("Home");                                                    // hidden network
    tap(180, 225); tap(16, 110); tap(280, 220);
    CHECK(!strcmp(w.ssid(), "q") && tap(280, 220) == WifiPage::JOIN, "hidden network %s", w.ssid());
    w.draw(c);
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
  static Ticker boards;                            // examples, so the pictures do not name a real club's news
  boards.add("RESULT", "Rovers 1-1 United (26 Dec)");
  boards.add("NEXT", "United - Athletic, Wed 30 Dec 21:15");
  boards.add("NEWS", "Coach happy with the autumn");
  boards.toFont();
  h.news = &boards;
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
  WifiPage w;
  const WifiNet nets[] = {{"Home network", -48, WIFI_PASSWORD}, {"Caf\u00e9 Guest", -60, WIFI_FREE}, {"Upstairs_2.4GHz", -64, WIFI_PASSWORD},
                          {"A very long network name, 32 let", -72, WIFI_PASSWORD}, {"Neighbour", -83, WIFI_PASSWORD}, {"Printer", -88, WIFI_FREE}};
  w.open("Home network");
  w.found(nets, 6);
  save("out/wifi.ppm", [&](Canvas& c) { w.draw(c); });
  auto tap = [&](int x, int y) { w.press(x, y); w.release(); };
  tap(100, 40);
  for (int x : {16, 80, 112, 144, 208, 240}) tap(x, 110);
  w.press(144, 150);
  save("out/wifi-password.ppm", [&](Canvas& c) { w.draw(c); });
  w.release(); w.joined(false, "Wrong password? Check it and try again");
  save("out/wifi-wrong.ppm", [&](Canvas& c) { w.draw(c); });
  w.joined(true, "http://192.168.1.23");
  save("out/wifi-done.ppm", [&](Canvas& c) { w.draw(c); });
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
