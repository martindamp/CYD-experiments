// Wi-Fi (chosen on the display, or Improv from the web flasher) + OTA update from GitHub Pages.
// Same NVS keys as the other CYD projects (namespace "wifi": ssid / pass).
#include "net.h"
#include <WiFi.h>
#include <esp_wifi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <HTTPUpdate.h>
#include <Update.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <ImprovWiFiLibrary.h>
#include "board.h"
#include "ota_certs.h"

static ImprovWiFi  improv(&Serial);
static Preferences prefs;
static String      ssid, pass;
static void (*show)(const char*) = nullptr;

static void status(const char* s) { if (show) show(s); }

static void saveWifi(const char* s, const char* p) {
  ssid = s; pass = p;
  prefs.begin("wifi", false);
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.end();
}

static void onImprov(const char* s, const char* p) {
  saveWifi(s, p);
  status("Wi-Fi saved");
}

// ---- the Wi-Fi page on the display
static bool              paging = false, scanning = false, joining = false, scanRuns = false;
static uint32_t          stepSince = 0, beginAt = 0;
static int               scanTries = 0;
static volatile uint8_t  lastReason = 0, refused = 0;     // set by the Wi-Fi task
static volatile bool     linked = false;                  // on the network, maybe still without an address

static void onLinked(WiFiEvent_t, WiFiEventInfo_t) { linked = true; }

static void onLost(WiFiEvent_t, WiFiEventInfo_t info) {
  linked = false;
  const uint8_t r = info.wifi_sta_disconnected.reason;
  if (r == WIFI_REASON_ASSOC_LEAVE) return;               // our own disconnect
  lastReason = r;
  if (r == WIFI_REASON_AUTH_FAIL || r == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT ||
      r == WIFI_REASON_HANDSHAKE_TIMEOUT || r == WIFI_REASON_MIC_FAILURE) refused = refused + 1;
}

static void leave() {                                     // and wait until the old connection is gone
  WiFi.disconnect();
  for (int i = 0; i < 30 && WiFi.status() == WL_CONNECTED; i++) delay(10);
  delay(300);                                             // let the router notice it too
}

// Not WiFi.scanNetworks(): that gives up after 6 seconds, and a scan next to a connection takes longer.
// The library still collects the result, so scanComplete() and SSID() work as usual.
static void startScan() {
  scanning = true;
  stepSince = millis();
  WiFi.scanDelete();
  wifi_scan_config_t how = {};
  how.scan_type = WIFI_SCAN_TYPE_ACTIVE;
  how.scan_time.active.min = 60;
  how.scan_time.active.max = 150;
  scanRuns = esp_wifi_scan_start(&how, false) == ESP_OK;
}

