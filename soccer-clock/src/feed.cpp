#include "feed.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "kit.h"

namespace {
constexpr long long MATCH_S = 105 * 60;        // before that a score is not final
constexpr long long NEWS_AGE_S = 30 * 86400LL;

// Append a code point as UTF-8 if there is room for all of it.
bool putUtf8(char* out, int& n, int size, uint32_t c) {
  char b[4];
  int len = 0;
  if (c < 0x80) b[len++] = (char)c;
  else if (c < 0x800) { b[len++] = (char)(0xC0 | c >> 6); b[len++] = (char)(0x80 | (c & 63)); }
  else if (c < 0x10000) {
    b[len++] = (char)(0xE0 | c >> 12); b[len++] = (char)(0x80 | (c >> 6 & 63)); b[len++] = (char)(0x80 | (c & 63));
  } else {
    b[len++] = (char)(0xF0 | c >> 18); b[len++] = (char)(0x80 | (c >> 12 & 63));
    b[len++] = (char)(0x80 | (c >> 6 & 63)); b[len++] = (char)(0x80 | (c & 63));
  }
  if (n + len >= size) return false;
  memcpy(out + n, b, len);
  n += len;
  out[n] = 0;
  return true;
}

// Copy, cutting between two letters.
void copyText(char* out, size_t size, const char* in) {
  size_t n = strlen(in);
  if (n >= size) {
    n = size - 1;
    while (n && ((uint8_t)in[n] & 0xC0) == 0x80) n--;
  }
  memcpy(out, in, n);
  out[n] = 0;
}

long long toEpoch(int y, int mo, int d, int h, int mi, int s) {   // days from civil
  if (mo < 1 || mo > 12 || d < 1 || d > 31) return 0;
  y -= mo <= 2;
  long long era = y / 400;
  int yoe = (int)(y - era * 400), doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  long long days = era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
  return days * 86400 + h * 3600 + mi * 60 + s;
}
}  // namespace

void Club::sanitize() {
  search[sizeof search - 1] = 0;
  bool ok = market[2] == '-' && !market[5];
  for (int i : {0, 1, 3, 4}) ok = ok && ((market[i] | 32) >= 'a' && (market[i] | 32) <= 'z');
  if (!ok) strcpy(market, "en-GB");
  show &= SHOW_ALL;
}

