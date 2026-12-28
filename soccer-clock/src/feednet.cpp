#include "feednet.h"
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFiClientSecure.h>
#include "feed_certs.h"

static const char* const API = "https://www.thesportsdb.com/api/v1/json/123/";   // 123 = the free key
constexpr uint32_t EVERY = 60 * 60000UL, MATCH_DAY = 20 * 60000UL, RETRY = 10 * 60000UL, RETRY_EMPTY = 60000UL;

Club club;
static FeedData      data;                     // owned by the task while `busy`
static Ticker        text, board, fresh;
static volatile bool busy = false, done = false, succeeded = false;
static bool          restart = true;
static uint32_t      nextAt = 0;
static Club          job;                      // copy the task works with

bool feedBusy() { return busy; }
const Ticker& feedBoard() { return board; }
const Ticker& feedText() { return text; }

void clubLoad(bool nameIsDefault, const char* name) {
  Preferences p;
  p.begin("soccer", true);
  if (p.getBytesLength("club") == sizeof club) {
    p.getBytes("club", &club, sizeof club);
  } else if (!nameIsDefault) {                 // from before there was a club to choose
    club.team = club.league = 0;
    memset(club.search, 0, sizeof club.search);
    strlcpy(club.search, name, sizeof club.search);
  }
  p.end();
  club.sanitize();
}

void clubSave() {
  Preferences p;
  p.begin("soccer", false);
  p.putBytes("club", &club, sizeof club);
  p.end();
}

bool fetchUrl(const String& url, Sink* sink, Print* raw, size_t limit) {
  WiFiClientSecure sc;
  sc.setCACert(FEED_ROOT_CAS);
  sc.setHandshakeTimeout(15);
  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(8000);
  http.useHTTP10(true);                        // no chunks in the stream
  http.setUserAgent("Mozilla/5.0 (compatible; CYD-Soccer-Clock)");
  if (!http.begin(sc, url)) return false;
  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    Serial.printf("[feed] %d %.60s\n", code, url.c_str());
    http.end();
    return false;
  }
  int size = http.getSize();
  size_t got = 0;
  uint8_t buf[256];
  uint32_t quiet = millis();
  WiFiClient* s = http.getStreamPtr();
  while (got < limit && (size < 0 || got < (size_t)size) && millis() - quiet < 8000) {
    int n = s->available();
    if (n <= 0) {
      if (!s->connected()) break;
      delay(5);
      continue;
    }
    n = s->read(buf, min(n, (int)sizeof buf));
    if (n <= 0) continue;
    quiet = millis();
    got += n;
    if (raw) raw->write(buf, n);
    if (sink) for (int i = 0; i < n; i++) sink->feed((char)buf[i]);
  }
  http.end();
  return got > 0 && (size < 0 || got == (size_t)size);
}

static String encoded(const char* s) {
  String out;
  for (; *s; s++) {
    if (isalnum((uint8_t)*s) && (uint8_t)*s < 0x80) { out += *s; continue; }
    char h[4];
    snprintf(h, sizeof h, "%%%02X", (uint8_t)*s);
    out += h;
  }
  return out;
}

// One call to TheSportsDB. The free key allows 30 requests a minute for everybody on this internet
// connection; when that is used up (429) it wants a pause of about 35 seconds.
static bool ask(const String& call, Sink* sink) {
  delay(1500);
  if (fetchUrl(String(API) + call, sink)) return true;
  delay(37000);
  return fetchUrl(String(API) + call, sink);
}

static bool fetchMatches(long long now) {
  String id = String((unsigned long)job.team), league = String((unsigned long)job.league);
  MatchReader last(job.team, now), next(job.team, now);
  if (!ask("eventslast.php?id=" + id, &last)) return false;
  if (!ask("eventsnext.php?id=" + id, &next)) return false;
  data.next = next.coming;
  // "eventslast" only knows home matches; the last away match is found through its round
  MatchInfo newest = last.best;
  const MatchInfo& ref = next.coming.league == job.league ? next.coming : last.best;
  int round = roundToCheck(last.best, next.coming, job.league);
  bool ok = true;
  if (round) {
    MatchReader r(job.team, now);
    ok = ask(String("eventsround.php?id=") + league + "&r=" + round + "&s=" + encoded(ref.season), &r);
    if (r.best.when > newest.when) newest = r.best;
  }
  if (newest.when && ok) data.last = newest;   // not sure it is the last one? then say nothing new
  if ((job.show & SHOW_TABLE) && ref.season[0]) {
    TableReader t;
    if (ask(String("lookuptable.php?l=") + league + "&s=" + encoded(ref.season), &t)) {
      data.rows = t.rows;
      for (int i = 0; i < t.rows; i++) data.table[i] = t.row[i];
    } else {
      ok = false;
    }
  }
  return ok;
}

static bool fetchNews(long long now) {
  NewsReader r(now);
  String lang = String(job.market).substring(0, 2), country = String(job.market).substring(3);
  if (!fetchUrl("https://www.bing.com/news/search?format=rss&q=%22" + encoded(job.search) + "%22&setlang=" + lang +
                "&cc=" + country, &r)) return false;
  data.headlines = r.count;
  for (int i = 0; i < r.count; i++) data.news[i] = r.news[i];
  return true;
}

static void task(void*) {
  long long now = time(nullptr);
  bool ok = true;
  if (job.team && (job.show & (SHOW_MATCHES | SHOW_TABLE))) ok &= fetchMatches(now);
  if (job.search[0] && (job.show & SHOW_NEWS)) ok &= fetchNews(now);
  buildTicker(data, job, now, fresh);
  Serial.printf("[feed] %s, %d items, heap %u (lowest %u), stack left %u\n", ok ? "ok" : "incomplete", fresh.count,
                (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(), (unsigned)uxTaskGetStackHighWaterMark(nullptr));
  succeeded = ok;
  done = true;
  vTaskDelete(nullptr);
}

void feedRestart() { restart = true; text.count = board.count = 0; }

void feedLoop(bool ready) {
  if (busy && done) {
    done = busy = false;
    if (!restart) {                            // else: this was still about the old club
      text = fresh;
      board = fresh;
      board.toFont();
      long long now = time(nullptr), k = data.next.when;
      bool matchDay = k && now > k + 100 * 60 && now < k + 6 * 3600;
      nextAt = millis() + (!succeeded ? (board.count ? RETRY : RETRY_EMPTY) : matchDay ? MATCH_DAY : EVERY);
    }
  }
  if (busy || !ready || (!restart && (int32_t)(millis() - nextAt) < 0)) return;
  if (restart) data = FeedData();
  restart = false;
  job = club;
  done = false;
  busy = true;
  if (xTaskCreatePinnedToCore(task, "feed", 12288, nullptr, 1, nullptr, 0) != pdPASS) {
    busy = false;
    nextAt = millis() + RETRY;
  }
}
