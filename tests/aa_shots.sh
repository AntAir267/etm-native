#!/bin/bash
# Anti-aliasing (option antialiasing; DESIGN.md "Anti-aliasing"): the same deterministic hidden frames
# drawn off and 4x, by both renderers, in the lobby route and in levels (on foot with Focus held,
# driving, the hovercraft). Checks, per picture:
#   - off against 4x: menus and films identical; a 3D frame changed (at least 0.05 % of its pixels: it
#     did something), but only at edges: no 16x16 block whose mean is more than 24 levels off (something
#     missing, or drawn in the wrong order, changes whole blocks);
#   - the memory and draw-stream hashes the same off and 4x (the game never notices);
#   - 4x by our renderer against 4x by DXVK: tests/vk_compare.sh's limits, but for a picture that is over
#     them with antialiasing off too.
# With --old ETM (an earlier build): its pictures against this one's with antialiasing off: identical.
#   tests/aa_shots.sh [--out DIR] [--old ETM] [--jobs N]
cd "$(dirname "$0")/.."
export WAYLAND_DISPLAY=${WAYLAND_DISPLAY:-wayland-0} XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-/run/user/$(id -u)}
out=work/aa old= jobs=4
while [ $# -gt 0 ]; do
    case "$1" in
    --out) out=$2; shift 2 ;;
    --old) old=$(realpath "$2"); shift 2 ;;
    --jobs) jobs=$2; shift 2 ;;
    *) echo "unknown argument $1"; exit 2 ;;
    esac
done
rm -rf "$out"; mkdir -p "$out" work
out=$(realpath "$out")
exec 9> work/ab.lock; flock 9
lobby_keys="1200:RETURN,1400:DOWN,1430:RETURN,1700:RETURN,2000:ESCAPE,2200:RETURN,2700:RETURN,3200:RETURN,4000:RETURN,4300:RETURN,4600:RETURN"
two_d="1100 1380 1900"
run() {     # run NAME ETM RENDERER AA SCENE
    local d=$out/$5/$1
    mkdir -p "$d/user"
    printf 'resolution = 1280x720\n' > "$d/user/options.txt"
    local e=(DXVK_SHADER_CACHE_PATH="$d")
    case "$5" in
    lobby) e+=(ETM_KEYS="$lobby_keys" ETM_SHOT=1100,1380,1900,2700,3500,4700,5600,6500); set -- "$@" --frames 6510 ;;
    foot-*) e+=(ETM_LEVEL="${5#*-}" ETM_LEVEL_SKIP=1 ETM_LEVEL_FRAMES=620 ETM_SHOT=+150,+320,+400,+480,+600
                ETM_PAD="+160:LY=-32000*100,+300:LT=32000*220,+340:RT=32000*40,+420:Y*10") ;;
    *) e+=(ETM_LEVEL="${5#*-}" ETM_LEVEL_SKIP=1 ETM_LEVEL_FRAMES=460 ETM_KEYS=+60:LCTRL ETM_SHOT=+30,+150,+300,+450
           ETM_PAD="+100:A*360,+300:LX=-20000*60") ;;
    esac
    ( cd "$d" && env "${e[@]}" timeout -s KILL 900 "$2" --test --hidden --user user --option renderer=$3 \
        --option antialiasing=$4 --hash hash.txt --hash-every 10 "${@:6}" > log.txt 2>&1; echo "exit $?" >> log.txt )
}
scenes=(lobby foot-1.0 drive-2.0 hover-15.0)
n=0
for s in "${scenes[@]}"; do
    for r in dxvk vulkan; do
        for a in off 4x; do
            run ${r}_$a "$PWD/build/etm" $r $a $s &
            n=$((n + 1)); [ $n -ge "$jobs" ] && { wait -n; n=$((n - 1)); }
        done
        [ -n "$old" ] && { run ${r}_old "$old" $r off $s &
            n=$((n + 1)); [ $n -ge "$jobs" ] && { wait -n; n=$((n - 1)); }; }
    done
