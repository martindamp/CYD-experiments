#!/bin/bash
# Test every minute change on a PC and render screenshots -> docs/. Needs g++, python3 + Pillow.
set -e
cd "$(dirname "$0")"
rm -rf out; mkdir -p out ../../docs
g++ -std=gnu++17 -O2 -w -Imock -I../../src -o out/sim sim.cpp
pids=()
for part in c s d n; do ./out/sim $part & pids+=($!); done
for p in "${pids[@]}"; do wait "$p"; done
cat > out/pictures.py <<'PY'
import glob
from multiprocessing import Pool
from PIL import Image
big = lambda p: Image.open(p).resize((640, 480), Image.NEAREST)
for n in ('day', 'dusk', 'night'): big('out/s_%s.ppm' % n).save('../../docs/%s.png' % n)
for n in ('settings', 'team', 'alarm', 'ringing', 'wifi', 'wifi-password'): big('out/%s.ppm' % n).save('../../docs/%s.png' % n)
def film(job):
    k, name = job
    f = [big(p).convert('P', palette=Image.ADAPTIVE, colors=64) for p in sorted(glob.glob('out/%s*.ppm' % k))[::2]]
    f[0].save('../../docs/%s.gif' % name, save_all=True, append_images=f[1:], duration=100, loop=0)
if __name__ == '__main__':
    with Pool(2) as pool: pool.map(film, (('d', 'change-day'), ('n', 'change')))
    print('Wrote docs/')
PY
python3 out/pictures.py