void netWifiOpen(WifiPage& page) {
  static bool listening = false;
  if (!listening) {
    WiFi.onEvent(onLost, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    WiFi.onEvent(onLinked, ARDUINO_EVENT_WIFI_STA_CONNECTED);
  }
  listening = paging = true;
  joining = false;
  if (WiFi.status() != WL_CONNECTED) {                    // no scan while it keeps trying to connect
    WiFi.setAutoReconnect(false);
    WiFi.disconnect();
  }
  page.open(ssid.c_str());
  scanTries = 0;
  startScan();
}

void netWifiDo(WifiPage& page, WifiPage::Ask ask) {
  if (ask == WifiPage::SCAN) { scanTries = 0; startScan(); }
  if (ask != WifiPage::JOIN) return;
  scanning = false;
  WiFi.scanDelete();
  leave();
  lastReason = refused = 0;
  linked = false;
  WiFi.setAutoReconnect(true);
  WiFi.begin(page.ssid(), page.pass()[0] ? page.pass() : nullptr);
  joining = true;
  stepSince = beginAt = millis();
}

void netWifiLoop(WifiPage& page) {
  if (scanning) {
    const int n = WiFi.scanComplete();
    if (n > 0 || (n == 0 && scanTries >= 2)) {
      scanning = false;
      const int m = n > 40 ? 40 : n;
      WifiNet* list = new WifiNet[m + 1];
      for (int i = 0; i < m; i++) {
        strlcpy(list[i].ssid, WiFi.SSID(i).c_str(), sizeof list[i].ssid);
        list[i].rssi = (int8_t)WiFi.RSSI(i);
        const wifi_auth_mode_t a = WiFi.encryptionType(i);
        list[i].kind = a == WIFI_AUTH_OPEN ? WIFI_FREE : a == WIFI_AUTH_WEP ? WIFI_OLD
                     : a == WIFI_AUTH_WPA2_ENTERPRISE ? WIFI_COMPANY : WIFI_PASSWORD;
      }
      page.found(list, m);
      delete[] list;
      WiFi.scanDelete();
    } else if ((n == 0 || !scanRuns) && millis() - stepSince > 700) {   // nothing, or it was still busy
      if (++scanTries < 6) startScan();
      else { scanning = false; page.found(nullptr, -1); }
    } else if (millis() - stepSince > 15000) {
      scanning = false;
      page.found(nullptr, -1);
    }
  }
  if (!joining) return;
  if (WiFi.status() == WL_CONNECTED && WiFi.SSID() == page.ssid()) {
    joining = false;
    saveWifi(page.ssid(), page.pass());
    page.joined(true, ("http://" + WiFi.localIP().toString()).c_str());
  } else if (refused < 2 && millis() - stepSince < 28000) {
    // An address can take 15 seconds, so only start again when the network was not reached at all.
    if (!linked && millis() - beginAt > 8000) {
      beginAt = millis();
      WiFi.disconnect();
      WiFi.begin(page.ssid(), page.pass()[0] ? page.pass() : nullptr);
    }
  } else {
    joining = false;
    const bool noAddress = linked;
    Serial.printf("[wifi] join failed, reason %d\n", lastReason);
    WiFi.setAutoReconnect(false);
    WiFi.disconnect();
    page.joined(false, noAddress ? "Connected, but the router gave no address" : refused ? "Wrong password? Check it and try again"
                       : lastReason == WIFI_REASON_NO_AP_FOUND ? "Network not found" : "Could not connect. Try again");
  }
}

void netWifiClose() {
  paging = scanning = joining = false;
  WiFi.scanDelete();
  WiFi.setAutoReconnect(true);
  if (ssid.length() && WiFi.status() != WL_CONNECTED) WiFi.begin(ssid.c_str(), pass.c_str());
}

void netSetup(const char* fwName, const char* version, void (*statusFn)(const char*)) {
  show = statusFn;
  prefs.begin("wifi", true);
  ssid = prefs.getString("ssid", "");
  pass = prefs.getString("pass", "");
  prefs.end();
  improv.setDeviceInfo(ImprovTypes::ChipFamily::CF_ESP32, fwName, version, "CYD Soccer Clock");
  improv.onImprovConnected(onImprov);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  configTzTime(TZ_RULE, "dk.pool.ntp.org", "pool.ntp.org", "time.google.com");
  if (ssid.length()) WiFi.begin(ssid.c_str(), pass.c_str());
}

void netLoop() {
  static uint32_t lastTry = 0;
  improv.handleSerial();
  // auto-reconnect does not cover every failure (e.g. router down at boot)
  if (!paging && ssid.length() && WiFi.status() != WL_CONNECTED && millis() - lastTry > 30000) {
    lastTry = millis();
    WiFi.disconnect();
    WiFi.begin(ssid.c_str(), pass.c_str());
  }
}

bool netOnline() { return WiFi.status() == WL_CONNECTED; }
bool netHasWifi() { return ssid.length() > 0; }

void netInfo(char* out, size_t len) {
  if (WiFi.status() == WL_CONNECTED) strlcpy(out, WiFi.localIP().toString().c_str(), len);
  else strlcpy(out, "No Wi-Fi", len);
}

static long semverNum(const String& v) {
  int a = 0, b = 0, c = 0;
  sscanf(v.c_str(), "%d.%d.%d", &a, &b, &c);
  return (long)a * 1000000L + (long)b * 1000L + c;
}

static bool ensureOnline() {
  if (WiFi.status() == WL_CONNECTED) return true;
  if (!ssid.length()) return false;
  status("Connecting to Wi-Fi...");
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 12000) { improv.handleSerial(); delay(100); }
  return WiFi.status() == WL_CONNECTED;
}

static void ensureTime() {
  if (time(nullptr) > 1700000000) return;
  configTzTime(TZ_RULE, "dk.pool.ntp.org", "pool.ntp.org");
  uint32_t t0 = millis();
  while (time(nullptr) < 1700000000 && millis() - t0 < 8000) delay(100);
}

static void progress(size_t done, size_t total) {
  static int last = -1;
  int pct = total ? (int)(done * 100ULL / total) : 0;
  if (pct / 5 == last) return;
  last = pct / 5;
  char t[40]; snprintf(t, sizeof t, "Updating... %d%% - don't unplug", pct);
  status(t);
}

void netCheckAndUpdate(const char* runningVersion) {
  if (!ssid.length()) { status("No Wi-Fi - tap WI-FI"); return; }
  if (!ensureOnline()) { status("Wi-Fi not connected"); return; }
  status("Checking for update...");
  ensureTime();                                   // cert validation needs the real time
  String body;
  {
    WiFiClientSecure sc;
    sc.setCACert(OTA_ROOT_CAS);
    HTTPClient http;
    http.setConnectTimeout(8000);
    http.setTimeout(10000);
    if (http.begin(sc, String(ROMS_URL) + "?t=" + millis())) {
      if (http.GET() == HTTP_CODE_OK) body = http.getString();
      http.end();
    }
  }
  JsonDocument doc;
  if (!body.length() || deserializeJson(doc, body)) { status("Could not reach GitHub Pages"); return; }
  String latest = doc["version"] | "";
  if (semverNum(latest) <= semverNum(runningVersion)) {
    char t[48]; snprintf(t, sizeof t, "Up to date (v%s)", runningVersion);
    status(t);
    return;
  }
  char t[48]; snprintf(t, sizeof t, "Installing v%s...", latest.c_str());
  status(t);
  Update.onProgress(progress);
  WiFiClientSecure sc;
  sc.setCACert(OTA_ROOT_CAS);
  httpUpdate.rebootOnUpdate(true);
  t_httpUpdate_return r = httpUpdate.update(sc, String(PAGES_BASE) + OTA_BIN_PATH);
  if (r != HTTP_UPDATE_OK) {
    snprintf(t, sizeof t, "Update failed: %s", httpUpdate.getLastErrorString().c_str());
    status(t);
  }
}
