#!/bin/bash
# tools/release/build.sh TARGET STAGE: the hook for the AntTools packager (its release/README.md). Builds the
# runtime (AntiStatic's plus runtime/) and the launcher with the release kit's Zig, into STAGE/bundle and
# STAGE/launcher. It translates the maintainer's copy of the game once (ANT_REL_GAME_FILES), for the declarations
# the runtime is compiled against; the player's own translation must come out the same (FUNCS_SHA256: genhash.py,
# which the launcher runs). Nothing translated from the game goes into the bundle, its shaders included: the
# launcher makes both on the player's PC.
#
# The hand-written rewrites (runtime/decomp) are compiled by GCC, for x87 arithmetic rounded as the original's.
# third_party/sdl3-rel and dxvk-rel: tools/release/libs.sh makes them once.
set -euo pipefail
export LC_ALL=C
[ "$1" = linux ] || { echo "build.sh: only linux so far"; exit 2; }
STAGE=$2; K=$ANT_RELKIT; Z=$ANT_REL_ZIG; PREFIX=$ANT_REL_PREFIX_MAP; GAME=$ANT_REL_GAME_FILES
T=x86_64-linux-gnu.$ANT_REL_GLIBC
TK=third_party/antistatic; SDL=$PWD/third_party/sdl3-rel; DXVK=$PWD/third_party/dxvk-rel
for f in "$SDL/lib/libSDL3.so.0" "$DXVK/lib/libdxvk_d3d9.so.0"; do
    [ -f "$f" ] || { echo "no $f (tools/release/libs.sh makes it)"; exit 1; }
done
TOOLS=$PWD/build/rel-tools; mkdir -p "$TOOLS"
printf '#!/bin/sh\nexec %s cc -target %s "$@"\n' "$Z" "$T" > "$TOOLS/zcc"; chmod +x "$TOOLS/zcc"
export PYTHONPATH=$K/capstone-whl PYTHONDONTWRITEBYTECODE=1
PY="$K/python/bin/python3.14 -B"
SYSINC="-idirafter /usr/include -idirafter /usr/include/x86_64-linux-gnu"
RT="-Iruntime -I$TK/runtime/win32 -I$TK/runtime/cpu -I$TK/runtime/d3d9 -Igen -I$SDL/include"
COMMON="-std=gnu11 -g0 -fno-strict-aliasing -frounding-math -fno-omit-frame-pointer -fPIE $PREFIX $RT"

echo "== the translation, for its declarations"
mkdir -p gen
$PY "$TK/translator/recomp.py" "$GAME" builds/etm12.py gen > gen/translate.log || { tail -20 gen/translate.log; exit 1; }
echo "== the runtime"
# (the shaders' table is made from the game's files: a stand-in here, never compiled)
make JOBS="$ANT_REL_JOBS" GAME="$GAME" SDL3="$SDL" DXVK="$DXVK" PY="$PY" CC="$TOOLS/zcc" CC_DC=gcc \
    CFLAGS_COMMON="$COMMON $SYSINC -fno-slp-vectorize" CFLAGS_DC="$COMMON -O2 -Wall" runtime-objs

B=$STAGE/bundle; mkdir -p "$B/lib" "$B/include" "$B/builds" "$B/tools"
objs=$(ls build/obj/rt_*.o build/obj/as_*.o build/obj/dc_*.o)
case "$objs" in *rt_spirv_gen.o*|*gen_*code*) echo "the game's shaders or code among the runtime's objects"; exit 1 ;; esac
"$Z" ar rcs "$B/lib/libruntime.a" $objs
cp -L "$SDL/lib/libSDL3.so.0" "$DXVK/lib/libdxvk_d3d9.so.0" "$B/lib/"
# (the headers the translated code and the shaders' table include)
cp $TK/runtime/cpu/{cpu,tables,sse_portable}.h $TK/runtime/win32/runtime.h runtime/port.h runtime/vk_abi.h "$B/include/"
cp builds/etm12.py builds/etm12.manifest.sha256 builds/decomp_funcs.txt "$B/builds/"
# (the four programs the launcher runs, and what they import)
cp $TK/translator/{recomp,codegen,discover,eh,fpustack,image,pe,simd,x86}.py $TK/tools/d3d9/d3dasm.py \
    tools/{d3d2spv,install}.py tools/release/genhash.py "$B/tools/"
$PY tools/release/genhash.py gen > "$B/FUNCS_SHA256"
echo "== the launcher"
"$TOOLS/zcc" -O2 $PREFIX -fPIE -pie -I"$K/sdl3-rel/include" $SYSINC -o "$STAGE/launcher" launcher/launcher.c \
    "$K/sdl3-rel/lib/libSDL3.a" -lm -ldl -pthread
