// SOCCER CLOCK on the CYD: TFT_eSPI at 80 MHz, frame rendered in 320x40 strips with
// double-buffered DMA (same pipeline as space-game).
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <SPI.h>
#include <XPT2046_Touchscreen.h>
#include <Preferences.h>
#include <sys/time.h>
#include "board.h"
#include "feednet.h"
#include "match.h"
#include "net.h"
#include "settings.h"
#include "web.h"

#if __has_include("build_version.h")
#include "build_version.h"            // generated in CI from VERSION
#endif
#ifndef FW_VERSION_SEM
#define FW_VERSION_SEM "0.0.0-dev"
#endif

static TFT_eSPI            tft;
static SPIClass            touchSPI(VSPI);
static XPT2046_Touchscreen touch(XPT2046_CS, XPT2046_IRQ);
static Director            director;
static Header              header;
static Demo                demo;
static Frame               frame;
static uint32_t            statusSince = 0;
static Settings            settings;
enum Screen : uint8_t { CLOCK, SETTINGS, ALARM, TEAM, WIFI };
static Screen              screen = CLOCK;
static Alarm               alarmClock;
static WifiPage            wifiPage;
static bool                wifiPress = false;      // the finger went down on the Wi-Fi page
static Screen              alarmFrom = SETTINGS;   // where BACK on the alarm page goes
static uint32_t            settingsTouched = 0, previewUntil = 0;
static int                 previewLevel = 0;

static uint16_t stripBuf[2][SCR_W * STRIP_H];   // static = DMA capable

static double nowSeconds() {
  timeval tv;
  gettimeofday(&tv, nullptr);
  return tv.tv_sec + tv.tv_usec / 1e6;
}

static void loadSettings() {
  Preferences p;
  p.begin("soccer", true);
  if (p.getBytesLength("s") == sizeof settings) p.getBytes("s", &settings, sizeof settings);
  p.end();
  settings.sanitize();
}

static void saveSettings() {                    // only when leaving the screen (spares flash)
  Settings old;
  Preferences p;
  p.begin("soccer", false);
  if (p.getBytesLength("s") == sizeof old) p.getBytes("s", &old, sizeof old);
  if (p.getBytesLength("s") != sizeof old || memcmp(&old, &settings, sizeof old))
    p.putBytes("s", &settings, sizeof settings);
  p.end();
}

static void applyRotation() {
  tft.dmaWait();
  tft.setRotation(settings.flip ? 3 : 1);
}

static void applyBacklight() {
  int level = settings.brightDay;
  if (alarmClock.ringing()) {
    level = 10;
  } else if (previewUntil && (int32_t)(previewUntil - millis()) > 0) {
    level = previewLevel;                       // show the level being adjusted
  } else {
    previewUntil = 0;
    double now = nowSeconds();
    if (now > 1700000000) {
      time_t t = (time_t)now;
      struct tm l;
      localtime_r(&t, &l);
      if (isDimmed(settings, l.tm_hour, skyAt((long long)t).day)) level = settings.brightNight;
    }
  }
  ledcWrite(0, backlightDuty(level));
}

static void pushStrip(int y, uint16_t* buf) {
  colorFilter(buf, SCR_W * STRIP_H, settings.color);
  tft.pushImageDMA(0, y, SCR_W, STRIP_H, buf);
}

static void renderSettings() {
  char ip[24], info[40];
  netInfo(ip, sizeof ip);
  snprintf(info, sizeof info, "v%s  %s", FW_VERSION_SEM, ip);
  if (header.status[0]) strlcpy(info, header.status, 27);   // update progress
  for (int y = 0, k = 0; y < SCR_H; y += STRIP_H, k ^= 1) {
    Canvas c; c.attach(stripBuf[k], 0, y, SCR_W, STRIP_H);
    drawSettings(c, settings, info);
    pushStrip(y, stripBuf[k]);
  }
}

