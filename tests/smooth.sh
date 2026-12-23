#!/bin/bash
# Characters move on every drawn frame with frame_rate = uncapped, not only when the game updates: at 165 a
# second of the test clock, each blended character's log lines (ETM_LOG_SKIN, runtime/interp_game.c) must come
# on every frame, and the bone be drawn where the frame's place between the last two updates puts it.
#   tests/smooth.sh [--out DIR]      (a cut scene and the lobby, side by side; about a minute)
cd "$(dirname "$0")/.."
out=work/smooth
[ "${1:-}" = --out ] && out=$2
[ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}${SDL_VIDEODRIVER:-}" ] || export SDL_VIDEODRIVER=offscreen
rm -rf "$out"; mkdir -p "$out"
for s in 17.20 1.10; do
    d=$out/$s; mkdir -p "$d/user"; printf 'resolution = 640x480\n' > "$d/user/options.txt"
    ( cd "$d" && DXVK_SHADER_CACHE_PATH="$PWD" ETM_LOG_SKIN=1 ETM_TEST_FPS=165 ETM_LEVEL=$s ETM_LEVEL_SKIP=1 ETM_LEVEL_FRAMES=900 \
        ETM_PAD="+100:LY=-32000*300" timeout -s KILL 300 "$OLDPWD/build/etm" --test --hidden --user user \
        --option renderer=vulkan --option frame_rate=uncapped > log.txt 2>&1 ) &
done
wait
python3 -I - "$out" <<'P'
import sys, re
bad = 0
for s in ('17.20', '1.10'):
    who, first = {}, None
    for l in open('%s/%s/log.txt' % (sys.argv[1], s), errors='replace'):
        m = re.search(r'skin (\d+) (\w+) (\w+) update (\d+) blend ([\d.]+): (\S+) (\S+) (\S+) to (\S+) (\S+) (\S+) drawn (\S+) (\S+) (\S+)', l)
        if m:
            v = [float(x) for x in m.groups()[4:]]
            who.setdefault(m[3], {})[int(m[1])] = (m[2], int(m[4]), v)
    n = missing = off = uneven = 0
    for ch, fr in who.items():
        last = None
        for f in sorted(fr):
            how, up, v = fr[f]
            n += 1
            if any(abs(v[1 + k] + (v[4 + k] - v[1 + k]) * v[0] - v[7 + k]) > 0.01 for k in range(3)):
                off += 1
            if last is not None and f - last[0] > 1 and up - last[1] <= 1:
                missing += f - last[0] - 1          # (frames between that drew the latest pose)
            if last is not None and f - last[0] == 1 and abs(up + v[0] - last[1] - last[2] - 60 / 165) > 0.01:
                uneven += 1
            last = (f, up, v[0])
    ok = n > 500 and missing <= n // 100 and not off and uneven <= n // 100
    bad |= not ok
    print('%s: %s: %d characters, %d blended draws, %d frames missed, %d off their place, %d uneven steps'
          % (s, 'ok' if ok else 'FAIL', len(who), n, missing, off, uneven))
print('verdict:', 'FAIL' if bad else 'ok')
sys.exit(bad)
P
