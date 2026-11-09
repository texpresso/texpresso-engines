# The input clock of LuaTeX

LuaTeX built by `tools/luatex/build-retcon` with `CLOCK=1` (or `TAGS=1`)
knows where each glyph of its output comes from in the input: the place
of its character, a position of the *input clock*. This is the feature
TeXpresso's XeTeX has (`tools/xetex-input-clock.patch`), for the caret,
the selection and clicks between a source and its preview. For now it is
checked here, native and wasm (`WASM=DIR`); texpresso.app does not use
it yet.

## 1. What it is

- **The clock.** Each byte of each line read, and the end of each line,
  gets a position, given to whole lines as they enter the buffer. The
  position of the last token read is `cur_tag`. A log maps the clock back
  to files: an entry (clock, file, byte offset, parent) wherever the
  positions stop following the bytes of one file. The parent of the
  entries of a file is the place of its name in the `\input` (of a line of
  `\read`, the place of the `\read`). The files of `\read` have their
  serial and offsets as those of `\input`. The clock starts at 1: tag 0 is
  no place (the tokens of the format).
- **The kept texts.** The lines that cannot be read again from a file are
  kept by the engine as they are read, each with a newline, in files whose
  text is `input_clock_file_text` (NULL for the others): one text for all
  the pseudo files of `\scantokens` and `\scantextokens`
  (`<\scantokens>`), one for the lines printed by Lua (`<tex.print>`),
  one for the terminal (`<terminal>`, the command line included), and one
  per file read through a Lua reader (`open_read_file`) or a pipe, under
  its name. The parents of the entries tell the invocations apart. So
  every place has a text: no file -1 is left.
- **The lines of `\scantokens`** are placed where their text was read, as
  XeTeX's: `string_to_pseudo` keeps, by the node of each line, the tags of
  its bytes (the spans of the string `token_show` made,
  `input_clock_pseudo_keep`); as the line is read (`pseudo_input`, then
  `input_clock_pseudo_line`), the bytes whose tags follow one another in an
  entry of a file are logged there, as the runs of a shadow, and the rest in
  `<\scantokens>`. The code of `\mintinline` (fvextra reads it again) and
  the text of `\scantokens{...}` are placed in the source. A run of one
  byte is kept only for an escape, or when the byte two away follows in
  the same entry: the format's tokens carry ambient tags, so some lone
  characters (the `x` of `int x = 42;`) stay unplaced.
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
  (`tools/xdv-strip-tags`). Each page is written and flushed at its
  `eop` (`dvi_flush_page`), for the drivers that show the pages as they
  come; the bytes are the same.

- **The driver's queries and histories**, with the API of XeTeX's patch
  (`engine_retcon.c` in TeXpresso): the control sequences
  (`input_clock_cs_lookup`, `_next`, `_name`, `_text`, and `_place`: where
  the current meaning was given, the place of the name in the definition,
  `place eqtb hh.v.RH` in `luatex.tags`), the catcodes of the current
  table (`input_clock_catcode`), the history of the changes of both
  (`input_clock_changes`: hooks in `eq_define`, `geq_define`, `unsave`,
  `set_cat_code`, `unsave_cat_codes`), and the errors
  (`input_clock_errors`: the message captured from the "! " to the end of
  its line in `tprint`, `print_char` and `print_ln`, recorded at `error()`;
  the place where it was raised, the token at fault, the context; `\show`
  messages too). Names are code points; the hash's are UTF-8, active
  characters prefixed by U+FFFF.

