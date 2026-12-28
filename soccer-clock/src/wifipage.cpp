#include "wifipage.h"
#include <string.h>
#include "kit.h"

namespace {
// Button numbers: 32..126 are the characters themselves.
enum : int { K_ROW = 0, K_SHIFT = 200, K_DEL, K_SIGNS, K_BACK, K_GO, K_PREV, K_NEXT, K_OTHER, K_SCAN, K_CLOSE, K_LAST };
constexpr int KEYS_Y = 54, KEY_W = 32, KEY_H = 37, BAR_Y = 204;
constexpr int LIST_Y = 28, LINE_H = 33;

const char* const ABC[4] = {"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm"};
const char* const SIGNS[4] = {"!\"#$%&'()*", "+,-./:;<=>", "?@[\\]^_`{|", "}~"};

uint16_t pageColour() { return rgbBE(14, 22, 42); }
}  // namespace

void WifiPage::open(const char* current) {
  strlcpy(now, current, sizeof now);
  state = LIST;
  nets = page = 0;
  scanning = true;
  held = next = -1;
  name[0] = word[0] = note[0] = 0;
}

void WifiPage::found(const WifiNet* list, int n) {
  scanning = false;
  nets = page = 0;
  strlcpy(note, n < 0 ? "Could not search. Try again." : n == 0 ? "No networks found." : "", sizeof note);
  for (int i = 0; i < n; i++) {
    if (!list[i].ssid[0]) continue;
    int at = 0;                              // one line per name, the strongest first
    while (at < nets && strcmp(net[at].ssid, list[i].ssid)) at++;
    if (at < nets) {
      if (net[at].rssi >= list[i].rssi) continue;
    } else if (nets < MAX_NETS) {
      nets++;
    } else if (net[--at].rssi >= list[i].rssi) {
      continue;
    }
    for (; at > 0 && net[at - 1].rssi < list[i].rssi; at--) net[at] = net[at - 1];
    net[at] = list[i];
  }
}

void WifiPage::joined(bool ok, const char* text) {
  strlcpy(note, text, sizeof note);
  state = ok ? DONE : kind == WIFI_FREE && !hidden ? LIST : PASS;
  if (ok) {
    strlcpy(now, name, sizeof now);
    memset(word, 0, sizeof word);
  }
}

void WifiPage::choose(const WifiNet& n) {
  hidden = false;
  kind = n.kind;
  layer = 0;
  word[0] = note[0] = 0;
  if (kind == WIFI_COMPANY) {
    strlcpy(note, "Needs a user name: not possible here", sizeof note);
    return;
  }
  strlcpy(name, n.ssid, sizeof name);
  state = kind == WIFI_FREE ? JOINING : PASS;
}

