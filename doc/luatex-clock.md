# The input clock of LuaTeX

LuaTeX built by `tools/luatex/build-retcon` with `CLOCK=1` (or `TAGS=1`)
knows where each glyph of its output comes from in the input: the place
of its character, a position of the *input clock*. This is the feature
TeXpresso's XeTeX has (`tools/xetex-input-clock.patch`), for the caret,
the selection and clicks between a source and its preview. For now it is
native LuaTeX only, checked here; texpresso.app does not use it yet.

## 1. What it is

- **The clock.** Each byte of each line read, and the end of each line,
  gets a position, given to whole lines as they enter the buffer. The
  position of the last token read is `cur_tag`. A log maps the clock back
  to files: an entry (clock, file, byte offset, parent) wherever the
  positions stop following the bytes of one file. The parent of the
  entries of a file is the place of its name in the `\input`. The lines of
  pseudo files (`\scantokens`), of Lua strings (`tex.print`), of `\read`
  and of the terminal have file -1. The clock starts at 1: tag 0 is no
  place (the tokens of the format).
- **The tags** (`TAGS=1`). commode's tag pass (doc/annotations.md,
  section 3) carries the place of each token along the token lists, with
  `tools/luatex/luatex.tags`: the tokens of `fixmem` (`token_info`), and
  `cur_tok`, `cur_cs`, `cur_chr`, `cur_cmd`. Without it, a token read from
  a list takes the place of the last one read from a file.
- **The contexts of the macro calls**, as in XeTeX: a context is a call
  (the place of the name of the macro) in a context, interned
  (`input_clock_intern`); 0 is outside any call. The tokens read from an
  input level have its context (`cur_ctx`): a macro gets that of its call,
  its parameters that of the caller, a file or another token list that of
  the last token read when it began. A tail call is made in the caller of
  the macros it ends. A macro whose name has no place (from the format) is
  called in the context it is called from.
- **The glyphs.** A glyph node holds the place of its character in its two
  synctex fields (`synctex_tag_glyph`: the place; `synctex_line_glyph`: the
  context of the macro calls), set when the glyph is made
  (`new_char`, `new_glyph`: the tag of the character; otherwise, as for
  glyphs made by Lua, `cur_tag`). Copies keep them, and the font
  processing in Lua, which changes the characters (luaotfload, glyph
  indices in DVI mode), leaves them: ligatures have the place of their
  first character. Math characters have it too, in one more word of the
  math kernel nodes (`math_tag`), given to the glyphs made from them.
- **The output.** In DVI mode, operations 250 before the glyphs give their
  tags, in runs: the format of TeXpresso's XDV (`dvi_glyph_tag` in
  `dvigen.c`). Other DVI readers do not know them: strip them first
  (`tools/xdv-strip-tags`).

The synctex fields of the glyphs no longer hold synctex's data: LuaTeX's
own SyncTeX is wrong for glyphs with this patch.

## 2. Checking it

    CLOCK=1 or TAGS=1 [TAG_CHECK=1] tools/luatex/build-retcon LUATEX_DIR OUT
    INPUT_CLOCK_TRACE=doc.trace OUT/luatex --fmt=... --output-format=dvi doc.tex
    tools/luatex/clock-check doc.trace

The trace lists the glyphs shipped out (tag, context, character, font,
tounicode), the files, the fonts used, the log and the contexts. `clock-check` resolves
each tag to a byte of a file and compares the character there with the
glyph's (for OpenType fonts, mapped back from the glyph index through the
cmap of the font, with fontTools; a ligature matches the characters it
decomposes to). On tools/luatex/docs, with `TAGS=1`:

| | glyphs | at their character | elsewhere | pseudo files |
|---|---|---|---|---|
| hello | 10,449 | 9,647 (92%) | 798 | 1 |
| big100 | 903,843 | 888,798 (98.3%) | 9,906 | 5,139 |

The glyphs elsewhere are made by macros: numbers (`\the\n`, section
numbers, dates), and big operators whose `\mathchardef` is in a package.

The contexts: each call should be at the name of a macro. On big100,
92,718 contexts, 83,267 at a control sequence, 569 from pseudo files, and
8,882 elsewhere: macros named by `\csname` (`\ds@letterpaper` from the
option `letterpaper`), whose name token has the place of the last
character read, as in XeTeX; up to 42 calls deep.

With `TAG_CHECK=1` the tags are checked at every read (hello: 40 million
reads, big100: 2.3 billion; 0 mismatches). `tools/luatex/check` runs the
random walks on a `TAGS=1` build as on any other: the DVIs, tags included,
are identical to those of runs without checkpoints, and the hashes of the
compartment, planes of tags included, match.

**Cost** (big100, the first pass, medians of 3 runs): with the tags and
the contexts, 7.40 s against 6.85 s without checkpoints (+8%), 9.83 s
against 8.91 s with one every 10 steps (+10%); the clock alone (without
the tag pass) is about +3%.

## 3. Not done yet

- The errors, the history of the meanings and catcodes, and the queries
  of the driver that XeTeX's patch has.
- The lines of `\read`, of `\scantokens` and of Lua strings as their own
  files (they are pseudo, file -1, here).
- wasm, the import pipeline (`tools/luatex/import` builds without the
  clock), and texpresso.app.
