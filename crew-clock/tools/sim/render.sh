#!/bin/bash
# Test every minute change on a PC and render screenshots -> docs/. Needs g++, python3 + Pillow.
set -e
cd "$(dirname "$0")"
rm -rf out; mkdir -p out ../../docs
g++ -std=gnu++17 -O2 -w -Imock -I../../src -o out/sim sim.cpp
./out/sim
python3 - <<'PY'
import glob
from PIL import Image
frames = [Image.open(p).resize((640, 480), Image.NEAREST) for p in sorted(glob.glob('out/f*.ppm'))]
frames[0].save('../../docs/idle.png')
frames[len(frames) * 11 // 20].save('../../docs/working.png')
frames[-1].save('../../docs/done.png')
for n in ('night', 'dusk', 'day'):
    Image.open('out/s_%s.ppm' % n).resize((640, 480), Image.NEAREST).save('../../docs/%s.png' % n)
Image.open('out/settings.ppm').resize((640, 480), Image.NEAREST).save('../../docs/settings.png')
for n in ('alarm', 'ringing'):
    Image.open('out/%s.ppm' % n).resize((640, 480), Image.NEAREST).save('../../docs/%s.png' % n)
day = [Image.open(p).resize((640, 480), Image.NEAREST) for p in sorted(glob.glob('out/d*.ppm'))]
day = [f.convert('P', palette=Image.ADAPTIVE, colors=96) for f in day[::2]]
day[0].save('../../docs/change-day.gif', save_all=True, append_images=day[1:], duration=100, loop=0)
small = [f.convert('P', palette=Image.ADAPTIVE, colors=64) for f in frames[::2]]
small[0].save('../../docs/change.gif', save_all=True, append_images=small[1:], duration=100, loop=0)
print('Wrote docs/')
PY
