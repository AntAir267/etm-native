#!/bin/bash
# tools/release/libs.sh SDL3_SOURCE.tar.gz DXVK_SOURCE [JOBS]: the two shared libraries a download carries, built
# once with the release kit's Zig so they run on any Linux from 2020 on (glibc 2.31):
#   third_party/sdl3-rel/   SDL3 3.4.18 (shared: DXVK loads it by name, so the game must use the same one)
#   third_party/dxvk-rel/   DXVK 3.1.1's d3d9 with this port's patch set (third_party/README.md)
# DXVK_SOURCE is a clean v3.1.1 checkout with its submodules; it is copied, never changed. ANT_RELKIT: the
# release kit's folder (AntTools, release/KIT.md).
set -euo pipefail
cd "$(dirname "$0")/../.."
SDLT=$(readlink -f "$1"); DSRC=$(readlink -f "$2"); JOBS=${3:-4}
KIT=$(readlink -f "${ANT_RELKIT:?the release kit}")
Z=$KIT/zig-linux/zig; T=x86_64-linux-gnu.2.31; TP=$PWD/third_party; TK=$TP/antistatic
W=$PWD/work/rel-libs; rm -rf "$W"; mkdir -p "$W/bin" "$W/src"
export ZIG_GLOBAL_CACHE_DIR=$W/cache ZIG_LOCAL_CACHE_DIR=$W/cache
printf '#!/bin/sh\nexec %s cc -target %s "$@"\n' "$Z" "$T" > "$W/bin/zcc"
cat > "$W/bin/zcxx" <<EOT
#!/bin/bash
# (DXVK gives its version script as two words, which only gcc's driver accepts)
a=(); while [ \$# -gt 0 ]; do
    if [ "\$1" = -Wl,--version-script ]; then a+=("-Wl,--version-script=\$2"); shift 2; else a+=("\$1"); shift; fi
done
exec $Z c++ -target $T "\${a[@]}"
EOT
printf '#!/bin/sh\nexec %s ar "$@"\n' "$Z" > "$W/bin/zar"
printf '#!/bin/sh\nexec %s ranlib "$@"\n' "$Z" > "$W/bin/zranlib"
chmod +x "$W"/bin/*
SYSINC="-idirafter /usr/include -idirafter /usr/include/x86_64-linux-gnu"

echo "== SDL3"
tar -C "$W/src" -xzf "$SDLT"; S=$(ls -d "$W"/src/SDL3-*)
cmake -S "$S" -B "$W/sdl3" -G Ninja -DCMAKE_C_COMPILER="$W/bin/zcc" -DCMAKE_AR="$W/bin/zar" -DCMAKE_RANLIB="$W/bin/zranlib" \
    -DCMAKE_C_FLAGS="$SYSINC -ffile-prefix-map=$S=SDL3 -ffile-prefix-map=$W=/build" -DCMAKE_LIBRARY_PATH=/usr/lib/x86_64-linux-gnu \
    -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST_LIBRARY=OFF -DSDL_X11_XSCRNSAVER=OFF -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$TP/sdl3-rel" > "$W/sdl3-cmake.log" 2>&1
rm -rf "$TP/sdl3-rel" "$TP/dxvk-rel"
ninja -C "$W/sdl3" -j"$JOBS" install > "$W/sdl3-build.log" 2>&1
cp "$S/LICENSE.txt" "$TP/sdl3-rel/"
grep -E "SDL_(X11|WAYLAND|PIPEWIRE|PULSEAUDIO|ALSA|LIBUDEV|DBUS|IBUS|VULKAN|HIDAPI)( |\s).*(ON|OFF)" "$W/sdl3-cmake.log" || true

echo "== DXVK"
cp -r "$DSRC" "$W/src/dxvk"; D=$W/src/dxvk
"$TK/tools/d3d9/build_dxvk.sh" --src "$D" --patches "soft-shadows shader-cache" --check
CC="$W/bin/zcc" CXX="$W/bin/zcxx" AR="$W/bin/zar" RANLIB="$W/bin/zranlib" PKG_CONFIG_PATH="$TP/sdl3-rel/lib/pkgconfig" \
    CFLAGS="$SYSINC -ffile-prefix-map=$D=dxvk -ffile-prefix-map=$W=/build" \
    CXXFLAGS="-include cstddef -ffile-prefix-map=$D=dxvk -ffile-prefix-map=$W=/build" \
    meson setup "$W/dxvk" "$D" --buildtype=release --libdir=lib --prefix="$TP/dxvk-rel" \
    -Denable_dxgi=false -Denable_d3d8=false -Denable_d3d10=false -Denable_d3d11=false -Denable_d3d9=true \
    -Dbuild_id=false -Dnative_glfw=disabled -Dnative_sdl2=disabled -Dnative_sdl3=enabled > "$W/dxvk-meson.log" 2>&1
ninja -C "$W/dxvk" -j"$JOBS" install > "$W/dxvk-build.log" 2>&1
cp "$D/LICENSE" "$TP/dxvk-rel/"
for l in dxbc-spirv libdisplay-info; do cp "$D/subprojects/$l/LICENSE" "$TP/dxvk-rel/LICENSE.$l"; done
rm -rf "$W/src" "$W/cache"

for f in sdl3-rel/lib/libSDL3.so.0 dxvk-rel/lib/libdxvk_d3d9.so.0; do
    strip --strip-all "$(readlink -f "$TP/$f")"
    echo "$f: $(stat -Lc %s "$TP/$f") bytes, $(objdump -T "$TP/$f" | grep -o 'GLIBC_[0-9.]*' | sort -Vu | tail -1), needs" \
         "$(readelf -d "$TP/$f" | sed -n 's/.*NEEDED.*\[\(.*\)\]/\1/p' | tr '\n' ' ')"
    ! strings "$TP/$f" | grep -m3 "$HOME" || { echo "a path of this PC is in $f"; exit 1; }
done
