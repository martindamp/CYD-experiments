# Soccer Clock

Four footballers play the time into place on the CYD (ESP32-2432S028R). Every segment is a row of
footballs lying on the pitch. Each minute the players run out from the goals and kick the balls to
where the new time needs them.

![Day](docs/day.png)
![Changing 09:59 to 10:00](docs/change.gif)

- **Your team.** Shirt, second colour, pattern, shorts and socks can be changed on the device or from
  your phone. The stand, boards and confetti follow. Default: Vejle Boldklub, red and white.
- **News on the boards**, for any club: last result, next match, top of the table and headlines. Choose
  your club on the clock's web page; it fills in name, colours and logo too.
- **Your logo** in the centre circle, and large at every goal celebration. Until you upload one, a
  shield with the club's initials is shown.
- **Zoom.** Between the changes the camera is close: only the digits, the grass and the supporters. It zooms
  out to show the whole pitch when the players go to work, and back in afterwards.
- **Two goals**, one at each end, with two players in front of each. Balls that are not needed are shot
  into a goal; missing balls are fetched out of one.
- **On time.** The last ball lands at :00. **Every full hour is a goal**, with confetti.
- **Day and night** follow the real sun at `SITE_LAT`/`SITE_LON` in `src/board.h`.
- **Danish time** with daylight saving (`TZ_RULE` in `src/board.h`).
- **Alarm**: tap the scoreboard on the stand. A referee's whistle on the speaker connector (GPIO 26), if an
  8 ohm speaker is plugged in.
- **Tap** the clock: all balls roll into the goals and the digits are built again. **Tap the date** for a fast tour.
- **Wi-Fi**: gear, then WI-FI. Choose a network and type the password on the display; no computer needed. The old
  network is kept until the new one works. (The web flasher can set it too.) 2.4 GHz only.
- **Updates** over the air: gear, then UPDATE.

Flash it: <https://martindamp.github.io/CYD-experiments/soccer-clock/>

![Wi-Fi page](docs/wifi.png) ![Password](docs/wifi-password.png)

## Colours and logo

Tap the gear (bottom right), then TEAM. Colours can be changed right there. For the logo and club name, open the
address shown on that page (or <http://soccer-clock.local>) on a phone or computer on the same Wi-Fi.
A preview shows a player in the chosen kit, and the main colours of the logo can be picked with one tap.
The browser scales the picture and can remove a plain background. The logo is stored on the clock only.
The page has no password: anybody on your Wi-Fi can use it.

![Team page](docs/team.png)

The case for [crew-clock](../crew-clock/case/) fits this clock too.

## Club news

The clock fetches the news every hour (every 20 minutes after a match) and needs no account.

- Matches and tables: [TheSportsDB](https://www.thesportsdb.com), free key. It covers the league, and the
  table is the top 5. Cup matches show up when they are the next match or the last home match.
- Headlines: a Bing News search for the club, in the language you choose. For personal use only.

If your club is not in TheSportsDB, fill in name, colours and logo yourself; the headlines still work.

## Test on a PC

`tools/sim/render.sh` (g++, Python 3, Pillow) simulates every minute of a day and both daylight saving
switches, checks that each change is finished on time that players run at a natural speed and stay on the pitch, and
renders the pictures in `docs/`.