static void renderTeam() {
  char ip[24], address[32];
  netInfo(ip, sizeof ip);
  snprintf(address, sizeof address, netOnline() ? "http://%s" : "%s", ip);
  for (int y = 0, k = 0; y < SCR_H; y += STRIP_H, k ^= 1) {
    Canvas c; c.attach(stripBuf[k], 0, y, SCR_W, STRIP_H);
    drawTeam(c, kit, address, logoData(), millis() / 1000.0);
    pushStrip(y, stripBuf[k]);
  }
}

static void renderWifi() {
  for (int y = 0, k = 0; y < SCR_H; y += STRIP_H, k ^= 1) {
    Canvas c; c.attach(stripBuf[k], 0, y, SCR_W, STRIP_H);
    wifiPage.draw(c);
    pushStrip(y, stripBuf[k]);
  }
}

static void openWifi() {
  demo.stop(director);
  screen = WIFI;
  wifiPress = false;
  netWifiOpen(wifiPage);
}

static void renderAlarm() {
  char hhmm[6] = "--:--";
  time_t t = (time_t)nowSeconds();
  struct tm l;
  localtime_r(&t, &l);
  if (t > 1700000000) strftime(hhmm, sizeof hhmm, "%H:%M", &l);
  bool flash = (millis() / 500) & 1;            // one flash per second
  for (int y = 0, k = 0; y < SCR_H; y += STRIP_H, k ^= 1) {
    Canvas c; c.attach(stripBuf[k], 0, y, SCR_W, STRIP_H);
    if (alarmClock.ringing()) drawRinging(c, hhmm, flash);
    else drawAlarmSettings(c, settings);
    pushStrip(y, stripBuf[k]);
  }
}

// Referee's whistle on the speaker connector while ringing (silent without a speaker):
// two short blows and a long one, with the trill of the pea.
static void soundAlarm() {
  static int playing = 0;
  uint32_t t = millis() % 2400;
  bool blow = t < 180 || (t >= 300 && t < 480) || (t >= 600 && t < 1400);
  int tone = alarmClock.ringing() && settings.sound && blow ? ((millis() / 22) & 1 ? 2900 : 2500) : 0;
  if (tone == playing) return;
  playing = tone;
  ledcWriteTone(2, tone);
}

// Seconds into the celebration of a full hour, or -1.
static float partyAt(double now) {
  double past = fmod(now, 3600.0) - 0.5;        // keep this in double, a float has no seconds left
  return past >= 0 && past < PARTY_S ? (float)past : -1;
}

static void renderFrame() {
  if (alarmClock.ringing() || screen == ALARM) { renderAlarm(); return; }
  if (screen == SETTINGS) { renderSettings(); return; }
  if (screen == TEAM) { renderTeam(); return; }
  if (screen == WIFI) { renderWifi(); return; }
  double now = demo.active() ? demo.clock() : nowSeconds();
  double anim = millis() / 1000.0;              // blinking/walking, independent of NTP
  Header shown = header;
  shown.news = &feedBoard();
  if (settings.alarmOn)
    snprintf(shown.alarm, sizeof shown.alarm, "%02d:%02d", settings.alarmHour, settings.alarmMin);
  if (demo.active()) {                          // made-up time: say so on screen
    shown.sky = demo.sky();
    shown.synced = true;
    shown.party = demo.party();
    strlcpy(shown.status, "TEST", sizeof shown.status);
  }
  else if (header.synced) {
    shown.party = partyAt(now);
  }
  if (settings.theme != THEME_AUTO) shown.sky.day = settings.theme == THEME_DAY ? 1 : 0;
  if (demo.active()) shown.sky = demo.sky();    // the tour shows both day and night
  director.frame(now, frame);
  for (int y = 0, k = 0; y < SCR_H; y += STRIP_H, k ^= 1) {
    Canvas c; c.attach(stripBuf[k], 0, y, SCR_W, STRIP_H);
    drawScene(c, frame, shown, kit, logoData(), anim);
    pushStrip(y, stripBuf[k]);
  }
}

static void kitChanged() { settingsTouched = millis(); }   // from the web page

