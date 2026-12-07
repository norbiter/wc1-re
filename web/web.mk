# Fork-only: the WebAssembly build (Emscripten).  See web/README.md.
#
#   make modern-web      build out-web/wc1.html (+ .js, .wasm, .data)
#   make run-modern-web  build, then serve it on http://localhost:8080
#
# The web build reuses the native modern build's source lists and rules by
# re-invoking make with Emscripten's compilers and a separate output tree.
# SDL2 comes from Emscripten's port; LZO from miniLZO, downloaded and checked
# like msvcrt40.dll is.

WEB_OUT_DIR = out-web
WEB_TARGET = $(WEB_OUT_DIR)/wc1.html
WEB_DATA_DIR ?= $(MODERN_RUN_DIR)
WEB_PORT ?= 8080
EMCC ?= emcc
EMXX ?= em++

LZO_VERSION = 2.10
LZO_URL = https://www.oberhumer.com/opensource/lzo/download/lzo-$(LZO_VERSION).tar.gz
LZO_SHA256 = c0f892943208266f9b6543b3ae308fab6284c5c90e627931446fb49b4221a072
LZO_TARBALL = 3rdparty/lzo-$(LZO_VERSION).tar.gz
WEB_LZO_DIR = $(WEB_OUT_DIR)/minilzo
WEB_LAUNCHER_OBJ = $(WEB_OUT_DIR)/obj/port/platform/launcher.o

# Every object is built with -pthread: the ix mixer and streamer are real
# threads, and wasm-ld refuses to mix shared and unshared memory.
WEB_COMPILE = -pthread -D_GNU_SOURCE
# ASYNCIFY lets the game's own blocking loops (SDL_Delay, event pumps) yield
# to the browser without restructuring them.
WEB_LINK = -pthread -sUSE_SDL=2 -sASYNCIFY -sASYNCIFY_STACK_SIZE=1048576 \
	-sALLOW_MEMORY_GROWTH -sINITIAL_MEMORY=268435456 -sSTACK_SIZE=8388608 \
	-sPTHREAD_POOL_SIZE=6 -sFORCE_FILESYSTEM -sEXIT_RUNTIME=1 \
	-sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 \
	-lidbfs.js --shell-file web/shell.html \
	--preload-file $(WEB_DATA_DIR)@/game \
	--preload-file $(WEB_OUT_DIR)/translations@/translations \
	--preload-file $(WEB_OUT_DIR)/voices@/voices \
	--preload-file $(WEB_OUT_DIR)/swc-music.sf2@/swc-music.sf2

# EM_ASM (JavaScript inline in C) needs the GNU dialect; the files that use
# it get -std=gnu11 after the build's -std=c11.
WEB_EM_ASM_OBJS = $(WEB_OUT_DIR)/obj/port/graphics/pointcloud.o
$(WEB_EM_ASM_OBJS): MODERN_CFLAGS += -std=gnu11

$(LZO_TARBALL):
	@mkdir -p $(dir $@)
	@echo "Downloading LZO $(LZO_VERSION) source for the web build..."
	@curl -fL --retry 3 -o "$@.tmp" "$(LZO_URL)"
	@printf '%s  %s\n' "$(LZO_SHA256)" "$@.tmp" | \
		shasum -a 256 -c - >/dev/null || \
		(rm -f "$@.tmp"; echo "Error: LZO checksum mismatch." >&2; exit 1)
	@mv "$@.tmp" "$@"

# src/ix/lzo1x.cpp includes <lzo1x.h>; miniLZO declares the same decompressor.
$(WEB_LZO_DIR)/minilzo.o: $(LZO_TARBALL)
	@mkdir -p $(WEB_LZO_DIR)
	tar -xzf $< -C $(WEB_LZO_DIR) --strip-components=2 \
		lzo-$(LZO_VERSION)/minilzo/minilzo.c \
		lzo-$(LZO_VERSION)/minilzo/minilzo.h
	tar -xzf $< -C $(WEB_LZO_DIR) --strip-components=3 \
		lzo-$(LZO_VERSION)/include/lzo/lzoconf.h \
		lzo-$(LZO_VERSION)/include/lzo/lzodefs.h
	printf '#include "minilzo.h"\n' > $(WEB_LZO_DIR)/lzo1x.h
	$(EMCC) $(WEB_COMPILE) -O2 -c $(WEB_LZO_DIR)/minilzo.c -o $@

.PHONY: modern-web run-modern-web
modern-web: $(WEB_LZO_DIR)/minilzo.o
	@# The native link rule hands every prerequisite to the linker, so the
	@# page shell cannot be one.  Touching an object forces the relink.
	@if test -f $(WEB_TARGET) && test -f $(WEB_LAUNCHER_OBJ) && \
	    test -n "$$(find web/shell.html web/web.mk -newer $(WEB_TARGET))"; then \
		touch $(WEB_LAUNCHER_OBJ); \
	fi
	$(MAKE) $(WEB_OUT_DIR)/wc1.html \
		MODERN_OUT_DIR=$(WEB_OUT_DIR) \
		MODERN_TARGET=$(WEB_TARGET) \
		MODERN_CC="$(EMCC) $(WEB_COMPILE)" \
		MODERN_CXX="$(EMXX) $(WEB_COMPILE)" \
		MODERN_SDL_CFLAGS="-sUSE_SDL=2" \
		MODERN_SDL_LIBS="$(WEB_LINK)" \
		MODERN_LZO_CFLAGS="-I$(WEB_LZO_DIR)" \
		MODERN_LZO_INCLUDEDIR= \
		MODERN_LZO_LIBS="$(WEB_LZO_DIR)/minilzo.o" \
		MODERN_PLATFORM_LIBS= \
		MODERN_DEAD_STRIP_FLAGS= \
		MODERN_RELEASE=1

run-modern-web: modern-web
	python3 web/serve.py $(WEB_OUT_DIR) $(WEB_PORT)
