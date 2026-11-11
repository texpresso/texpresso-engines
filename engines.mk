# The generated code of the engines, for the programs that use them
# (TeXpresso, texpresso.app) and for the Makefile of this directory:
#
#   ENGINES := path/to/texpresso-engines/    (with the final slash)
#   ENGINES_TARGET := linux-x86_64           (or windows-x86_64...)
#   ENGINES_WANT := xetex luatex             (the engines used)
#   include $(ENGINES)engines.mk
#
# gives XETEX_GEN and LUATEX_GEN, the directories of their code: src/*.c
# (the units of the compartment), prims.c, entries.c, compartment.h...,
# runtime/ (the runtime of retcon to compile with it) and, for LuaTeX,
# config/ (the headers of its configure). A directory
# generated/TARGET/ENGINE of the repository is used if there is one;
# otherwise the code is generated in build/TARGET/ENGINE by an installed
# commode (tools/commode.sh: COMMODE_PREFIX, or opam's), again
# whenever its inputs change: each GEN/stamp.mk is included, so make remakes
# it first, then reads the makefiles again, with the code there.

ENGINES ?= $(dir $(lastword $(MAKEFILE_LIST)))
ENGINES_TARGET ?= linux-$(shell uname -m)
ENGINES_BUILD ?= $(ENGINES)build
ENGINES_WANT ?= xetex luatex

engines_gen = $(if $(wildcard $(ENGINES)generated/$(ENGINES_TARGET)/$(1)/SOURCE),\
  $(ENGINES)generated/$(ENGINES_TARGET)/$(1),$(ENGINES_BUILD)/$(ENGINES_TARGET)/$(1))
XETEX_GEN := $(call engines_gen,xetex)
LUATEX_GEN := $(call engines_gen,luatex)

# What the code is made from: the sources, patches and annotations, and
# commode (its boundary and runtime)
ENGINES_COMMODE_PREFIX := $(or $(COMMODE_PREFIX),\
  $(if $(filter true,$(shell opam var commode:installed 2>/dev/null)),$(shell opam var prefix)),\
  $(patsubst %/bin/boundary,%,$(shell command -v boundary)))
ENGINES_BOUNDARY := $(if $(ENGINES_COMMODE_PREFIX),$(ENGINES_COMMODE_PREFIX)/bin/boundary)
ENGINES_COMMODE := $(ENGINES_BOUNDARY) \
  $(wildcard $(ENGINES_COMMODE_PREFIX)/share/commode/runtime/*) \
  $(ENGINES)tools/regenerate $(ENGINES)tools/commode.sh
XETEX_INPUTS := $(shell find $(ENGINES)xetex/source $(ENGINES)xetex/check/driver \
  $(ENGINES)xetex/check/support -type f) $(ENGINES)xetex/patches/input-clock.patch \
  $(ENGINES)xetex/xetex.trail $(ENGINES)xetex/xetex.tags $(ENGINES)xetex/build-retcon
LUATEX_INPUTS := $(addprefix $(ENGINES)luatex/,luatexdir.patch lua53.patch lua53-gengc.patch luatex-input-clock.patch \
  luatex-xdv.patch luatex.trail luatex.tags boundary-args.py build-retcon import build-mingw)

ifneq ($(filter xetex,$(ENGINES_WANT)),)
include $(XETEX_GEN)/stamp.mk
endif
ifneq ($(filter luatex,$(ENGINES_WANT)),)
include $(LUATEX_GEN)/stamp.mk
endif

$(ENGINES_BUILD)/$(ENGINES_TARGET)/xetex/stamp.mk: $(XETEX_INPUTS) $(ENGINES_COMMODE)
	TARGET=$(ENGINES_TARGET) $(ENGINES)tools/regenerate $(ENGINES_BUILD)/$(ENGINES_TARGET) xetex
	echo '# made by tools/regenerate (see engines.mk)' > $@
$(ENGINES_BUILD)/$(ENGINES_TARGET)/luatex/stamp.mk: $(LUATEX_INPUTS) $(ENGINES_COMMODE)
	TARGET=$(ENGINES_TARGET) $(ENGINES)tools/regenerate $(ENGINES_BUILD)/$(ENGINES_TARGET) luatex
	echo '# made by tools/regenerate (see engines.mk)' > $@
