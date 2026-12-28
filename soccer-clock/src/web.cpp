#include "web.h"
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <WebServer.h>
#include "clubs.h"
#include "feednet.h"
#include "kitpage.h"

Kit kit;
static WebServer server(80);
static uint8_t*  logo = nullptr;
static void (*onChange)() = nullptr;
static const char* const LOGO_FILE = "/logo.bin";
static const char* const LOGO_TEMP = "/logo.tmp";
static bool fsReady = false;

const uint8_t* logoData() { return logo; }
void logoUnload() { free(logo); logo = nullptr; }

void logoLoad() {
  if (!fsReady) return;
  if (!LittleFS.exists(LOGO_FILE)) { logoUnload(); return; }
  File f = LittleFS.open(LOGO_FILE, "r");
  if (!f || f.size() != LOGO_BYTES) { logoUnload(); return; }
  if (!logo) logo = (uint8_t*)malloc(LOGO_BYTES);
  if (logo && f.read(logo, LOGO_BYTES) != LOGO_BYTES) logoUnload();
  f.close();
}

void kitLoad() {
  Preferences p;
  p.begin("soccer", true);
  if (p.getBytesLength("kit") == sizeof kit) p.getBytes("kit", &kit, sizeof kit);
  p.end();
  kit.sanitize();
  fsReady = LittleFS.begin(true);              // formats the partition the first time
  logoLoad();
}

void kitSave() {
  Kit old;
  Preferences p;
  p.begin("soccer", false);
  bool stored = p.getBytesLength("kit") == sizeof old && p.getBytes("kit", &old, sizeof old) == sizeof old;
  if (!stored || memcmp(&old, &kit, sizeof old)) p.putBytes("kit", &kit, sizeof kit);
  p.end();
}

// Other web sites cannot send this header, so they cannot change the clock behind your back.
static bool ours() { return server.header("X-Clock") == "1"; }

static String hex(Rgb c) {
  char t[8];
  snprintf(t, sizeof t, "#%02x%02x%02x", c.r, c.g, c.b);
  return t;
}
static void readColour(const char* arg, Rgb& c) {
  unsigned r, g, b;
  String v = server.arg(arg);
  if (v.length() == 7 && sscanf(v.c_str(), "#%2x%2x%2x", &r, &g, &b) == 3)
    c = {(uint8_t)r, (uint8_t)g, (uint8_t)b};
}
// Copy, without cutting a UTF-8 letter in half. The rest is zeroed (kitSave compares bytes).
static void readText(const char* arg, char* out, size_t size) {
  if (!server.hasArg(arg)) return;
  String v = server.arg(arg);
  size_t n = min((size_t)v.length(), size - 1);
  while (n && n < v.length() && ((uint8_t)v[n] & 0xC0) == 0x80) n--;
  memset(out, 0, size);
  memcpy(out, v.c_str(), n);
}

static void sendKit() {
  JsonDocument d;
  d["shirt"] = hex(kit.shirt);
  d["second"] = hex(kit.second);
  d["shorts"] = hex(kit.shorts);
  d["socks"] = hex(kit.socks);
  d["pattern"] = kit.pattern;
  d["initials"] = (const char*)kit.initials;
  d["name"] = (const char*)kit.name;
  d["logo"] = logo != nullptr;
  String out;
  serializeJson(d, out);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", out);
}

static void postKit() {
  if (!ours()) { server.send(403, "text/plain", "Forbidden"); return; }
  readColour("shirt", kit.shirt);
  readColour("second", kit.second);
  readColour("shorts", kit.shorts);
  readColour("socks", kit.socks);
  if (server.hasArg("pattern")) kit.pattern = (uint8_t)server.arg("pattern").toInt();
  readText("initials", kit.initials, sizeof kit.initials);
  readText("name", kit.name, sizeof kit.name);
  kit.sanitize();
  kitSave();
  sendKit();
  if (onChange) onChange();
}

static void sendClub() {
  JsonDocument d;
  d["team"] = club.team;
  d["league"] = club.league;
  d["search"] = (const char*)club.search;
  d["market"] = (const char*)club.market;
  d["show"] = club.show;
  String out;
  serializeJson(d, out);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", out);
}

static void postClub() {
  if (!ours()) { server.send(403, "text/plain", "Forbidden"); return; }
  if (server.hasArg("team")) club.team = strtoul(server.arg("team").c_str(), nullptr, 10);
  if (server.hasArg("league")) club.league = strtoul(server.arg("league").c_str(), nullptr, 10);
  if (server.hasArg("show")) club.show = (uint8_t)server.arg("show").toInt();
  readText("search", club.search, sizeof club.search);
  if (server.arg("market").length() == 5) readText("market", club.market, sizeof club.market);
  club.sanitize();
  clubSave();
  feedRestart();
  sendClub();
}

