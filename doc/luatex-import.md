# Importing a LuaTeX release

`luatex/import` takes a LuaTeX release from its sources to
backtrackable compartments, native and wasm32, and checks them. This document
describes the pipeline, what each stage needs and produces, and what to do
when one fails. The tools it runs are in `luatex/`; their own
comments give the details.

    luatex/import 1.27.11 ../luatex/import-1.27.11
    PREVIOUS=../luatex/import-1.27.11 luatex/import 1.28.0 ../luatex/import-1.28.0

## 1. The pipeline

```
upstream ─ configure + build (build.sh), compartment units again under bear
   │          → build/compile_commands.json, generated C (mplib), headers
   ├─ native headers ──────────────┐
   └─ wasm32 headers + outside libs ┤   (build-wasm-libs)
patches (lua53, luatexdir, clock) ──┤
annotations (luatex.trail, .tags) ──┤
                       commode per target (build-retcon) ─ cc / emcc ─ link
                                                                     ─ checks
                                                                     ─ compare
```

Three points shape it:

- **There is no WEB to tangle for LuaTeX itself.** `luatexdir` is plain C
  since LuaTeX 1.x. What the upstream build generates is the C of mplib
  (ctangle of `mp.w`...), the configuration headers, and the compile
  commands, from which `boundary-args.py` takes the units of the compartment
  and their flags. (pdfTeX or upstream XeTeX would add a tangle/web2c step
  here.)
- **The split between native and wasm32 comes before commode.** commode
  parses with the target's sizes (`-target wasm32-emscripten`), against
  headers configured for 32-bit longs and pointers. So the compartment is
  rewritten once per target, not compiled twice from one rewrite.
- **Patches and annotations are both inputs of the rewrite**, and both may
  need work with a new release. Patches are anchored by context and break
  on unrelated changes; annotations name functions, variables and fields,
  and fail loudly when a name disappears (`boundary` resolves every name,
  see `doc/annotations.md`). Prefer an annotation whenever one can say it.

### What the patches are for

Keep three kinds of changes apart; only the first two belong in patches of
the compartment:

1. **Backtracking correctness** (any backtrackable build needs them):
   `lua53.patch` (the state of the Lua threads in volatile blocks, TValues
   copied without their padding) and `luatexdir.patch` (the `big_switch`
   label of `main_control` for `-resume`, an empty `ffi` library since
   luaffi is dropped for wasm, LPeg's capture array zeroed). And, for the
   memory rather than the correctness, `lua53-gengc.patch`, after
   `lua53.patch`: the collector of Lua 5.4 on the objects of Lua 5.3, in
   its generational mode by default (`collectgarbage("incremental")`
   gives back the collector of 5.3). With 5.3's incremental collector,
   garbage waits for the end of a cycle, two to four per document, and is
   kept by every checkpoint taken meanwhile; the minor collections free
   it while it is young. `lua_gcyoung` is one minor collection, for the
   driver just before each checkpoint (the trick of Tardis, Barr and
   Marron, OOPSLA 2014: a snapshot when the young generation is empty).
   The garbage made since the last checkpoint dies before the next one
   keeps it, and the collection's own stores are few to log, as it
   touches only the young objects and the old ones they were stored in.
   It calls no finalizer (those to call wait for the next step of the
   collector), so that no Lua error is raised outside of a protected call.
   Lua 5.3's test suite gives the same results in
   both modes but for its assumptions on the incremental mode (`gc.lua`)
   and the identity of closures (`closure.lua`: 5.3 caches them, not in
   the generational mode, as 5.4 does not).
2. **Instrumentation for an editor**: the input clock and the tags in the
   output, `luatex-input-clock.patch` with the annotations of
   `luatex.tags` (doc/luatex-clock.md; XeTeX has
   `xetex/patches/input-clock.patch`), and op 250 in the DVI. This is
   engine work, not specific to a host. The import builds with it
   (`TAGS=1`), unless `PLAIN=1`.
3. **The host boundary**: how files are found and read, where the output
   goes, the polls. This should not be patches: it is the primitives of
   the compartment (`alias` and primitive annotations) and the driver that
   implements them, as `kmain.c` (texpresso.app) and `engine_retcon.c`
   (TeXpresso) do for XeTeX with one compartment library. For LuaTeX the
   kpathsea calls still go through the shims of `kpse-io.c`.

## 2. Running it

    luatex/import SOURCE OUT_DIR

`SOURCE` is one of:

- a version, `1.27.11`: the `source/` folder of that tag is fetched from
  TeX Live's LuaTeX repository (`LUATEX_GIT`, the GitLab API of
  `gitlab.lisn.upsaclay.fr/texlive/luatex`);