bool WifiPage::key(int id, Key& k, char label[34]) const {
  label[0] = 0;
  auto set = [&](int x, int y, int w, int h, const char* s) {
    k = {(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h};
    strlcpy(label, s, 34);
    return true;
  };
  if (state == DONE) return id == K_CLOSE && set(110, 190, 100, 40, "DONE");
  if (state == JOINING) return false;
  if (state == LIST) {
    if (id >= K_ROW && id < PER_PAGE) {
      int i = page * PER_PAGE + id;
      return !scanning && i < nets && set(4, LIST_Y + id * LINE_H, 312, LINE_H - 3, "");
    }
    if (id == K_CLOSE) return set(4, BAR_Y + 4, 62, 32, "BACK");
    if (id == K_SCAN) return !scanning && set(70, BAR_Y + 4, 72, 32, "SEARCH");
    if (id == K_OTHER) return set(146, BAR_Y + 4, 72, 32, "OTHER...");
    if (id == K_PREV) return page > 0 && set(222, BAR_Y + 4, 45, 32, "<");
    if (id == K_NEXT) return (page + 1) * PER_PAGE < nets && set(271, BAR_Y + 4, 45, 32, ">");
    return false;
  }
  if (id == K_SHIFT) return layer < 3 && set(0, KEYS_Y + 3 * KEY_H, 48, KEY_H, layer == 2 ? "CAPS" : "Shift");
  if (id == K_DEL) return set(272, KEYS_Y + 3 * KEY_H, 48, KEY_H, "Del");
  if (id == K_SIGNS) return set(0, BAR_Y, 48, 36, layer == 3 ? "abc" : "#+=");
  if (id == ' ') return set(48, BAR_Y, 116, 36, "space");
  if (id == K_BACK) return set(164, BAR_Y, 60, 36, "BACK");
  if (id == K_GO) return set(224, BAR_Y, 96, 36, state == NAME ? "NEXT" : "CONNECT");
  if (id <= 32 || id >= 127) return false;
  char ch = (char)id;
  if (layer == 1 || layer == 2) {
    if (ch >= 'a' && ch <= 'z') return false;
    if (ch >= 'A' && ch <= 'Z') ch += 32;
  }
  for (int r = 0; r < 4; r++) {
    const char* row = layer == 3 ? SIGNS[r] : ABC[r];
    const char* p = strchr(row, ch);
    if (!p) continue;
    const char s[2] = {(char)id, 0};
    return set((r == 3 ? 48 : 0) + (int)(p - row) * KEY_W, KEYS_Y + r * KEY_H, KEY_W, KEY_H, s);
  }
  return false;
}

int WifiPage::hit(int x, int y) const {
  Key k;
  char s[34];
  for (int id = 0; id < K_LAST; id++)
    if (key(id, k, s) && x >= k.x && x < k.x + k.w && y >= k.y && y < k.y + k.h) return id;
  return -1;
}

void WifiPage::press(int x, int y) {
  const int id = hit(x, y) + 1;                // 0 = beside the buttons
  if (next < 0 || id == next) held = id - 1;   // a single stray reading does not move the finger
  next = id;
}

WifiPage::Ask WifiPage::release() {
  const int id = held;
  held = next = -1;
  if (id < 0) return NOTHING;
  if (state == DONE) return id == K_CLOSE ? CLOSE : NOTHING;
  if (state == JOINING) return NOTHING;
  if (state == LIST) {
    if (id == K_CLOSE) return CLOSE;
    if (id == K_PREV) page--;
    else if (id == K_NEXT) page++;
    else if (id == K_SCAN) {
      scanning = true;
      note[0] = 0;
      return SCAN;
    } else if (id == K_OTHER) {
      state = NAME;
      layer = 0;
      name[0] = word[0] = note[0] = 0;
    } else if (id < PER_PAGE) {
      choose(net[page * PER_PAGE + id]);
      return state == JOINING ? JOIN : NOTHING;
    }
    return NOTHING;
  }
  char* s = state == NAME ? name : word;
  const size_t n = strlen(s), room = state == NAME ? 32 : 63;
  note[0] = 0;
  if (id == K_SHIFT) layer = (layer + 1) % 3;
  else if (id == K_SIGNS) layer = layer == 3 ? 0 : 3;
  else if (id == K_DEL) { if (n) s[n - 1] = 0; }
  else if (id == K_BACK) {
    state = state == PASS && hidden ? NAME : LIST;
    word[0] = 0;
    layer = 0;
  } else if (id == K_GO) {
    if (state == NAME) {
      if (!n) { strlcpy(note, "Type the name of the network", sizeof note); return NOTHING; }
      state = PASS;
      hidden = true;
      kind = WIFI_PASSWORD;
      layer = 0;
      return NOTHING;
    }
    if (kind == WIFI_PASSWORD && n < 8 && !(hidden && n == 0)) {
      strlcpy(note, "At least 8 characters", sizeof note);
      return NOTHING;
    }
    state = JOINING;
    return JOIN;
  } else if (n < room) {
    s[n] = (char)id;
    s[n + 1] = 0;
    if (layer == 1) layer = 0;
  }
  return NOTHING;
}

void WifiPage::draw(Canvas& c) const {
  const uint16_t white = rgbBE(235, 240, 255), dim = rgbBE(140, 160, 200), gold = rgbBE(255, 210, 90);
  c.clear(pageColour());
  char t[100];
  auto centre = [&](int y, const char* s, uint16_t col, int size) { c.text(160 - Canvas::textW(s, size) / 2, y, s, col, size); };
  char shown[33];
  fontText(name, shown, sizeof shown, false);
  if (state == LIST) {
    c.text(8, 6, "WI-FI", gold, 2);
    fontText(now, shown, sizeof shown, false);
    const char* s = note[0] ? note : scanning ? "Searching..." : now[0] ? shown : "Choose your network";
    c.text(312 - Canvas::textW(s, 1), 10, s, note[0] ? gold : dim);
    if (scanning) centre(100, "Searching...", white, 2);
    for (int r = 0; r < PER_PAGE && !scanning; r++) {
      const int i = page * PER_PAGE + r, y = LIST_Y + r * LINE_H;
      if (i >= nets) break;
      const bool mine = !strcmp(net[i].ssid, now);
      c.fillRect(4, y, 312, LINE_H - 3, held == r ? rgbBE(70, 100, 170) : rgbBE(28, 42, 78));
      fontText(net[i].ssid, shown, sizeof shown, false);
      if (strlen(shown) <= 21) c.text(12, y + 8, shown, mine ? gold : white, 2);
      else c.text(12, y + 11, shown, mine ? gold : white);
      if (net[i].kind != WIFI_FREE) {        // padlock
        c.rect(278, y + 7, 7, 8, dim);
        c.fillRect(276, y + 13, 11, 9, dim);
      }
      const int bars = net[i].rssi > -55 ? 4 : net[i].rssi > -67 ? 3 : net[i].rssi > -78 ? 2 : 1;
      for (int b = 0; b < 4; b++)
        c.fillRect(293 + b * 5, y + 18 - b * 4, 4, 5 + b * 4, b < bars ? rgbBE(90, 210, 120) : rgbBE(52, 66, 100));
    }
  } else if (state == JOINING) {
    centre(70, "Connecting...", white, 2);
    centre(104, shown, gold, strlen(shown) > 24 ? 1 : 2);
    centre(146, "This can take half a minute", dim, 1);
  } else if (state == DONE) {
    centre(50, "Connected!", rgbBE(110, 230, 140), 3);
    centre(92, shown, gold, strlen(shown) > 24 ? 1 : 2);
    centre(130, "Logo, club and colours: open", dim, 1);
    centre(148, note, white, 1);
  } else {
    if (state == NAME) strlcpy(t, "Name of the network", sizeof t);
    else snprintf(t, sizeof t, "Password for %s", shown);
    c.text(6, 5, t, dim);
    if (note[0]) {
      c.fillRect(0, 0, SCR_W, 18, rgbBE(150, 60, 30));
      c.text(6, 5, note, white);
    }
    const char* s = state == NAME ? name : word;
    const int n = (int)strlen(s), from = n > 24 ? n - 24 : 0;     // the end stays in sight
    c.fillRect(4, 20, 312, 28, rgbBE(235, 240, 255));
    c.text(10, 27, s + from, rgbBE(14, 22, 42), 2);
    c.fillRect(10 + (n - from) * 12, 24, 2, 20, rgbBE(220, 60, 40));
  }
  Key k;
  for (int id = state == LIST ? PER_PAGE : 0; id < K_LAST; id++) {
    if (!key(id, k, t)) continue;
    const bool go = id == K_GO || (id == K_CLOSE && state == DONE);
    const bool lit = id == K_SHIFT && layer > 0;
    c.fillRect(k.x + 1, k.y + 1, k.w - 2, k.h - 2, held == id ? rgbBE(255, 190, 50) : go ? rgbBE(40, 120, 70)
               : lit ? rgbBE(150, 90, 30) : id > 32 && id < 127 ? rgbBE(52, 72, 122) : rgbBE(36, 50, 84));
    const int size = t[1] ? 1 : 2;
    c.text(k.x + (k.w - Canvas::textW(t, size)) / 2 + (size > 1), k.y + (k.h - 7 * size) / 2, t,
           held == id ? pageColour() : white, size);
  }
}