static void sendBoards() {                     // what is rolling past right now
  JsonDocument d;
  d["busy"] = feedBusy();
  JsonArray items = d["items"].to<JsonArray>();
  const Ticker& t = feedText();
  for (int i = 0; i < t.count; i++) items.add(String(t.item[i].label) + ": " + t.item[i].text);
  String out;
  serializeJson(d, out);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", out);
}

// The browser may not read the pixels of a club badge from another site, so the clock passes it on.
static void sendBadge() {
  String f = server.arg("f");
  bool ok = f.length() > 4 && f.length() < 48 && f.endsWith(".png");
  for (size_t i = 0; i < f.length(); i++) ok = ok && (isalnum((uint8_t)f[i]) || f[i] == '.');
  if (!ok) { server.send(400, "text/plain", "Bad name"); return; }
  if (feedBusy()) { server.send(503, "text/plain", "Busy"); return; }
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "image/png", "");
  struct Out : Print {
    size_t write(uint8_t c) override { return write(&c, 1); }
    size_t write(const uint8_t* b, size_t n) override { server.sendContent((const char*)b, n); return n; }
  } out;
  fetchUrl("https://r2.thesportsdb.com/images/media/team/badge/" + f + "/small", nullptr, &out, 90000);
  server.sendContent("");
}

// The logo is written to a temporary file first, so a broken upload never replaces a good one.
static File   upload;
static size_t received = 0;
static bool   uploadOk = false;
static void receiveLogo() {
  HTTPUpload& u = server.upload();
  if (u.status == UPLOAD_FILE_START) {
    received = 0;
    uploadOk = ours() && fsReady;
    if (uploadOk) upload = LittleFS.open(LOGO_TEMP, "w");
    if (!upload) uploadOk = false;
  } else if (u.status == UPLOAD_FILE_WRITE && uploadOk) {
    received += u.currentSize;
    if (received > LOGO_BYTES || upload.write(u.buf, u.currentSize) != u.currentSize) uploadOk = false;
  } else if (u.status == UPLOAD_FILE_END || u.status == UPLOAD_FILE_ABORTED) {
    if (upload) upload.close();
    if (u.status == UPLOAD_FILE_ABORTED) uploadOk = false;
  }
}
static void postLogo() {
  bool ok = uploadOk && received == LOGO_BYTES && LittleFS.rename(LOGO_TEMP, LOGO_FILE);
  uploadOk = false;
  if (!ok) {
    if (fsReady && LittleFS.exists(LOGO_TEMP)) LittleFS.remove(LOGO_TEMP);
    server.send(400, "text/plain", "Bad logo");
    return;
  }
  logoLoad();
  if (!logo) { server.send(500, "text/plain", "Out of memory"); return; }
  server.send(200, "text/plain", "OK");
  if (onChange) onChange();
}

void webLoop(bool online, void (*changed)()) {
  static bool started = false;
  if (!started) {
    if (!online) return;
    started = true;
    onChange = changed;
    static const char* want[] = {"X-Clock"};
    server.collectHeaders(want, 1);
    server.on("/", HTTP_GET, [] { server.send_P(200, "text/html; charset=utf-8", KIT_PAGE); });
    server.on("/kit", HTTP_GET, sendKit);
    server.on("/kit", HTTP_POST, postKit);
    server.on("/club", HTTP_GET, sendClub);
    server.on("/club", HTTP_POST, postClub);
    server.on("/boards", HTTP_GET, sendBoards);
    server.on("/clubs", HTTP_GET, [] {         // the menus: country, league, club
      server.sendHeader("Content-Encoding", "gzip");
      server.sendHeader("Cache-Control", "no-cache");
      server.send_P(200, "application/json", (const char*)CLUBS_GZ, sizeof CLUBS_GZ);
    });
    server.on("/badge", HTTP_GET, sendBadge);
    server.on("/logo", HTTP_POST, postLogo, receiveLogo);
    server.on("/logo", HTTP_GET, [] {
      server.sendHeader("Cache-Control", "no-store");
      if (logo) server.send_P(200, "application/octet-stream", (const char*)logo, LOGO_BYTES);
      else server.send(404, "text/plain", "No logo");
    });
    server.on("/logo", HTTP_DELETE, [] {
      if (!ours()) { server.send(403, "text/plain", "Forbidden"); return; }
      if (fsReady) LittleFS.remove(LOGO_FILE);
      logoUnload();
      server.send(200, "text/plain", "OK");
      if (onChange) onChange();
    });
    server.begin();
    if (MDNS.begin("soccer-clock")) MDNS.addService("http", "tcp", 80);
  }
  server.handleClient();
}