- **Text printed from token lists.** The characters of `\meaning`,
  `\detokenize`... are at the tags of their tokens: `show_token_list`
  printing to the current string records spans (offset, tag), and
  `str_toks` gives each token it makes the tag of its span, for the string
  just made (`make_string` counts them); the characters of a control
  sequence are all at its tag. A span goes on while the tags follow the
  bytes (a run: the characters of a text copied, one span for all of
  them), or stay the same; a token of several bytes is never in a run. A `\write` does the same with
  `tokenlist_to_cstring`, and `lprint` names the tag of each byte it
  writes (`input_clock_print_tag`): the outside keeps the runs of bytes
  that are copies of a file (the shadow of the file written), and gives
  them back when the file is read (`luatex_input_shadow`, called by
  `input_clock_line` with the `FILE` read): the clock logs them at the
  places they were copied from, as for the text of beamer's fragile frames
  read back from their `.vrb`. The walk's outside has no shadows
  (`kpse-io.c`).
- **Active characters expanding to themselves.** listings makes each
  character of a listing active, defined as `\lst@ProcessLetter a`: the
  `a` is a token of `listings.sty`. In the expansion of an active
  character, a letter or other character of the same code is made again
  (`get_next_tokenlist`) at the place of the call, from untagged values
  (a store takes the tag of its first tagged operand): the glyphs of a
  listing are at the characters of the source. As in XeTeX's patch.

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

| | glyphs | at their character | elsewhere | untagged |
|---|---|---|---|---|
| hello | 10,449 | 9,648 (92%) | 798 | 3 |
| big100 | 903,843 | 893,937 (98.9%) | 9,906 | 0 |

The glyphs elsewhere are made by macros: numbers (`\the\n`, section
numbers, dates), and big operators whose `\mathchardef` is in a package.

The contexts: each call should be at the name of a macro. On big100,
92,610 contexts, 83,346 at a control sequence, and 9,264 elsewhere
(among them, lines printed by Lua): macros named by `\csname` (`\ds@letterpaper` from the
option `letterpaper`), whose name token has the place of the last
character read, as in XeTeX; up to 42 calls deep.

The meanings: on big100, 21,996 control sequences have a place: 9,015
at their name, 8,007 at another control sequence (defined through a
parameter: `\DeclareRobustCommand\bf` defines `\bf␣`), 4,974 elsewhere
(defined by macros of the format, whose name tokens have no place: the
last character read, as for `\csname`). 725,621 changes (51,416 of
catcodes), about 11 MB. The kept texts are 45 KB. The errors and `\show`
are captured with their messages and places.

`tools/luatex/docs/clock.tex` tests the rest: an undefined control
sequence, `\show`, `\errmessage`, catcodes in a group, `\scantokens`,
`tex.print` and `tex.sprint`, and `\read` of its own source (80 of its
81 glyphs at their character, the lines of `\read` at their offsets).

With `TAG_CHECK=1` the tags are checked at every read (hello: 40 million
reads, big100: 2.3 billion; 0 mismatches). `tools/luatex/check` runs the
random walks on a `TAGS=1` build as on any other: the DVIs, tags included,
are identical to those of runs without checkpoints, and the hashes of the
compartment, planes of tags included, match.

**Cost** (big100, the first pass, medians of 3 runs): with the tags and
the contexts, 7.40 s against 6.85 s without checkpoints (+8%), 9.83 s
against 8.91 s with one every 10 steps (+10%); the clock alone (without
the tag pass) is about +3%.

**wasm** (`TAGS=1 WASM=...`): the same counts as native on big100 (the
clock differs, the format being made by the compartment), and the DVI is
the native one once its tags are stripped. The walks are clean (those of
`tools/luatex/check`, and big100 with two other seeds), with `TAG_CHECK=1`
too (15.5 billion reads, 0 mismatches). First pass of big100, single
runs: 9.20 s against 8.70 s without tags, 11.73 s against 11.40 s with a
checkpoint every 10 steps.

## 3. Not done yet

- texpresso.app.

The import pipeline builds with the clock and the tags
(doc/luatex-import.md): on 1.27.11, the walks are clean native and wasm,
and the 8 DVIs (hello, long, big100, clock; native and wasm) are
upstream's once their tags are stripped.