done
wait
fail=0
{
for s in "${scenes[@]}"; do
    for r in dxvk vulkan; do
        o=$out/$s/${r}_off a=$out/$s/${r}_4x
        echo "== $s, $r: $(tail -1 "$o/log.txt") / $(tail -1 "$a/log.txt"); $(grep -ho 'antialiasing 4x: .*' "$a/log.txt" | sort -u | tr '\n' ';' | cut -c1-300)"
        bad=$(grep -h 'FATAL\|Segmentation' "$o/log.txt" "$a/log.txt" | head -3)
        [ -z "$bad" ] || { echo "   $bad"; fail=1; }
        if [ -s "$o/hash.txt" ] && cmp -s <(cut -d' ' -f1,3,4 "$o/hash.txt") <(cut -d' ' -f1,3,4 "$a/hash.txt"); then
            echo "   hashes the same ($(wc -l < "$o/hash.txt"))"
        else echo "   hashes DIFFER (or none)"; fail=1; fi
        [ -z "$old" ] || cmp -s <(cut -d' ' -f1,3,4 "$o/hash.txt") <(cut -d' ' -f1,3,4 "$out/$s/${r}_old/hash.txt") ||
            { echo "   hashes DIFFER from the old build's"; fail=1; }
        ls "$o"/user/shot_*.png > /dev/null 2>&1 || { echo "   no pictures"; fail=1; continue; }
        for f in "$o"/user/shot_*.png; do
            x=${f##*/shot_}; x=${x%.png}; g=$a/user/shot_$x.png
            [ -e "$g" ] || { echo "   $x: missing"; fail=1; continue; }
            pct=$(compare -metric AE -fuzz 1% "$f" "$g" null: 2>&1 | awk '{printf "%.3f", 100 * $1 / (1280 * 720)}')
            block=$(convert "$f" "$g" -compose difference -composite -filter box -resize 6.25% \
                    -format '%[fx:255*max(maxima.r,max(maxima.g,maxima.b))]' info:)
            flat=0
            [ $s = lobby ] && case " $two_d " in *" $x "*) flat=1 ;; esac
            v=$(awk -v p="$pct" -v b="$block" -v t=$flat 'BEGIN { print (t ? p == 0 : p >= 0.05 && b <= 24) ? "ok" : "FAIL" }')
            [ "$v" = ok ] || fail=1
            printf '   %-6s %-4s %8s %% changed, worst block %5.1f levels%s\n' "$x" "$v" "$pct" "$block" "$([ $flat = 1 ] && echo '  (2D: none allowed)')"
            if [ -n "$old" ]; then
                ae=$(compare -metric AE "$f" "$out/$s/${r}_old/user/shot_$x.png" null: 2>&1 | cut -d' ' -f1)
                [ "$ae" = 0 ] || { echo "          off against the old build: $ae pixels DIFFER"; fail=1; }
            fi
        done
    done
    echo "== $s: 4x, ours against DXVK"
    export TWO_D="$([ $s = lobby ] && echo "$two_d")"
    if ! tests/vk_compare.sh "$out/$s/dxvk_4x/user" "$out/$s/vulkan_4x/user" > "$out/$s/4x.txt"; then
        # (a picture over the limits with antialiasing off too is the two renderers' own difference: the
        # lobby's 4700 on NVIDIA, Ghost's collar, two layers of cloth at nearly the same depth)
        tests/vk_compare.sh "$out/$s/dxvk_off/user" "$out/$s/vulkan_off/user" > "$out/$s/off.txt"
        for x in $(awk '$2 != "ok" { print $1 }' "$out/$s/4x.txt" | tr -d ':'); do
            grep -q "^$x .*FAIL" "$out/$s/off.txt" && echo "   ($x: over the limits with antialiasing off too: $(grep "^$x " "$out/$s/off.txt"))" || fail=1
        done
    fi
    cat "$out/$s/4x.txt"
done
echo "verdict: $([ $fail = 0 ] && echo ok || echo FAIL)"
} 2>&1 | tee "$out.txt"
grep -q '^verdict: ok' "$out.txt"
