# The engines as libraries, for texpresso.app (included by the Makefile):
# the compartment compiled with its runtime and what it calls outside, as
# build-retcon makes it with LIB=DIR, natively (the format, the tests) and
# for wasm32 with Emscripten (the app):
#
#   build/lib/xetex-native   texpresso-retcon.o, include/, libs
#   build/lib/xetex-wasm     texpresso-retcon.a, include/, libs
#   build/lib/luatex-native  luatex-retcon.o, prims.c, include/, libs
#   build/lib/luatex-wasm    luatex-retcon.a, prims.c, include/, libs
#
# (the RETCON_native, RETCON_wasm, LUATEX_native and LUATEX_wasm of the
# app's engine/retcon.mk). Each is made again when its inputs change. The
# wasm ones need Emscripten (emcc), with setjmp/longjmp by wasm exceptions
# (WASM_EH), which the app's JSPI needs.

LIB_DIR := build/lib
LUATEX_TREE := $(WORK)/luatex/upstream
LUATEX_BUILT := $(LUATEX_TREE)/build/texk/web2c/luatex

$(LUATEX_BUILT): luatex/import luatex/luatexdir.patch luatex/lua53.patch
	STAGES=upstream NO_WASM=1 luatex/import $(LUATEX) $(WORK)/luatex
LUATEX ?= 1.27.11

# XeTeX: natively, linked with the objects of the reference build (dvipdfmx,
# the layout); for wasm, with those of tools/wasm/build-texpresso, after the
# libraries of tools/wasm/build-libs (graphite2 and HarfBuzz of LuaTeX's tree)
$(LIB_DIR)/xetex-native/exports.txt: $(XETEX_INPUTS) $(ENGINES_COMMODE)
	TRAIL=1 TAGS=1 PRUNE=1 LIB=$(LIB_DIR)/xetex-native xetex/build-retcon $(WORK)/xetex-native x
$(WORK)/xetex-wasm-objs/texpresso-xetex: $(LUATEX_BUILT) tools/wasm/build-libs tools/wasm/build-texpresso tools/wasm/shim.c \
    $(shell find xetex/source xetex/check -type f)
	tools/wasm/build-libs $(LUATEX_TREE) $(WORK)/xetex-wasm-objs
	tools/wasm/build-texpresso $(WORK)/xetex-wasm-objs
$(LIB_DIR)/xetex-wasm/exports.txt: $(XETEX_INPUTS) $(ENGINES_COMMODE) $(WORK)/xetex-wasm-objs/texpresso-xetex
	WASM=$(WORK)/xetex-wasm-objs TRAIL=1 TAGS=1 PRUNE=1 LIB=$(LIB_DIR)/xetex-wasm xetex/build-retcon $(WORK)/xetex-wasm x

# LuaTeX: on the build of its import; for wasm, with the libraries of
# luatex/build-wasm-libs
$(LIB_DIR)/luatex-native/exports.txt: $(LUATEX_INPUTS) $(ENGINES_COMMODE) $(LUATEX_BUILT) luatex/relink
	TAGS=1 PRUNE=1 LIB=$(LIB_DIR)/luatex-native luatex/build-retcon $(LUATEX_TREE) $(WORK)/luatex-native
$(WORK)/luatex-wasm-libs/lib/lib.a: $(LUATEX_BUILT) luatex/build-wasm-libs
	WASM_EH=1 luatex/build-wasm-libs $(LUATEX_TREE) $(WORK)/luatex-wasm-libs
$(LIB_DIR)/luatex-wasm/exports.txt: $(LUATEX_INPUTS) $(ENGINES_COMMODE) $(WORK)/luatex-wasm-libs/lib/lib.a luatex/relink
	WASM=$(WORK)/luatex-wasm-libs WASM_EH=1 TAGS=1 PRUNE=1 LIB=$(LIB_DIR)/luatex-wasm \
	  luatex/build-retcon $(LUATEX_TREE) $(WORK)/luatex-wasm

.PHONY: lib lib-native lib-wasm
lib-native: $(LIB_DIR)/xetex-native/exports.txt $(LIB_DIR)/luatex-native/exports.txt
lib-wasm: $(LIB_DIR)/xetex-wasm/exports.txt $(LIB_DIR)/luatex-wasm/exports.txt
lib: lib-native lib-wasm
