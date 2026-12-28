# Soccer Clock stadium case

A small stadium with one long side left open. You look in over the pitch, and the display is the big
screen on the other side. 196 x 129 x 114 mm, the screen leans back 15 degrees.

![The stadium, assembled and in parts](preview.png)

**Not printed yet:** the fit is only checked in the CAD model and in the slicer. Do the test print first.

| File | Use |
|---|---|
| `stadium-case.3mf` | all 13 parts, each lying as it should be printed (let the slicer arrange them) |
| `stl/` | the same parts, one file each |
| `stadium-case.sc` | SolidCraft source |
| `stadium-case.step` | for other CAD programs |
| `build_steps.py` | writes the steps that build the design in SolidCraft, with the main sizes at the top |

## Print

No supports, 0.2 mm layers, bed of at least 200 x 130 mm. Every part has one colour. Times and weights are
PrusaSlicer's estimates with 3 perimeters and 15 % infill.

| Colour | Parts | About |
|---|---|---|
| green | `base` | 6 h, 54 g |
| club colour | `stand-left`, `stand-right`, `tier` | 6 h 40 min, 68 g |
| dark | `screen-house`, `back-cover` | 11 h 20 min, 118 g |
| white | `lines`, 2 x `goal`, 2 x `roof`, 2 x `floodlight` | 2 h, 14 g |

- Give the two stands a 4 mm brim: they are tall and stand on thin walls.
- The goals are small and flat, with a net of 0.6 mm strings: print them slowly.
- `lines` is only 0.8 mm thick. It is pressed into the grooves in the pitch.
- **Test print:** `goal-left`, `lines` and `base` (stopped at 5 mm) show whether goal and lines fit the pitch. For the click, print
  `roof-left` and `stand-left`. If a click is too tight or too loose, change `TONGUE` in `build_steps.py`.

## Board

Made for the ESP32-2432S028R with two USB ports, with the same measurements as the
[crew-clock case](../../crew-clock/case/README.md): holes 78.5 x 42 mm apart, glass 4 mm above the board,
USB-C on the right seen from the front. Other revisions may differ, so measure first.

## Assembly

1. Press the lines into the pitch and the goals into their slots.
2. Lay the low tier behind the pitch, then click the two stands down over the tongues. They hold the tier.
3. Plug in the USB cable, screw the board into the screen house with 4 x M3x6, and click the house down behind the stands.
4. Lead the cable out through the notch and click the back cover on, bottom first.
5. Click the roofs on and push the floodlights into the slots on top.

To open the back, press the two clicks on top of the house in and tilt the cover out. The cover has a seat for a
40 mm round speaker (`SPEAK`), with two screw posts for a clamp (not designed yet).