- such an archive, `luatex-VERSION-COMMIT-source/source/...`;
- a source tree with `build.sh` and `source/`, built in place unless it
  has `build/compile_commands.json` already (the tree of an earlier import
  can be reused this way).

`build.sh` is not in the archives of `source/`: it is fetched from the
commit named by the archive's top folder.

Variables:

| Variable | Effect |
|---|---|
| `STAGES` | the stages to consider, default all (section 3) |
| `FORCE` | stages to run again although done; `all` for every one |
| `NO_WASM=1` | no wasm stages (also implied without `emcc`) |
| `PLAIN=1` | the compartments without the input clock and the tags |
| `STRESS=1` | the stress walks of `check` too (about 15 minutes more each) |
| `PREVIOUS` | `OUT_DIR` of an earlier import: the boundary reports are compared |
| `TRAIL_CFLAGS`, `JOBS` | passed to `build-retcon` and `build-wasm-libs` |

Each stage done leaves a stamp in `OUT_DIR/stamps`, and the next run skips
it: after fixing a patch, rerunning the same command starts again at the
stage that failed. Running a stage again (`FORCE=native`) removes the
stamps of the stages after it. The log of each stage is
`OUT_DIR/logs/STAGE.log`; the import stops at the first failing stage and
prints the end of its log. `OUT_DIR/summary.txt` gathers the results.

Requirements: the usual TeX Live build dependencies, `bear`, OCaml with
dune (`eval $(opam env)` is done if needed), Emscripten for the wasm
stages, node to run the wasm compartment, and a system TeX Live in
`/usr/share/texmf-dist` for the checks (`texlive-env.sh`).

## 3. The stages

### upstream

Extracts the sources into `OUT_DIR/upstream` and builds them as upstream
does: `./build.sh --nojit --nostrip --parallel` (no LuaJIT, symbols kept).
Then the objects of the compartment's units are removed and rebuilt under
`bear`: Lua 5.3 (`libs/lua53`), web2c's `luatex` (luatexdir, mplib,
unilib...) and web2c's `lib` (its `lib.a` only: `libp.a` compiles the same
`openclose.c` and `printversion.c` again with `-DPTEX`, which would bring
pTeX's encoding functions into the compartment). The three compile databases are
merged into `build/compile_commands.json`, which `boundary-args.py` reads;
a file compiled twice stops the stage.

*If it fails*: upstream's build itself (missing dependencies, a new
configure option). Check that `build/texk/web2c/luatex` works before
anything else.

### patches

Applies `lua53.patch`, `lua53-gengc.patch` and `luatexdir.patch`, verbosely, to a copy of their
files in `OUT_DIR/native/patched` (`build-retcon` with `PATCH_ONLY=1`),
then `luatex-input-clock.patch` to a copy of the whole of `luatexdir`
with the files of `luatexdir.patch` (`patched/luatexdir`; not with
`PLAIN=1`).
The summary counts the hunks that moved (offset), those applied with fuzz,
and those rejected.

*A hunk with fuzz* applied, but check it: its context changed.

*A rejected hunk* leaves a `.rej` next to the file. Fix the file in
`patched/` by hand, then regenerate the patch against fresh copies, e.g.
for `luatexdir.patch`:

    cd OUT_DIR/native
    rm -rf a b && mkdir a b
    S=OUT_DIR/upstream/source; W=$S/texk/web2c
    cp $W/luatexdir/tex/maincontrol.c $W/luatexdir/lua/luastuff.c \
       $W/luatexdir/luapeg/lpeg.c a/
    cp patched/maincontrol.c patched/luastuff.c patched/lpeg.c b/
    diff -u a b > COMMODE/luatex/luatexdir.patch   # (diff exits 1)

and for `lua53.patch`, `a/lua53` from `$S/libs/lua53/lua53-src/src` and
`b/lua53` from `patched/lua53`, with `diff -ru`; for `lua53-gengc.patch`,
`a/lua53` is that tree with `lua53.patch` applied (the patch keeps its
header of three lines). Remove the `.rej` and
`.orig` files first. The list of files copied is in `build-retcon`: a
patch touching a new file needs it added there. For
`luatex-input-clock.patch`, `a/luatexdir` is upstream's `luatexdir`
with the three files of `luatexdir.patch` copied in, `b/luatexdir` the
fixed `patched/luatexdir`, and `diff -ruN a b` from their parent.

### native

`build-retcon`: `boundary` rewrites the compartment with the annotations of
`luatex.trail` (trail, restorable I/O, resumable at `big_switch`), the
units are compiled, then `relink` links them with the runtime, the walk
driver and the shims. Its directory, `OUT_DIR/native`, holds `report.txt`
(the boundary of the compartment: entry points, primitives...), `warnings.txt`,
`compile.txt` and the `luatex` program.

