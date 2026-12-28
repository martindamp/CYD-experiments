// Settings and the settings screen (hardware-free, also runs in tools/sim).
#pragma once
#include <stdint.h>
#include <time.h>
#include "canvas.h"
#include "kit.h"

enum DimMode : uint8_t { DIM_CLOCK, DIM_SUN, DIM_OFF };
enum ThemeMode : uint8_t { THEME_AUTO, THEME_DAY, THEME_NIGHT };
enum ColorMode : uint8_t { COLOR_SOFT, COLOR_NORMAL, COLOR_VIVID };

struct Settings {
  uint8_t brightDay = 10, brightNight = 4;     // levels 1..10
  uint8_t dim = DIM_CLOCK, theme = THEME_AUTO, color = COLOR_NORMAL;
  uint8_t flip = 0;                            // picture turned 180 degrees
  uint8_t alarmOn = 0, alarmHour = 7, alarmMin = 0, alarmDays = 0, sound = 1;
  void sanitize();                             // clamp values read from storage
};

uint8_t backlightDuty(int level);              // PWM duty for a level 1..10
bool isDimmed(const Settings& s, int hour, float daylight);

enum SettingsAction { ACT_NONE, ACT_CHANGED, ACT_PREVIEW_DAY, ACT_PREVIEW_NIGHT, ACT_UPDATE, ACT_DONE,
                      ACT_ALARM, ACT_TEST, ACT_BACK, ACT_STOP, ACT_SNOOZE, ACT_TEAM, ACT_WIFI };

void drawSettings(Canvas& c, const Settings& s, const char* info);
SettingsAction tapSettings(Settings& s, int x, int y);

enum AlarmDays : uint8_t { DAYS_ALL, DAYS_WEEK, DAYS_WEEKEND, DAYS_ONCE };

class Alarm {
public:
  static constexpr int SNOOZE_S = 9 * 60, GIVE_UP_S = 10 * 60;
  // Call often. Starts ringing at the set time; a one-time alarm switches itself off and
  // returns true so the caller can save that.
  bool update(Settings& s, long long epoch, const struct tm& local);
  void test(long long epoch) { since = epoch; on = true; }
  void stop() { on = false; snoozeAt = 0; }
  void snooze(long long epoch) { on = false; snoozeAt = epoch + SNOOZE_S; }
  bool ringing() const { return on; }

private:
  bool on = false;
  long long since = 0, snoozeAt = 0, firedMinute = -1;
};

void drawAlarmSettings(Canvas& c, const Settings& s);
SettingsAction tapAlarmSettings(Settings& s, int x, int y);
void drawRinging(Canvas& c, const char* hhmm, bool flash);
SettingsAction tapRinging(int x, int y);

// The team page: kit colours here; name and logo on the clock's own web page (`address`).
void drawTeam(Canvas& c, const Kit& k, const char* address, const uint8_t* logo, double now);
SettingsAction tapTeam(Kit& k, int x, int y);

// Soft / vivid colours: changes a finished strip of byte-swapped RGB565 pixels.
void colorFilter(uint16_t* buf, int n, uint8_t mode);
