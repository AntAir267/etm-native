# Enter the Matrix native: build the runtime and the C generated from the user's own game files.
#   make GAME=<folder with Matrix.exe, DivxMediaLib.dll, DivxDecoder.dll, FileParser.dll>
# Python with Capstone: the repository's .venv
PY ?= $(firstword $(wildcard .venv/bin/python) python3)
GAME ?= $(HOME)/.local/share/etm-native/game
BUILD_CFG ?= builds/etm12.py
# Parallel compiles: each takes ~300 MB; keep it modest so the laptop stays usable.
JOBS ?= 8
MAKEFLAGS += -j$(JOBS)
CC = gcc
CXX = g++
# (the rewrites need GCC: x87 arithmetic rounded as the original's, below; a download's other parts use Zig)
CC_DC = $(CC)
CFLAGS_DC = $(CFLAGS_RT)
SDL3 ?= third_party/sdl3
DXVK ?= third_party/dxvk-native
# AntiStatic, the shared recompilation toolkit (third_party/antistatic, pinned at a release tag):
# its translator, and its runtime (the Windows stand-in, input, sound, Miles) beside this port's
# own files (runtime/: the game's code, the Direct3D 9 bridge and renderer, the rewrites)
ANTISTATIC ?= third_party/antistatic
AS_RT = $(ANTISTATIC)/runtime
# (until the toolkit's v0.2.71: anti-aliasing for a game that draws into the back buffer, put in once; to move
# the submodule afterwards: git -C third_party/antistatic checkout . first)
AS_PATCH := $(shell grep -qs PORT_D3D9_MSAA_BACKBUFFER $(AS_RT)/d3d9/d3d9_msaa.c || patch -s -p1 -d $(ANTISTATIC) -i $(CURDIR)/third_party/antistatic-msaa-backbuffer.patch)
CFLAGS_COMMON = -std=gnu11 -g -fno-strict-aliasing -frounding-math -fno-omit-frame-pointer -Iruntime -I$(AS_RT)/win32 -I$(AS_RT)/cpu -I$(AS_RT)/d3d9 -Igen -I$(SDL3)/include
CFLAGS_GEN = $(CFLAGS_COMMON) -O2 -w -DCPU_FAST_MEM
CFLAGS_RT = $(CFLAGS_COMMON) -O2 -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation
LDFLAGS = -rdynamic -L$(SDL3)/lib -Wl,-rpath,'$$ORIGIN/lib' -lSDL3 -pthread -lm -ldl -lz

