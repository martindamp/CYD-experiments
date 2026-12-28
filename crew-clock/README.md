# Crew Clock

Four tiny workers climb ladders and rebuild a seven-segment clock every minute on the CYD
(ESP32-2432S028R). Bars are moved from where they are no longer needed to where they are,
fetched from the floor hatch when more are needed, and dropped back when there are too many.

![Night](docs/night.png)
![Day](docs/day.png)

- **Day and night.** Construction site with crane, moon and stars after dark; sun and green hills by
  day, following the real sun at `SITE_LAT`/`SITE_LON` in `src/board.h`.
- **Teamwork.** Spare bars are thrown from one digit to another, relayed neighbour by neighbour, and
  an idle worker fetches bars for a busy one. They cheer together when the time is built.
- **One worker per digit.** Worker, ladder and bar never leave their column, so they cannot overlap; only thrown bars cross over.
- **On time.** Work starts early enough (at most about 12 s) that the new digits are up at :00.
- **Danish time** with daylight saving (`TZ_RULE` in `src/board.h`).
- **Wi-Fi** is set in the web flasher (Improv). **Updates** over the air: gear, then UPDATE.
- **Hidden test button:** tap the date (top left) for a fast tour of the animations, day and night;
  tap again to stop.
- **Tap** the clock to rebuild it. Night dimming is set in the settings.
- **Settings** (gear, top right): day and night brightness, when to dim, scenery (follows the sun /
  day / night), colours (soft / normal / vivid), flip the screen. Saved on the device.
- **Alarm**: tap the site container between the hours and minutes (it says ALARM ON / OFF),
  or gear, then ALARM. Set time, repeat (every day / weekdays / weekend / once). The screen
  flashes until STOP or SNOOZE (9 min), at most 10 minutes. Also beeps on the speaker connector
  (`SPEAK`, GPIO 26) if an 8 ohm speaker is plugged in.

Flash it: <https://martindamp.github.io/CYD-experiments/crew-clock/>

## Case

A 3D-printable bedside case with room for a speaker is in [`case/`](case/).

![Case](case/preview.png)

## Test on a PC

`tools/sim/render.sh` (g++, Python 3, Pillow) simulates every minute of a day and both daylight
saving switches, checks that each change is finished on time and that nothing leaves its column,
and renders the pictures in `docs/`.

## Credit

The idea comes from [SegmentCrew](https://github.com/pcupit/SegmentCrew) by pcupit (MIT).
This is a separate implementation.
