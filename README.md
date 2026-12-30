# texpresso-engines

The TeX engines of TeXpresso, XeTeX and LuaTeX, made backtrackable by
[commode](https://github.com/texpresso/commode)'s retcon tool: checkpoints of the whole engine, cheap
enough to take while a document is typeset, so that an edit restarts the
engine from the last checkpoint before it instead of from the beginning;
and tags, the place in the input of every token and glyph, for the caret
and the selection in the preview.

They are used by [TeXpresso](https://github.com/texpresso/texpresso-classic)
(native, Linux and Windows) and
[texpresso.app](https://github.com/texpresso/texpresso.app) (wasm, in the
browser), as a
submodule: each has its own driver, the code that runs the engine, gives it
files and reads its output.

## AI-assisted development

This repository was developed with AI assistance. We apologize to users who prefer to avoid AI-assisted tools. The earlier TeXpresso and the first prototype of this major version were developed manually; AI assistance helped with later development. We ask contributors to use AI responsibly.

## Layout

- `xetex/`: TeXpresso's XeTeX, from Tectonic's C.
  - `source/`: the engine (`engine/`), dvipdfmx (`dpx/`) and the layout of
    the text (`layout/`); `windows/`: what Windows lacks (fontconfig).
  - `patches/`: applied before commode, the input clock (`input-clock.patch`:
    the place of each token) and checks; `xetex.trail`, `xetex.tags`: the
    annotations of retcon.
  - `build-retcon`: the generation, and the checks against the reference
    engine (`build-reference`, `compare`, `corpus/`, `input-clock-check`);
    `check/`: the driver the checks run, with what it needs of TeXpresso.
- `luatex/`: LuaTeX 1.27, imported from TeX Live's sources (`import`).
  - its patches (`luatexdir.patch`, `lua53.patch`, `lua53-gengc.patch`: the
    collector of Lua 5.4 and its generational mode, `luatex-input-clock.patch`,
    `luatex-xdv.patch`: the PDF mode written as DVI), `luatex.trail`,
    `luatex.tags`;
  - `build-retcon` (generation and checks), `check`, `clock-check`, `docs/`;
  - what its outside links, vendored: `pplib/`, `zziplib/`, `include/`
    (kpathsea's headers).
- `tools/`: `regenerate` (the generation, run by make), `commode.sh` (where
  commode is), `xdv-strip-tags`, `wasm/`, `mingw-stubs/`.
- `nix/`: the pinned environment of the generation (`make pinned`), and the
  libraries of the Windows build.
- `doc/`: LuaTeX's input clock, import and XDV output.

## Building

The code of the engines is generated, not kept in the repository: commode
must be installed, with opam (`opam pin add .` in a checkout of it), or given
by `COMMODE_PREFIX=DIR`, a prefix with `bin/commode` and
`share/commode/runtime` (`_build/install/default` of a checkout):

    make                         # build/TARGET/xetex, build/TARGET/luatex
    make TARGET=windows-x86_64   # with WIN_DEPS (nix/windows-deps.nix)

It is generated again only when its inputs change (the sources, patches,
annotations, or commode). The first LuaTeX takes longer: its sources are
fetched from TeX Live's repository and built, in `build/work`, to know
how it is compiled.

The programs using the engines include `engines.mk`, which gives the
directories of the code (`XETEX_GEN`, `LUATEX_GEN`) and generates it when
needed.

The generated code can be kept in the repository instead: `make freeze`
copies `build/TARGET` to `generated/TARGET`, which `engines.mk` then uses
as it is, with no commode needed. Generated in the pinned environment
(`make pinned COMMODE_SRC=../commode`), it is the same on every machine.

## Checks

    make check-xetex    # the corpus: outputs, random walks, input clock
    make check-luatex   # random walks on luatex/docs

They need TeX Live. See the comments at the top of each script for their
variables.

## License

The files written for TeXpresso are under the MIT license (LICENSE); the
engines' sources keep their own licenses (NOTICE). As built, the engines
(LuaTeX, and XeTeX with dvipdfmx) are under the GNU General Public License,
version 2 or later.