void showStatus(const char* s) {                // used by net.cpp
  strlcpy(header.status, s, sizeof header.status);
  statusSince = millis();
  Serial.printf("[net] %s\n", s);
  renderFrame();
}

static bool touchedNow(int& x, int& y) {
  if (!touch.touched()) return false;
  TS_Point p = touch.getPoint();
  x = map(p.x, TOUCH_MINX, TOUCH_MAXX, 0, SCR_W - 1);
  if (TOUCH_FLIP_X) x = SCR_W - 1 - x;
  y = map(p.y, 240, 3800, 0, SCR_H - 1);
  if (settings.flip) {                          // the touch panel does not turn with the picture
    x = SCR_W - 1 - x;
    y = SCR_H - 1 - y;
  }
  return true;
}

void setup() {
  Serial.begin(115200);
  loadSettings();
  kitLoad();
  clubLoad(!strcmp(kit.name, Kit().name), kit.name);
  tft.init();
  tft.setRotation(settings.flip ? 3 : 1);
  tft.setSwapBytes(false);
  tft.initDMA();
  tft.fillScreen(TFT_BLACK);
  tft.startWrite();

  ledcSetup(0, 5000, 8);                        // backlight PWM (after tft.init)
  ledcAttachPin(BL_PIN, 0);
  ledcWrite(0, backlightDuty(settings.brightDay));
  ledcSetup(2, 2000, 8);                        // channel 2 = own timer, not the backlight's
  ledcAttachPin(SPEAKER_PIN, 2);
  ledcWrite(2, 0);

  touchSPI.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS);
  touch.begin(touchSPI);
  touch.setRotation(1);

  netSetup("cyd-soccer-clock", FW_VERSION_SEM, showStatus);
  Serial.printf("SOCCER CLOCK v%s\n", FW_VERSION_SEM);
}