RT_SRC = $(wildcard runtime/*.c) gen/d3d9_gen.c
AS_SRC = $(wildcard $(AS_RT)/win32/*.c) $(AS_RT)/cpu/fpu.c $(AS_RT)/music/mss32.c $(wildcard $(AS_RT)/d3d9/*.c)
AS_OBJ = $(patsubst %.c,build/obj/as_%.o,$(notdir $(AS_SRC)))
AS_H = $(wildcard $(AS_RT)/win32/*.h $(AS_RT)/cpu/*.h $(AS_RT)/d3d9/*.h)
vpath %.c $(AS_RT)/win32 $(AS_RT)/cpu $(AS_RT)/music $(AS_RT)/d3d9
DXVK_INC = -I$(DXVK)/include/dxvk
# the drawing code's rewrites (runtime/decomp/, DESIGN.md)
DC_SRC = $(wildcard runtime/decomp/*.c)
RT_OBJ = $(patsubst runtime/%.c,build/obj/rt_%.o,$(filter runtime/%,$(RT_SRC))) build/obj/rt_d3d9_gen.o \
         build/obj/rt_shaders_gen.o build/obj/rt_spirv_gen.o \
         $(patsubst runtime/decomp/%.c,build/obj/dc_%.o,$(DC_SRC))
# The code files recomp.py wrote, listed in gen/files.mk once it has run.
-include gen/files.mk
GEN_SRC = $(GEN_CODE) gen/table.c gen/stubs.c
GEN_OBJ = $(patsubst gen/%.c,build/obj/gen_%.o,$(GEN_SRC))

all: build/etm build/lib/libSDL3.so.0 build/lib/libdxvk_d3d9.so.0

# (the translator: a new pin regenerates)
RECOMP_PY = $(wildcard $(ANTISTATIC)/translator/*.py)
gen/funcs.h: $(RECOMP_PY) $(BUILD_CFG) builds/decomp_funcs.txt
	$(PY) $(ANTISTATIC)/translator/recomp.py $(GAME) $(BUILD_CFG) gen
gen/table.c gen/stubs.c: gen/funcs.h ;
gen/files.mk: gen/funcs.h
	@echo 'GEN_CODE = $(sort $(wildcard gen/code_*.c))' > $@

build/obj/gen_%.o: gen/%.c gen/funcs.h runtime/port.h $(wildcard $(AS_RT)/cpu/*.h) | build/obj
	$(CC) $(CFLAGS_GEN) -c $< -o $@

build/obj/rt_%.o: runtime/%.c runtime/*.h $(AS_H) runtime/decomp/decomp.h gen/funcs.h | build/obj
	$(CC) $(CFLAGS_RT) -c $< -o $@

build/obj/as_%.o: %.c runtime/port.h $(AS_H) gen/funcs.h | build/obj
	$(CC) $(CFLAGS_RT) -c $< -o $@

# (-ffp-contract=off: no fused multiply-adds, so each operation rounds as the original's does)
build/obj/dc_%.o: runtime/decomp/%.c runtime/decomp/*.h runtime/*.h $(AS_H) gen/funcs.h | build/obj
	$(CC_DC) $(CFLAGS_DC) -ffp-contract=off -mfpmath=387 -fexcess-precision=standard -c $< -o $@

# the Direct3D 9 bridge (the toolkit's runtime/d3d9): DXVK's headers for the types, wrappers
# generated from its d3d9.h
gen/d3d9_gen.c gen/d3d9_gen.h: $(ANTISTATIC)/tools/d3d9/d3d9gen.py $(DXVK)/include/dxvk/d3d9.h
	$(PY) $(ANTISTATIC)/tools/d3d9/d3d9gen.py $(DXVK)/include/dxvk/d3d9.h gen/d3d9_gen.c
build/obj/as_d3d9.o: $(AS_RT)/d3d9/d3d9.c runtime/port.h $(AS_H) gen/d3d9_gen.h gen/funcs.h | build/obj
	$(CC) $(CFLAGS_RT) $(DXVK_INC) -Wno-unused-function -c $< -o $@
build/obj/as_d3d9_%.o: $(AS_RT)/d3d9/d3d9_%.c runtime/port.h $(AS_H) gen/d3d9_gen.h gen/funcs.h | build/obj
	$(CC) $(CFLAGS_RT) $(DXVK_INC) -c $< -o $@
build/obj/rt_d3d9_gen.o: gen/d3d9_gen.c runtime/*.h $(AS_H) gen/d3d9_gen.h | build/obj
	$(CC) $(CFLAGS_RT) $(DXVK_INC) -Wno-unused-function -c $< -o $@
build/obj/rt_port_d3d9_etm.o: runtime/port_d3d9_etm.c runtime/*.h $(AS_H) gen/d3d9_gen.h gen/funcs.h | build/obj
	$(CC) $(CFLAGS_RT) $(DXVK_INC) -c $< -o $@

# replacement shaders (option shaders = improved, runtime/d3d9.c): data/shaders/<hash>.vsh/.psh,
# shader assembly, assembled into a C table. tools/d3dasm.py runs on every make (a fraction of a
# second) and rewrites the table only when it changes, so adding or removing a file is noticed too.
gen/shaders_gen.c: FORCE
	$(PY) $(ANTISTATIC)/tools/d3d9/d3dasm.py ctable data/shaders $@
build/obj/rt_shaders_gen.o: gen/shaders_gen.c | build/obj
	$(CC) $(CFLAGS_RT) -c $< -o $@
FORCE:

# our own Vulkan renderer (option renderer = vulkan; VULKAN.md): the Direct3D objects over Vulkan
# (runtime/vk_*.c, DXVK's headers for the types); the fixed-function uber-shaders (runtime/shaders/
# ff.vert, ff.frag) compiled to SPIR-V by glslangValidator as C arrays and validated with spirv-val;
# the game's programmable shaders compiled by tools/d3d2spv.py (its text shaders, the bytecode it made
# in earlier runs in SHADER_CAPTURE, data/shaders), run on every make and rewritten only on a change
GLSLANG ?= glslangValidator
SPIRV_VAL ?= spirv-val
SHADER_CAPTURE ?= $(HOME)/.local/share/etm-native/shaders
# the built-in pipeline list: what the test runs' levels needed (data/vk_pipelines.txt: keys, no game code)
gen/vk_plist.h: data/vk_pipelines.txt $(ANTISTATIC)/tools/vk9/plist2h.py
	$(PY) $(ANTISTATIC)/tools/vk9/plist2h.py $< $@
build/obj/rt_vk_%.o: runtime/vk_%.c runtime/*.h gen/d3d9_gen.h gen/funcs.h gen/ff_vert.h gen/ff_frag.h gen/vk_plist.h | build/obj
	$(CC) $(CFLAGS_RT) $(DXVK_INC) -Wno-missing-field-initializers -c $< -o $@
gen/ff_vert.h gen/ff_frag.h: gen/ff_%.h: runtime/shaders/ff.%
	$(GLSLANG) -V --target-env vulkan1.3 -o gen/ff_$*.spv $<
	$(SPIRV_VAL) --target-env vulkan1.3 gen/ff_$*.spv
	$(GLSLANG) -V --target-env vulkan1.3 --vn vk_ff_$* -o $@ $<
gen/spirv_gen.c: FORCE
	$(PY) tools/d3d2spv.py table $(GAME) data/shaders $(SHADER_CAPTURE) $@
build/obj/rt_spirv_gen.o: gen/spirv_gen.c runtime/vk_abi.h | build/obj
	$(CC) $(CFLAGS_RT) -c $< -o $@

# what a download carries built (tools/release/build.sh): everything but the game's translated code and the shaders
# made from its files (gen/spirv_gen.c), which are built on the player's PC
runtime-objs: $(filter-out build/obj/rt_spirv_gen.o,$(RT_OBJ)) $(AS_OBJ)

build/etm: $(RT_OBJ) $(AS_OBJ) $(GEN_OBJ)
	$(CC) -o $@ $^ $(LDFLAGS)

# the shared libraries the program loads, beside it
# (copied when the contents differ, not by date: another library put in place can carry an older date)
build/lib/libSDL3.so.0: $(SDL3)/lib/libSDL3.so.0 FORCE | build/obj
	@mkdir -p build/lib; cmp -s $< $@ || { echo "cp -L $< $@"; cp -L $< $@; }
build/lib/libdxvk_d3d9.so.0: $(DXVK)/lib/x86_64-linux-gnu/libdxvk_d3d9.so.0 FORCE | build/obj
	@mkdir -p build/lib; cmp -s $< $@ || { echo "cp -L $< $@"; cp -L $< $@; }

# make install: the game in ~/.local/opt/etm-native (the program and its libraries) with an
# applications-menu entry and the game's own icon (taken from the user's Matrix.exe)
PREFIX ?= $(HOME)/.local/opt/etm-native
APPS ?= $(HOME)/.local/share/applications
install: all
	mkdir -p $(PREFIX)/lib $(APPS)
	cp build/etm $(PREFIX)/etm.new && mv -f $(PREFIX)/etm.new $(PREFIX)/etm
	cp -L build/lib/libSDL3.so.0 build/lib/libdxvk_d3d9.so.0 $(PREFIX)/lib/
	-python3 tools/icon.py $(GAME)/Matrix.exe $(PREFIX)/etm.png
	printf '%s\n' '[Desktop Entry]' 'Type=Application' 'Name=Enter the Matrix' \
		'Comment=Enter the Matrix (2004 edition) recompiled for Linux and Vulkan' \
		'Exec=$(PREFIX)/etm' 'Icon=$(PREFIX)/etm.png' 'Categories=Game;' \
		'StartupWMClass=etm-native' 'Terminal=false' > $(APPS)/etm-native.desktop
	@echo "installed in $(PREFIX); the applications menu has Enter the Matrix"

# Function-level check against the original code in Unicorn (tests/fncheck.c)
UNICORN ?= $(firstword $(wildcard .venv/lib/python3*/site-packages/unicorn))
build/obj/as_main_nomain.o: $(AS_RT)/win32/main.c runtime/port.h $(AS_H) gen/funcs.h | build/obj
	$(CC) $(CFLAGS_RT) -DRUNTIME_NO_MAIN -c $< -o $@
build/obj/gen_x87_special.o: gen/x87_special.c | build/obj
	$(CC) $(CFLAGS_GEN) -c $< -o $@
build/fncheck: tests/fncheck.c $(RT_OBJ) $(filter-out build/obj/as_main.o,$(AS_OBJ)) build/obj/as_main_nomain.o $(GEN_OBJ) build/obj/gen_x87_special.o
	$(CC) $(CFLAGS_RT) -I$(UNICORN)/include -o $@ $^ $(UNICORN)/lib/libunicorn.a $(LDFLAGS) -lrt

build/obj:
	mkdir -p $@

clean:
	rm -rf build

.PHONY: all clean install runtime-objs FORCE