*`boundary` fails*: the end of `warnings.txt` is printed. An annotation
naming something gone is an error there (`annotation ...: not a variable
of the compartment`...): update `luatex.trail`.

*Compile or link errors*: `compile.txt`, `link.txt`. A new outside
function used by the compartment shows up as a new primitive: the report's
sections say which (and, with `PREVIOUS`, which are new).

*Read the report anyway.* Its last section, "Primitives that may write
compartment buffers of unknown extent, not annotated", must stay as before:
a new entry there is a primitive whose writes into the compartment's memory are
not logged, which breaks backtracking silently (until a walk catches it).
Annotate it (`gives`, `alias`...: `doc/annotations.md`, section 2).

### check

`luatex/check` with the system TeX Live: random walks (rolling back
to random steps and replaying) on `hello`, `long` and `big100`, each
compared with a run of the same compartment without checkpoint (files of every
step, a hash of the compartment's memory, and the final DVI, log and output),
then the time of big100's first pass, without checkpoint and with one
every 10 steps. The format is made once by the unmodified LuaTeX, in
`OUT_DIR/check-native/fmt`; the runs without checkpoint are made again at
each import of the stage. A first run fills TeX Live's caches (luaotfload's
font names database, whose creation would show in one log only).

*A walk fails*: something the compartment keeps is not restored. The usual
causes, from the LuaTeX work so far: a write by a primitive into compartment
memory (see the report), a write into a block fresh from the allocator
that bypasses the trail (zlib, `strdup` in shims: route it through an
`alias`), padding or uninitialized bytes copied into the compartment's memory
(LPeg's captures), state left in a static of an outside library. The
technique that found them: rerun under gdb with the same environment
(addresses fixed), take `RETCON_DUMP` to find the word that differs, then
`watch -l` it with a condition on its shadow stamp. Compare the times
with the previous import (a slowdown is a new hot path in the trail).

### wasm-libs, wasm, check-wasm

`build-wasm-libs` compiles the outside libraries (kpathsea, pplib,
zziplib, zlib, libpng, web2c's lib) for wasm32 from the members of the
native archives, and copies the build's headers with 32-bit sizes;
`build-retcon` with `WASM=` rewrites and compiles the compartment for wasm32
against them; `check` with `WASM=1` runs the same walks under node, with a
format made by the wasm compartment (the 64-bit one cannot be loaded).

*Something works natively but not in wasm*: sizes (a `SIZEOF_` macro not
rewritten by `build-wasm-libs`), a configure result that only the native
flags give (zlib's `zconf.h`: `build-wasm-libs` sets its `HAVE_UNISTD_H`
tests, for zlib and the compartment alike), structures passed by value through
memory (the automatic variables are zeroed for this:
`-ftrivial-auto-var-init=zero`, `RETCON_INIT`), or setjmp/longjmp (wasm
exceptions, `tools/wasm/flags.sh`).

### compare

Runs the unmodified LuaTeX (`upstream/build/texk/web2c/luatex`) on the
documents of the checks with the native check's format, and compares its
DVIs with the runs without checkpoint of both checks (`ref-DOC`). DVI is
what matters (the PDF backend is not checked). The compartments' DVIs
have the tags of the glyphs, operations 250 that no other DVI reader
knows: each must have some, and must be the upstream DVI once
`tools/xdv-strip-tags` removes them. Either byte for byte, or the same
operations with movements encoded otherwise: the bytes of the tags are in
TeX's movement buffer, and change which earlier `right` and `down` it can
still turn into `w`, `x`, `y` or `z` ones (the amounts are the same).
With `PLAIN=1`, the DVIs must be identical.

*A DVI differs once stripped*: the clock patch changed what is typeset,
not only the tags (a node made or freed differently, a glyph whose
fields moved). `tools/xdv-strip-tags -runs` lists the tags; compare the
two DVIs with `dvitype` after stripping to find the first page that
differs.

## 4. After an import

- `OUT_DIR/summary.txt`: what each stage reported, and the report's
  sections, compared with `PREVIOUS`'s when given.
- `luatex/clock-check` on a trace (doc/luatex-clock.md) says
  whether the tags still land on their characters; the import does not
  run it (it needs fontTools).
- Not covered yet, to do by hand or in later stages: polls inside a step (a long Lua callback is
  not interruptible), the kpathsea calls as primitives of a host, and the
  formats of the bundles of an application (made by the compartment itself:
  the compartment reads only its own formats).
