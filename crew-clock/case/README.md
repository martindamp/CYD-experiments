# Crew Clock case

A bedside case shaped like a small site container, 164 x 72 x 70 mm. The screen leans back 20
degrees, the USB-C plug is hidden inside, and the back cover has a grille and a seat for a speaker.

![Case, front and open back](preview.png)

**Not printed yet:** the fit is only checked in the CAD model. Do the test print below first.

| File | Use |
|---|---|
| `crew-clock-case.3mf` | both parts, lying as they should be printed |
| `case.stl`, `cover.stl` | the same parts, one file each |
| `crew-clock-case.sc` | SolidCraft source |
| `crew-clock-case.step` | for other CAD programs |

## Board

Made for the ESP32-2432S028R with two USB ports (USB-C in use, on the right seen from the front):
holes 78.5 x 42 mm apart, glass 4 mm above the board, 25 mm from the board edge to where the
cable can bend. Other revisions may differ, so measure first.

## Print

- No supports, case front face down, 0.2 mm layers. Needs a bed of at least 164 x 90 mm.
- Test print: cut the case at 8 mm height in the slicer and print only the bottom piece. It has
  the window and the screw posts, so the screen and holes can be checked.

## Parts and assembly

- 4 x M3x6 (board), 4 x M3x12 countersunk (cover), 4 stick-on rubber feet, 10 mm.
- Plug the USB cable in before screwing the board in, and lead it out through the notch in the
  cover. A cable tie just inside the cover keeps a tug off the USB port.
- Optional weight (nuts, coins) goes between the ribs on the floor. Fix it so it can't touch the board.
- The speaker seat fits a 40 mm round speaker, with two screw posts for a clamp (not designed yet).
  It plugs into `SPEAK`.