long long isoTime(const char* s) {
  int y, mo, d, h = 12, mi = 0, sec = 0;
  if (sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2d", &y, &mo, &d, &h, &mi, &sec) < 3) return 0;
  return toEpoch(y, mo, d, h, mi, sec);
}

long long rssTime(const char* s) {
  static const char MONTHS[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char mon[4] = "";
  int d, y, h = 0, mi = 0, sec = 0;
  const char* p = strchr(s, ',');
  if (sscanf(p ? p + 1 : s, " %2d %3s %4d %2d:%2d:%2d", &d, mon, &y, &h, &mi, &sec) < 3) return 0;
  const char* m = strlen(mon) == 3 ? strstr(MONTHS, mon) : nullptr;
  return m ? toEpoch(y, (int)(m - MONTHS) / 3 + 1, d, h, mi, sec) : 0;
}

int roundToCheck(const MatchInfo& lastHome, const MatchInfo& next, uint32_t league) {
  int home = lastHome.when && lastHome.league == league ? lastHome.round : 0;
  if (next.when && next.league == league) {
    if (home && strcmp(lastHome.season, next.season)) home = 0;      // that was last season
    int r = next.round - 1;
    return r >= 1 && r != home ? r : 0;
  }
  return home ? home + 1 : 0;
}

// ---------------------------------------------------------------- JSON
void FlatJson::put(uint32_t c) {
  if (!full && !putUtf8(text, n, sizeof text, c)) full = true;   // keep the start of long texts
}

void FlatJson::feed(char c) {
  if (inString) {
    if (hex) {
      code = code << 4 | (uint32_t)(c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
      if (--hex == 0) {
        if (code >= 0xD800 && code < 0xDC00) high = code;
        else if (code >= 0xDC00 && code < 0xE000) { if (high) put(0x10000 + ((high - 0xD800) << 10) + code - 0xDC00); high = 0; }
        else put(code);
      }
      return;
    }
    if (escape) {
      escape = false;
      if (c == 'u') { hex = 4; code = 0; }
      else put(c == 'n' || c == 'r' || c == 't' ? ' ' : (uint8_t)c);
      return;
    }
    if (c == '\\') { escape = true; return; }
    if (c != '"') {                              // raw UTF-8 bytes go through as they are
      if (!full && n < (int)sizeof text - 4) { text[n++] = c; text[n] = 0; }
      else if (((uint8_t)c & 0xC0) == 0x80 && !full && n < (int)sizeof text - 1) { text[n++] = c; text[n] = 0; }
      else full = true;
      return;
    }
    inString = false;
    if (isValue) { field(key, text); isValue = false; key[0] = 0; }
    else copyText(key, sizeof key, text);
    n = 0;
    text[0] = 0;
    return;
  }
  auto bare = [this] {                           // number, true, null
    if (isValue && n) field(key, strcmp(text, "null") ? text : "");
    isValue = false;
    n = 0;
    text[0] = 0;
  };
  if (c == '"') { inString = true; full = false; n = 0; text[0] = 0; }
  else if (c == ':') isValue = true;
  else if (c == ',') bare();
  else if (c == '{' || c == '[') { isValue = false; n = 0; }
  else if (c == '}') { bare(); endObject(); }
  else if (isValue && (uint8_t)c > ' ' && c != ']' && n < 20) { text[n++] = c; text[n] = 0; }
}

void MatchReader::field(const char* k, const char* v) {
  if (!strcmp(k, "idHomeTeam")) m.homeId = strtoul(v, nullptr, 10);
  else if (!strcmp(k, "idAwayTeam")) m.awayId = strtoul(v, nullptr, 10);
  else if (!strcmp(k, "idLeague")) m.league = strtoul(v, nullptr, 10);
  else if (!strcmp(k, "strHomeTeam")) copyText(m.home, sizeof m.home, v);
  else if (!strcmp(k, "strAwayTeam")) copyText(m.away, sizeof m.away, v);
  else if (!strcmp(k, "strSeason")) copyText(m.season, sizeof m.season, v);
  else if (!strcmp(k, "intHomeScore")) m.homeGoals = *v ? atoi(v) : -1;
  else if (!strcmp(k, "intAwayScore")) m.awayGoals = *v ? atoi(v) : -1;
  else if (!strcmp(k, "intRound")) m.round = atoi(v);
  else if (!strcmp(k, "strTimestamp") && *v) m.when = isoTime(v);
  else if (!strcmp(k, "dateEvent") && !m.when) m.when = isoTime(v);
}

void MatchReader::endObject() {
  if (m.when && (m.homeId == team || m.awayId == team)) {
    bool over = m.homeGoals >= 0 && m.awayGoals >= 0 && now >= m.when + MATCH_S;
    if (over && m.when > best.when) best = m;
    if (!over && m.when > now - MATCH_S && (!coming.when || m.when < coming.when)) coming = m;
  }
  m = MatchInfo();
}

void TableReader::field(const char* k, const char* v) {
  if (!strcmp(k, "strTeam")) copyText(r.team, sizeof r.team, v);
  else if (!strcmp(k, "intRank")) r.rank = atoi(v);
  else if (!strcmp(k, "intPoints")) r.points = atoi(v);
}
void TableReader::endObject() {
  if (r.rank && r.team[0] && rows < FeedData::ROWS) row[rows++] = r;
  r = TableRow();
}

// ---------------------------------------------------------------- RSS
void NewsReader::put(uint32_t c) {
  if (c < ' ') c = ' ';
  if (c == ' ' && (!n || text[n - 1] == ' ')) return;
  putUtf8(text, n, sizeof text, c);
}

void NewsReader::endTag() {
  if (!strcmp(tag, "item")) { inItem = true; item = Headline(); }
  else if (inItem && !strcmp(tag, "/title")) {
    if (strlen(text) < sizeof item.text) strcpy(item.text, text);
    else { copyText(item.text, sizeof item.text - 3, text); strcat(item.text, "..."); }
  }
  else if (inItem && !strcmp(tag, "/pubDate")) item.when = rssTime(text);
  else if (inItem && !strcmp(tag, "/item")) {
    inItem = false;
    bool known = false;
    for (int i = 0; i < count; i++) known |= !strcmp(news[i].text, item.text);
    if (item.text[0] && !known && item.when > now - NEWS_AGE_S && item.when < now + 86400) {
      int i = count < FeedData::NEWS ? count++ : FeedData::NEWS - 1;
      if (i == FeedData::NEWS - 1 && news[i].when >= item.when) return;
      for (; i > 0 && news[i - 1].when < item.when; i--) news[i] = news[i - 1];
      news[i] = item;
    }
  }
}

void NewsReader::feed(char c) {
  if (inTag) {
    if (c == '>') {
      inTag = false;
      if (!strncmp(tag, "![CDATA[", 8)) {        // <![CDATA[text]]>: the text came along as a tag
        return;
      }
      endTag();
      n = 0;
      text[0] = 0;
    } else if (!strncmp(tag, "![CDATA[", 8)) {
      if (c != ']') { if (n < (int)sizeof text - 1) { text[n++] = c; text[n] = 0; } }
    } else if (c == ' ' || c == '\n') {
      tagDone = true;
    } else if (!tagDone && tagLen < (int)sizeof tag - 1) {
      tag[tagLen++] = c;
      tag[tagLen] = 0;
    }
    return;
  }
  if (c == '<') { inTag = true; tagDone = false; tagLen = 0; tag[0] = 0; entityLen = -1; return; }
  if (entityLen >= 0) {
    if (c == ';') {
      const char* e = entity;
      if (e[0] == '#') put(strtoul(e + (e[1] == 'x' ? 2 : 1), nullptr, e[1] == 'x' ? 16 : 10));
      else if (!strcmp(e, "amp")) put('&');
      else if (!strcmp(e, "quot")) put('"');
      else if (!strcmp(e, "apos")) put('\'');
      else if (!strcmp(e, "lt")) put('<');
      else if (!strcmp(e, "gt")) put('>');
      entityLen = -1;
    } else if (entityLen < (int)sizeof entity - 1) {
      entity[entityLen++] = c;
      entity[entityLen] = 0;
    } else {
      entityLen = -1;
    }
    return;
  }
  if (c == '&') { entityLen = 0; entity[0] = 0; return; }
  if ((uint8_t)c < 0x80) put((uint8_t)c);
  else if (n < (int)sizeof text - 1) { text[n++] = c; text[n] = 0; }
}

// ---------------------------------------------------------------- the text on the boards
void Ticker::add(const char* label, const char* t) {
  if (count >= MAX || !t[0]) return;
  item[count].label = label;
  copyText(item[count++].text, sizeof item[0].text, t);
}

void Ticker::toFont() {
  char t[sizeof item[0].text];
  for (int i = 0; i < count; i++) {
    fontText(item[i].text, t, sizeof t);
    memcpy(item[i].text, t, sizeof t);
  }
}

void buildTicker(const FeedData& d, const Club& club, long long now, Ticker& out) {
  char t[200], when[24];
  auto stamp = [&](long long at, const char* format) {
    time_t e = (time_t)at;
    struct tm l;
    localtime_r(&e, &l);
    strftime(when, sizeof when, format, &l);
  };
  out.count = 0;
  if (club.show & SHOW_MATCHES) {
    if (d.last.when) {
      stamp(d.last.when, "%d %b");
      snprintf(t, sizeof t, "%s %d-%d %s (%s)", d.last.home, d.last.homeGoals, d.last.awayGoals, d.last.away, when);
      out.add("RESULT", t);
    }
    if (d.next.when > now - MATCH_S) {
      stamp(d.next.when, "%a %d %b %H:%M");
      snprintf(t, sizeof t, "%s - %s, %s", d.next.home, d.next.away, when);
      out.add("NEXT", t);
    }
  }
  if ((club.show & SHOW_TABLE) && d.rows) {
    int n = 0;
    t[0] = 0;
    for (int i = 0; i < d.rows; i++) {
      int k = snprintf(t + n, sizeof t - n, "%s%d. %s %d", i ? "  " : "", d.table[i].rank, d.table[i].team, d.table[i].points);
      if (n + k >= (int)sizeof out.item[0].text) { t[n] = 0; break; }   // only whole teams
      n += k;
    }
    out.add("TABLE", t);
  }
  if (club.show & SHOW_NEWS)
    for (int i = 0; i < d.headlines; i++) out.add("NEWS", d.news[i].text);
}
