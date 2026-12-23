#!/bin/bash
# The built-in pipeline list (data/vk_pipelines.txt, runtime/vk_d3d9.c plist_builtin): every load point of
# the game's level table started and played for a while with our Vulkan renderer, hidden, a moving scripted
# input by kind (walk, shoot, Focus; drive; aim and fire), and the pipelines each run made (its user folder's
# vk_pipelines.bin) merged with the list there is. The built-in list is off in these runs (ETM_VK_PLIST_BUILTIN=0).
#   tests/vk_plist.sh [--frames N] [--jobs N] [--out DIR] [--merge-only] [EXTRA.bin ...]   (900, 4, work/plist)
cd "$(dirname "$0")/.."
export WAYLAND_DISPLAY=${WAYLAND_DISPLAY:-wayland-0} XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-/run/user/$(id -u)}
frames=900 jobs=4 out=work/plist only=0 more=()
while [ $# -gt 0 ]; do
    case "$1" in
    --frames) frames=$2; shift 2 ;;
    --jobs) jobs=$2; shift 2 ;;
    --out) out=$2; shift 2 ;;
    --merge-only) only=1; shift ;;
    *) more+=("$1"); shift ;;
    esac
done
mkdir -p "$out" work; out=$(realpath "$out"); etm=$PWD/build/etm
if [ $only = 0 ]; then
    exec 9> work/ab.lock; flock 9
    ./build/etm --test --user "$out/list_user" --hidden --list-levels > "$out/list.txt" 2>/dev/null
    k=0
    while read -r entry kind; do
        d=$out/$entry; rm -rf "$d"; mkdir -p "$d/user"
        case "$kind" in
        driving*|*pilot*) pad="+100:A*700,+250:LX=-20000*60,+400:LX=20000*60,+550:RT=32000*100" ;;
        *gunner*) pad="+100:LX=32000*100,+220:RT=32000*300,+300:LX=-32000*200" ;;
        *) pad="+100:LY=-32000*200,+320:LT=32000*150,+340:RT=32000*100,+500:Y*10,+540:B*10,+580:LY=-32000*250,+700:RT=32000*60" ;;
        esac
        ( cd "$d" && env ETM_LEVEL="$entry" ETM_LEVEL_SKIP=1 ETM_LEVEL_FRAMES="$frames" ETM_PAD="$pad" ETM_VK_PLIST_BUILTIN=0 \
            DXVK_SHADER_CACHE_PATH="$d" timeout -s KILL 600 "$etm" --test --hidden --user user --option renderer=vulkan \
            --frames 20000 > log.txt 2>&1; echo "exit $?" >> log.txt ) &
        k=$((k + 1)); [ $k -ge "$jobs" ] && { wait -n; k=$((k - 1)); }
    done < <(grep -oE '^ *[0-9]+\.[0-9]+ .*' "$out/list.txt" | grep -v 'no file)' | awk '{ e = $1; $1 = ""; print e, tolower($0) }')
    wait
fi
echo "runs: $(ls -d "$out"/*/log.txt | wc -l), ended well: $(grep -l '^exit 0' "$out"/*/log.txt | wc -l), with a list: $(ls "$out"/*/user/vk_pipelines.bin 2>/dev/null | wc -l)"
grep -L '^exit 0' "$out"/*/log.txt | head
${PY:-python3} third_party/antistatic/tools/vk9/vk_plist.py "$out/vk_pipelines.txt" "$out"/*/user/vk_pipelines.bin "${more[@]}"
# (into the list there is: data/vk_pipelines.txt)
cp data/vk_pipelines.txt "$out/was.txt" && ${PY:-python3} tools/plist_merge.py data/vk_pipelines.txt "$out/was.txt" "$out/vk_pipelines.txt"
