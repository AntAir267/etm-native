#!/bin/bash
# frame_rate = uncapped in real time (the other checks run on the test clock, which can't see a wait):
# levels on foot, one driving and an in-engine cut scene, hidden, no vsync. The drawn rate must reach what the limit allows, the
# game itself must still run 60 updates a second, driving must stay at 30, and frame_rate = 60 near 60
# (the game's own wait there, Sleep(0) until 1/60 s, overshoots: 57.9 a second, DESIGN.md 2026-12-22).
#   tests/realtime.sh [--renderer R] [--aa MODE] [--res WxH] [--out DIR]
# (run it with little else going on: a busy PC draws fewer frames)
cd "$(dirname "$0")/.."
renderer=vulkan aa=4x res=1280x800 out=work/realtime
while [ $# -gt 0 ]; do case "$1" in
    --renderer) renderer=$2; shift 2 ;; --aa) aa=$2; shift 2 ;; --res) res=$2; shift 2 ;; --out) out=$2; shift 2 ;;
    *) echo "usage: $0 [--renderer R] [--aa MODE] [--res WxH] [--out DIR]"; exit 2 ;; esac; done
[ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}${SDL_VIDEODRIVER:-}" ] || export SDL_VIDEODRIVER=offscreen
rm -rf "$out"; mkdir -p "$out"
fail=0
run() {     # run NAME LEVEL FRAME_RATE LIMIT LEAST MOST [LEAST UPDATES]: drawn frames a second
    local d=$out/$1; mkdir -p "$d/user"; printf 'resolution = %s\n' "$res" > "$d/user/options.txt"
    ( cd "$d" && DXVK_SHADER_CACHE_PATH="$PWD" ETM_LEVEL=$2 ETM_LEVEL_SKIP=1 ETM_REALTIME=1 timeout -s KILL 150 "$OLDPWD/build/etm" \
        --hidden --user user --option renderer=$renderer --option antialiasing=$aa --option frame_rate=$3 \
        --option frame_limit=$4 --option vsync=off --seconds 60 > log.txt 2>&1 )
    # "rate: D drawn, U updates in S s" every 5 s of play (runtime/port_etm.c); the first two are the level settling
    awk -v n="$1" -v lo="$5" -v hi="$6" -v ulo="${7:-59}" '/rate: .* drawn/ { if (++k > 2) { for (i = 1; i <= NF; i++) { if ($(i+1) == "drawn,") d += $i;
            if ($(i+1) == "updates") u += $i; if ($(i-1) == "in") s += $i } } }
        END { if (!s) { print n ": FAIL: no rates logged"; exit 1 }
              ok = d / s >= lo && d / s <= hi && u / s >= ulo && u / s <= 61
              printf "%s: %s: %.1f drawn, %.2f updates a second over %.0f s (drawn %d to %d wanted, updates %d to 61)\n", n, ok ? "ok" : "FAIL", d / s, u / s, s, lo, hi, ulo
              exit !ok }' "$d/log.txt" || fail=1
    grep -h "FATAL" "$d/log.txt" && fail=1
}
run foot_170 1.0 uncapped 170 150 171
run lobby_170 1.10 uncapped 170 150 171
run foot_free 1.0 uncapped 1000 171 1001
run foot_60 1.0 60 off 55 61 57
run drive 2.0 uncapped 170 28 31 58
run drive_60 2.0 60 off 28 31 58
run scene 17.20 uncapped 170 150 171
echo "verdict: $([ $fail = 0 ] && echo ok || echo FAIL)"
exit $fail
