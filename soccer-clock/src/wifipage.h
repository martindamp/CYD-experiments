// The Wi-Fi page: choose a network, type the password, connect. Hardware-free: it only draws, takes
// touches and says what it wants (`Ask`); net.cpp does the scanning and connecting.
#pragma once
#include "canvas.h"

enum WifiKind : uint8_t { WIFI_FREE, WIFI_PASSWORD, WIFI_OLD, WIFI_COMPANY };   // OLD = WEP, any length
struct WifiNet {
  char ssid[33] = "";
  int8_t rssi = -100;
  uint8_t kind = WIFI_PASSWORD;
};

class WifiPage {
public:
  enum Ask : uint8_t { NOTHING, SCAN, JOIN, CLOSE };
  static constexpr int MAX_NETS = 20, PER_PAGE = 5;

  void open(const char* current);            // the page asks for a scan itself: the caller starts one
  void found(const WifiNet* list, int n);    // scan finished, n < 0 = failed. Any order, may hold doubles
  void joined(bool ok, const char* text);    // text = address, or what went wrong
  void draw(Canvas& c) const;
  void press(int x, int y);                  // call while the finger is down
  Ask release();                             // finger lifted: does what the held button says
  void cancel() { held = -1; }
  bool busy() const { return state == JOINING; }
  const char* ssid() const { return name; }
  const char* pass() const { return word; }

private:
  enum State : uint8_t { LIST, NAME, PASS, JOINING, DONE };
  struct Key { int16_t x, y, w, h; };
  bool key(int id, Key& k, char label[34]) const;   // false = no such button now
  int hit(int x, int y) const;
  void choose(const WifiNet& n);
  void keyboard(Canvas& c) const;

  State state = LIST;
  WifiNet net[MAX_NETS];
  int nets = 0, page = 0;
  bool scanning = false, hidden = false;
  uint8_t kind = WIFI_PASSWORD, layer = 0;    // layer: 0 abc, 1 one capital, 2 capitals, 3 signs
  int held = -1, next = -1;
  char now[33] = "", name[33] = "", word[64] = "", note[48] = "";
};
