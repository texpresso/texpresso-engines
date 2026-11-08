# The XDV mode of LuaTeX

`tools/luatex/luatex-xdv.patch` (applied by `build-retcon` with `CLOCK=1`
or `TAGS=1`, after `luatex-input-clock.patch`) adds
`--output-format=xdv`: LuaTeX in its PDF mode, whose output is written as
DVI with the specials of dvipdfmx. The documents see the PDF mode
(`\outputmode` 1, `\pdfextension`, `\saveboxresource`, the drivers of LaTeX
for LuaTeX, Lua code testing `tex.outputmode`); the output is pages of DVI,
which a previewer draws one by one as they are shipped out, and which
xdvipdfmx turns into a PDF. This file lists everything that mode needs,
in the engine and around it; it is kept up to date with the patch.

Why not the DVI mode: there, LaTeX's drivers are dvipdfmx's
(`dvipdfmx.def`, `pgfsys-dvipdfmx.def`...) only if a document asks for
them, and the PDF-only parts of LuaTeX (`\pdfextension`, the image
resources, `pdf.*` in Lua) are not there at all. Why not the PDF mode: a
PDF is written whole, at the end; its pages cannot be drawn while the
document is typeset, nor restored by retcon (the PDF writer seeks in its
file and keeps state outside the compartment).

## 1. The engine: luatex-xdv.patch

The frontend is untouched: the nodes are those of the PDF mode. Only
the backend differs, a new entry in LuaTeX's table of backends.

- **The option** (`lua/luainit.c`): `--output-format=xdv` sets
  `\outputmode` to 1 and `xdv_output`.
- **The backend** (`tex/backend.c`, `tex/backend.h`): one more entry,
  `XDV_BACKEND` (`MAX_OMODE + 1`), filled by
  `init_xdv_backend_functions`; the PDF mode with `xdv_output` uses it.
