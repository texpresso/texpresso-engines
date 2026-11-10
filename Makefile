# The engines of TeXpresso, XeTeX and LuaTeX, made backtrackable by commode.
#
#   make [TARGET=...] [xetex] [luatex]   generate their code in build/TARGET
#                                        (again only when its inputs change)
#   make lib [lib-native|lib-wasm]       the engines as libraries, for
#                                        texpresso.app (lib.mk): build/lib
#   make check-xetex                     the XeTeX corpus: outputs compared
#                                        with the reference engine, random
#                                        walks, the input clock
#   make check-luatex                    LuaTeX: random walks on luatex/docs
#   make clean                           remove build/TARGET (not build/work,
#                                        where LuaTeX is built)
#   make pinned COMMODE_SRC=DIR          the code generated in the pinned
#                                        environment of nix/regenerate.nix,
#                                        by commode built from DIR there
#   make freeze                          copy build/TARGET to generated/TARGET,
#                                        used instead from then on (to commit
#                                        it: then no commode needed to build)
#
# TARGET: linux-x86_64 (the default on Linux), windows-x86_64 (MinGW-w64,
# WIN_DEPS=... from nix/windows-deps.nix). commode must be installed, with
# opam, or COMMODE_PREFIX=DIR (tools/commode.sh). The
# programs using the engines include engines.mk.

TARGET ?= linux-$(shell uname -m)
ENGINES := ./
ENGINES_TARGET := $(TARGET)
ENGINES_WANT := $(or $(filter xetex luatex,$(MAKECMDGOALS)),$(if $(filter-out all,$(MAKECMDGOALS)),,xetex luatex))
.DEFAULT_GOAL := all
include engines.mk

.PHONY: all xetex luatex check-xetex check-luatex clean pinned freeze
all: xetex luatex
xetex luatex:
	@echo "$@: $(call engines_gen,$@)"

WORK ?= build/work
include lib.mk

check-xetex:
	TAGS=1 xetex/corpus/check $(WORK)/corpus clock
check-luatex: luatex
	TAGS=1 luatex/build-retcon $(WORK)/luatex/upstream $(WORK)/luatex-walk
	luatex/check $(WORK)/luatex/upstream $(WORK)/luatex-walk $(WORK)/luatex-docs

clean:
	rm -rf build/$(TARGET)

# (commode built from a copy: the _build of its checkout is that of another
# OCaml)
pinned:
	@[ -n "$(COMMODE_SRC)" ] || { echo "make pinned COMMODE_SRC=DIR (a checkout of commode)"; exit 2; }
	nix-shell --pure nix/regenerate.nix --run '\
	  set -e; mkdir -p $(WORK); rsync -a --delete --exclude /_build $(COMMODE_SRC)/ $(WORK)/commode/; \
	  (cd $(WORK)/commode && dune build @install); \
	  PINNED=1 COMMODE_PREFIX=$$PWD/$(WORK)/commode/_build/install/default \
	    make -B TARGET=$(TARGET) xetex luatex'

freeze:
	@[ -f build/$(TARGET)/xetex/SOURCE ] && [ -f build/$(TARGET)/luatex/SOURCE ] || \
	  { echo "make freeze: generate build/$(TARGET) first (make, or make pinned)"; exit 2; }
	rm -rf generated/$(TARGET); mkdir -p generated/$(TARGET)
	cp -r build/$(TARGET)/xetex build/$(TARGET)/luatex generated/$(TARGET)/
