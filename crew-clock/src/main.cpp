// CREW CLOCK on the CYD: TFT_eSPI at 80 MHz, frame rendered in 320x40 strips with
// double-buffered DMA (same pipeline as space-game).
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <SPI.h>
#include <XPT2046_Touchscreen.h>
#include <sys/time.h>
#include "board.h"
#include "crew.h"
#include "net.h"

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
static uint32_t            statusSince = 0;

static uint16_t stripBuf[2][SCR_W * STRIP_H];   // static = DMA capable

static double nowSeconds() {
  timeval tv;
  gettimeofday(&tv, nullptr);
  return tv.tv_sec + tv.tv_usec / 1e6;
}

static void renderFrame() {
  double now = demo.active() ? demo.clock() : nowSeconds();
  double anim = millis() / 1000.0;              // blinking/walking, independent of NTP
  Header shown = header;
  if (demo.active()) {                          // made-up time: say so on screen
    shown.sky = demo.sky();
    shown.synced = true;
    strlcpy(shown.status, "TEST", sizeof shown.status);
  }
  Pose pose[COLUMNS];
  for (int i = 0; i < COLUMNS; i++) pose[i] = director.col[i].pose(now);
  for (int y = 0, k = 0; y < SCR_H; y += STRIP_H, k ^= 1) {
    Canvas c; c.attach(stripBuf[k], 0, y, SCR_W, STRIP_H);
    drawScene(c, pose, shown, anim);
    tft.pushImageDMA(0, y, SCR_W, STRIP_H, stripBuf[k]);
  }
}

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
  return true;
}

void setup() {
  Serial.begin(115200);
  tft.init();
  tft.setRotation(1);
  tft.setSwapBytes(false);
  tft.initDMA();
  tft.fillScreen(TFT_BLACK);
  tft.startWrite();

  ledcSetup(0, 5000, 8);                        // backlight PWM (after tft.init)
  ledcAttachPin(BL_PIN, 0);
  ledcWrite(0, BL_DAY);

  touchSPI.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS);
  touch.begin(touchSPI);
  touch.setRotation(1);

  netSetup("cyd-crew-clock", FW_VERSION_SEM, showStatus);
  Serial.printf("CREW CLOCK v%s\n", FW_VERSION_SEM);
}

void loop() {
  static bool wasDown = false;
  static uint32_t lastTouch = 0, lastSecond = 0;
  netLoop();

  double now = nowSeconds();
  header.synced = now > 1700000000;
  header.online = netOnline();

  int x, y;
  if (touchedNow(x, y)) {
    if (!wasDown) {
      if (x < 110 && y < 45) {                  // invisible test button on the date
        if (demo.active()) demo.stop(director);
        else demo.start(director, now);
      } else if (x > 250 && y < 45) {
        demo.stop(director);
        netCheckAndUpdate(FW_VERSION_SEM);
      } else if (header.synced && !demo.active()) {
        director.rebuild(now);
      }
    }
    wasDown = true;
    lastTouch = millis();
  } else if (wasDown && millis() - lastTouch > 80) {
    wasDown = false;
  }

  static uint32_t lastFrame = millis();
  uint32_t ms = millis();
  if (demo.active()) demo.update(director, (ms - lastFrame) / 1000.0);
  else if (header.synced) director.update(nowSeconds());
  lastFrame = ms;

  if (millis() - lastSecond >= 1000) {
    lastSecond = millis();
    time_t t = (time_t)now;
    struct tm l;
    localtime_r(&t, &l);
    if (header.synced) {
      strftime(header.date, sizeof header.date, "%a %d %b %Y", &l);
      header.sky = skyAt((long long)t);
      ledcWrite(0, l.tm_hour >= 22 || l.tm_hour < 7 ? BL_NIGHT : BL_DAY);
    }
    if (header.status[0] && millis() - statusSince > 6000) header.status[0] = 0;
    if (!header.synced && !header.status[0])
      strlcpy(header.status, netHasWifi() ? "Waiting for time..." : "Set Wi-Fi in the web flasher",
              sizeof header.status);
    else if (header.synced && !strcmp(header.status, "Waiting for time..."))
      header.status[0] = 0;
  }
  renderFrame();
}
