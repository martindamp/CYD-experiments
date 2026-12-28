// Club news for the boards: last result, next match, table and headlines. Hardware-free parsing
// and text building (also runs in tools/sim); fetching is in feednet.cpp.
// Works for any club in TheSportsDB; headlines come from a Bing News search and need no club id.
#pragma once
#include <stddef.h>
#include <stdint.h>

enum Show : uint8_t { SHOW_MATCHES = 1, SHOW_TABLE = 2, SHOW_NEWS = 4, SHOW_ALL = 7 };

struct Club {                                  // default: Vejle Boldklub; chosen on the web page
  uint32_t team = 136188, league = 4683;       // TheSportsDB ids, 0 = not in the database
  char search[48] = "Vejle Boldklub";          // phrase to find news about, UTF-8
  char market[6] = "da-DK";                    // language and country of the news
  uint8_t show = SHOW_ALL;
  void sanitize();
};

struct MatchInfo {
  uint32_t homeId = 0, awayId = 0, league = 0;
  char home[32] = "", away[32] = "", season[12] = "";
  int homeGoals = -1, awayGoals = -1, round = 0;
  long long when = 0;                          // kick-off, Unix time, 0 = no match
};
struct TableRow { char team[32] = ""; int rank = 0, points = 0; };
struct Headline { char text[128] = ""; long long when = 0; };

struct FeedData {
  static constexpr int ROWS = 5, NEWS = 6;
  MatchInfo last, next;
  TableRow table[ROWS];
  Headline news[NEWS];
  int rows = 0, headlines = 0;
};

// The boards: a label and a text each, UTF-8 or (after toFont) in the codes of font5x7.h.
struct Ticker {
  static constexpr int MAX = 10;
  struct Item { const char* label; char text[136]; } item[MAX];
  int count = 0;
  void add(const char* label, const char* text);
  void toFont();
};
void buildTicker(const FeedData& d, const Club& club, long long now, Ticker& out);

class Sink {                                   // gets a download character by character
public:
  virtual void feed(char c) = 0;
  virtual ~Sink() {}
};

// Reads the flat objects TheSportsDB answers with, without keeping the text in memory.
class FlatJson : public Sink {
public:
  void feed(char c) override;
protected:
  virtual void field(const char* key, const char* value) = 0;   // null is ""
  virtual void endObject() = 0;
private:
  void put(uint32_t codepoint);
  char key[24] = "", text[64] = "";
  int n = 0, hex = 0;
  uint32_t code = 0, high = 0;
  bool inString = false, escape = false, isValue = false, full = false;
};

// Matches: `best` becomes the finished match of `team` played last, `coming` the first to come.
class MatchReader : public FlatJson {
public:
  MatchReader(uint32_t team, long long now) : team(team), now(now) {}
  MatchInfo best, coming;
private:
  void field(const char* key, const char* value) override;
  void endObject() override;
  MatchInfo m;
  uint32_t team;
  long long now;
};

class TableReader : public FlatJson {
public:
  TableRow row[FeedData::ROWS];
  int rows = 0;
private:
  void field(const char* key, const char* value) override;
  void endObject() override;
  TableRow r;
};

class NewsReader : public Sink {               // RSS: the newest headlines, newest first
public:
  explicit NewsReader(long long now) : now(now) {}
  void feed(char c) override;
  Headline news[FeedData::NEWS];
  int count = 0;
private:
  void endTag();
  void put(uint32_t codepoint);
  Headline item;
  char tag[16] = "", text[200] = "", entity[10] = "";
  int tagLen = 0, n = 0, entityLen = -1;
  bool inTag = false, inItem = false, tagDone = false;
  long long now;
};

long long isoTime(const char* s);              // "2026-12-26T15:00:00" (UTC), 0 = not a time
long long rssTime(const char* s);              // "Fri, 25 Dec 2026 11:56:00 GMT"
// Which round holds the last match, when only the last HOME match and the next match are known.
int roundToCheck(const MatchInfo& lastHome, const MatchInfo& next, uint32_t league);