void loop() {
  static bool wasDown = false;
  static uint32_t lastTouch = 0, lastSecond = 0;
  netLoop();
  webLoop(netOnline(), kitChanged);
  feedLoop(netOnline() && nowSeconds() > 1700000000);

  double now = nowSeconds();
  header.synced = now > 1700000000;
  header.online = netOnline();

  static uint32_t downSince = 0, lastRepeat = 0;
  int x, y;
  if (touchedNow(x, y)) {
    if (!wasDown) {
      downSince = lastRepeat = millis();
      settingsTouched = millis();
      if (alarmClock.ringing()) {
        SettingsAction act = tapRinging(x, y);
        if (act == ACT_STOP) alarmClock.stop();
        if (act == ACT_SNOOZE) alarmClock.snooze((long long)now);
        if (act != ACT_NONE) applyBacklight();
      } else if (screen == SETTINGS) {
        SettingsAction act = tapSettings(settings, x, y);
        if (act == ACT_DONE) {
          screen = CLOCK;
          previewUntil = 0;
          saveSettings();
        } else if (act == ACT_ALARM) {
          screen = ALARM;
          alarmFrom = SETTINGS;
        } else if (act == ACT_TEAM) {
          screen = TEAM;
        } else if (act == ACT_WIFI) {
          saveSettings();
          openWifi();
        } else if (act == ACT_UPDATE) {
          saveSettings();                       // an update reboots
          logoUnload();                         // the secure connection needs the memory
          for (int i = 0; i < 200 && feedBusy(); i++) delay(100);
          netCheckAndUpdate(FW_VERSION_SEM);
          logoLoad();
        } else if (act == ACT_PREVIEW_DAY || act == ACT_PREVIEW_NIGHT) {
          previewLevel = act == ACT_PREVIEW_DAY ? settings.brightDay : settings.brightNight;
          previewUntil = millis() + 2000;
        } else if (act == ACT_CHANGED) {
          applyRotation();
        }
        applyBacklight();
      } else if (screen == ALARM) {
        SettingsAction act = tapAlarmSettings(settings, x, y);
        if (act == ACT_BACK) { screen = alarmFrom; saveSettings(); }
        if (act == ACT_TEST) { alarmClock.test((long long)now); applyBacklight(); }
      } else if (screen == TEAM) {
        if (tapTeam(kit, x, y) == ACT_BACK) { screen = SETTINGS; kitSave(); }
      } else if (screen == WIFI) {
        wifiPress = true;
        wifiPage.press(x, y);
      } else if (hitsGear(x, y)) {           // gear
        demo.stop(director);
        screen = SETTINGS;
      } else if (hitsAlarmBox(x, y)) {          // the scoreboard: straight to the alarm page
        demo.stop(director);
        screen = ALARM;
        alarmFrom = CLOCK;
      } else if (x < 110 && y < 45) {           // invisible test button on the date
        if (demo.active()) demo.stop(director);
        else demo.start(director, now);
      } else if (header.synced && !demo.active()) {
        director.rebuild(now);
      } else if (!header.synced && !header.online) {
        openWifi();                             // nothing to see without the time
      }
    } else if (wifiPress) {                     // buttons work when the finger is lifted
      if (alarmClock.ringing()) { wifiPress = false; wifiPage.cancel(); }
      else wifiPage.press(x, y);
      settingsTouched = millis();
    } else if (screen == ALARM && !alarmClock.ringing() && y > 55 && y < 120 &&
               millis() - downSince > 500 && millis() - lastRepeat > 120) {
      lastRepeat = millis();                    // hold - / + on hour and minute
      settingsTouched = millis();
      tapAlarmSettings(settings, x, y);
    }
    wasDown = true;
    lastTouch = millis();
  } else if (wasDown && millis() - lastTouch > 80) {
    wasDown = false;
    if (wifiPress) {
      wifiPress = false;
      WifiPage::Ask ask = wifiPage.release();
      if (ask == WifiPage::CLOSE) { netWifiClose(); screen = CLOCK; }
      else netWifiDo(wifiPage, ask);
    }
  }
  if (screen == WIFI) netWifiLoop(wifiPage);

  if (header.synced) {
    time_t t = (time_t)now;
    struct tm l;
    localtime_r(&t, &l);
    bool wasRinging = alarmClock.ringing();
    if (alarmClock.update(settings, (long long)t, l)) saveSettings();   // one-time alarm is used up
    if (alarmClock.ringing() != wasRinging) {
      demo.stop(director);
      applyBacklight();
    }
  }
  soundAlarm();

  static uint32_t lastFrame = millis();
  uint32_t ms = millis();
  if (demo.active()) demo.update(director, (ms - lastFrame) / 1000.0);
  else if (header.synced) {
    director.hold = partyAt(nowSeconds()) >= 0;
    director.update(nowSeconds());
  }
  lastFrame = ms;

  if (screen != CLOCK && !(screen == WIFI && wifiPage.busy()) &&
      millis() - settingsTouched > (screen == WIFI ? 180000 : 60000)) {   // forgotten: back to the clock
    if (screen == WIFI) netWifiClose();
    screen = CLOCK;
    saveSettings();
    kitSave();
  }
  if (previewUntil && (int32_t)(millis() - previewUntil) >= 0) applyBacklight();

  if (millis() - lastSecond >= 1000) {
    lastSecond = millis();
    time_t t = (time_t)now;
    struct tm l;
    localtime_r(&t, &l);
    if (header.synced) {
      strftime(header.date, sizeof header.date, "%a %d %b %Y", &l);
      header.sky = skyAt((long long)t);
    }
    if (header.status[0] && millis() - statusSince > 6000) header.status[0] = 0;
    if (!header.synced && !header.status[0])
      strlcpy(header.status, !netHasWifi() ? "Tap the screen to set up Wi-Fi"
              : !header.online && millis() > 25000 ? "No Wi-Fi. Tap to choose a network" : "Waiting for time...",
              sizeof header.status);
    else if (header.synced && !strcmp(header.status, "Waiting for time..."))
      header.status[0] = 0;
    applyBacklight();
  }
  renderFrame();
}