- **The DVI writer** is the one of the DVI mode (`dvi/dvigen.c`), and the
  new backend is in `dvi/xdvgen.c`, included at the end of `dvigen.c` (one
  unit, for commode's units and their flags). `dvigen.c` gains
  `dvi_special_string` (a special from a C string) and:
  - the fonts of luaotfload (two bytes, a font file) are defined as its
    `dvi` module defines them, for xdvipdfmx: the checksum `LuaF`, the name
    `[file]:options` (`index=`, `extend=`, `slant=`, `embolden=`), and
    their glyphs are set by index (`xdv_native_font`, `xdv_glyph_code`,
    `xdv_font_name`);
  - the tags of the input clock are written for the glyphs in this mode
    too (`pdf/pdffont.c`).
- **What PDF mode does beyond glyphs and rules**, as specials of dvipdfmx
  (`xdvgen.c`):

  | PDF mode | special |
  | --- | --- |
  | literals (`\pdfextension literal`, `pdf.print`) | `pdf:literal [direct]` |
  | save, restore, setmatrix | `x:gsave`, `x:grestore`, `pdf:literal a b c d 0 0 cm` |
  | color stacks | `pdfcolorstackinit`, `pdfcolorstack` (initial literal from `colorstack_init_literal`, `pdf/pdfcolorstack.c`) |
  | objects (`\pdfextension obj`, `pdf.obj`) | `pdf:obj`, `pdf:stream`, `pdf:fstream` |
  | box resources (forms) | `pdf:bxobj`, `pdf:exobj`, `pdf:uxobj` (scaled with `pdf:btrans`) |
  | image resources | `pdf:image` (below) |
  | annotations, links | `pdf:ann`, `pdf:bann`, `pdf:eann` (nested links: the outer one) |
  | destinations | `pdf:dest` |
  | page size, page resources | `pdf:pagesize`, `pdf:put @resources` |
  | user rules with a callback | between `pdf:bcontent` and `pdf:econtent` |

  The object numbered *n* is named `@luatexn` in dvipdfmx: the PDF code
  given to the specials has its `n 0 R` rewritten (strings left as they
  are).
- **Objects are written in pages.** The specials of dvipdfmx are in pages,
  so no object is written at once: `\immediate` objects and forms
  (`pdf/pdfobj.c`, `lua/lpdflib.c`, `tex/extensions.c`) wait. The objects
  made since the last page are written at the beginning of a page, those
  made while it was built at its end. An object reserved without its data
  (`reserveobjnum`) waits until it has it; dvipdfmx resolves forward
  references to named objects, across pages too, and takes a `pdf:put`
  into an object after the pages that refer to it.
- **The end of a page** (`eop`) is written at once, unless an object
  reserved by then has no data yet (`xdv_any_unfilled`): it may be filled
  after the last page, and xdvipdfmx ignores what follows the last `eop`.
  Then the `eop` waits for the next page, or for the end of the document
  (`xdv_finish_file`), which writes the objects first. A previewer gets
  such a page one page late (section 3). In practice: pgf without the hook
  of section 2, and l3pdfmanagement (`\DocumentMetadata`), which fill
  their objects at the end of the document.
- **Images** (`image/writeimg.c`, `lua/limglib.c`): read by LuaTeX as in
  the PDF mode (their size, their boxes), never written: they are placed by
  their file names, `pdf:image width W height H page P pagebox B clip 0
  bbox ...`. The bbox is that of the image (as `dvipdfmx.def` does: without
  it xdvipdfmx does not move the origin of a cropped PDF), with `clip 0`
  (xdvipdfmx clips to a user bbox without the `/Rotate` of the page); for a
  page turned by 90 or 270 degrees, width and height are those before the
  turn, which xdvipdfmx does itself. Once its info is read, the file of a
  PNG, JPEG or JPEG 2000 image is closed and libpng's structures freed
  (`flush_png_info`...): the image is never written.

## 2. Around the engine

- **The I/O of outside libraries.** In commode's build, files are the
  handles of retcon's restorable I/O. libpng and pplib, outside the
  compartment, would read them with libc's `fread`, or open the file by its
  name. Aliased in `tools/luatex/luatex.trail`, with shims in
  `tools/luatex/kpse-io.c`:
  - `png_init_io` → `kpse_io_png_init_io`: a read function on the handle;
  - `ppdoc_load` → `kpse_io_ppdoc_load`: the file read through the handles
    into a buffer, given to `ppdoc_mem` (which frees it).

  The driver of texpresso.app has the same shims in `engine/src/lio.c`
  (with the aliases `retcon_io_fseeko64`, `retcon_io_ftello64`).
- **The format** (`tools/luatex/xdv-pgf.tex`, put in the format just
  before `\dump`): pgf's resources (ExtGState, Pattern, ColorSpace) in the
  page resources, inline, instead of three objects reserved at the first
  use and filled at the end of the document (`\pgfutil@everybye`), so that
  the end of each page is written at once. It hooks `pgfrcs.sty` (pgf
  reads its driver files with the primitive `\input`, which has no hook).
  Left out when l3pdfmanagement is active: pdfmanagement-firstaid has its
  own path for pgf, and l3pdfmanagement fills its own objects at the end,
  so those documents keep the late `eop`. `check` makes its format with
  it when `OUTPUT=xdv`; so does texpresso.app (`engine/src/rmain.c`).
- **The drivers of LaTeX** need nothing: they are those of the PDF mode
  (`luatex.def`, `pgfsys-luatex.def`, hyperref's `hluatex`), the format is
  `lualatex.ini` as it is.
- **A previewer** (texpresso.app's renderer):
  - reads the objects (`pdf:obj`, `pdf:stream`, `pdf:put`, forms) as they
    come, and draws a page with what it has: an object may be defined
    after the pages that refer to it, so a page drawn with missing objects
    is drawn again when they come (`PdfStore.missing`, `ui/preview.js`);
  - takes a page as complete at its `eop`, so a late `eop` (section 1)
    delays it by one page.
- **The export** is xdvipdfmx on the XDV. What follows the last `eop` is
  lost there, silently: hence the rule for the `eop`.

## 3. Limits

- Image transforms (`\useimageresource` with a transform) are ignored,
  with a warning.
- The document-wide entries (outlines, the info dictionary, the catalog,
  threads) are not written, nor the objects made after the last page
  unless its `eop` waited for them.
- PostScript graphics (`.ps`, `.eps`): not in the PDF mode
  ("Unknown graphics extension"), as with `lualatex`.
- Link rectangles are dvipdfmx's (from the boxes of the text), not those
  of LuaTeX.
- l3pdfmanagement documents, and pgf without the hook of the format, show
  each page one page late.

## 4. Checks

- `tools/luatex/check` with `OUTPUT=xdv`: the walks of the documents in
  this mode, and `docs/images.tex` (PNG, JPEG, PDF, clipped, rotated,
  TikZ transparency on two pages).
- Outside commode: documents typeset in the PDF mode and in this mode
  then xdvipdfmx, their pages compared as images (TikZ with transparency,
  patterns, fadings and shadings, with and without the hook; hyperref;
  graphics; rotated PDFs; luaotfload's fonts and features, Japanese,
  unicode-math, MetaPost), and a corpus of arXiv papers: the differences
  left are antialiasing, link rectangles, PostScript.

## 5. Packages

- **luatexja** refuses the DVI mode; in this one it runs as with
  `lualatex`, horizontal and vertical (`\tate`), with no change to the
  engine. Its caches (`luatex-cache/luatexja/*.lua.gz`, `*.luc`) are
  looked for with lualibs's `file.is_readable`, which, without
  `lfs.isreadablefile`, is `lfs.attributes(name).permissions`: a file
  layer that answers "directory" for a missing name must not do it for
  these (texpresso.app, `lio_dir` in `engine/src/lio.c`).
- **piton**, `transparent`, luamplib: as in the PDF mode (tagpdf's structure tree is a document-wide entry, not written).
- **minted** runs its Python executable, `latexminted`, through the
  restricted shell escape (`latexminted` is in TeX Live's
  `shell_escape_commands`), and talks to it through files. texpresso.app
  answers it in its worker (`app/minted.js`: Pygments' styles, the code
  split by highlight.js), from `lio_system`; native TeXpresso can run the
  real one. Not specific to this mode.
