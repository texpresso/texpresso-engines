/* The input clock of the LuaTeX compartment (luatex-input-clock.patch, with
   the API of xetex/patches/input-clock.patch), read by the outside between the
   compartment calls. (Not const: the compartment grows the arrays, and
   the outside must read the pointers again after each call.) */
#ifndef RETCON_CLOCK_H
#define RETCON_CLOCK_H
#include <stdint.h>
typedef struct { uint32_t clock; int32_t file; uint64_t offset; uint32_t parent; } input_clock_entry;
typedef struct { uint32_t parent, tag; } input_clock_call;
extern uint32_t input_clock, cur_tag;
/* the tag of the token whose characters are printed (by \write...), or 0 */
extern uint32_t input_clock_print_tag;
extern input_clock_entry *input_clock_log;
extern int32_t input_clock_log_len;
extern char **input_clock_files;
extern int32_t input_clock_file_count;
extern input_clock_call *input_clock_calls;
extern int32_t input_clock_call_count;
/* Queries (they change nothing): the control sequence of a name (code
   points), and the place of the definition of its meaning (0: none), with
   its kind (0 undefined, 1 a macro, 2 something else) */
int32_t input_clock_cs_lookup(const int32_t *name, int32_t len);
uint32_t input_clock_cs_place(int32_t p, int32_t *kind);
/* the control sequences with a name of several characters, after p (0:
   the first; 0 after the last), their names, the catcodes */
int32_t input_clock_cs_next(int32_t p);
int32_t input_clock_cs_name(int32_t p, int32_t *name, int32_t max);
int32_t input_clock_catcode(int32_t c);
/* the replacement text of a macro (code points; -1: not a macro) */
int32_t input_clock_cs_text(int32_t p, int32_t *text, int32_t max);
/* The history of the meanings and catcodes: each change at its clock,
   with the value it replaces (p >= 0: a control sequence, its kind and
   place; p = -1 - c: the catcode of c) */
typedef struct { uint32_t clock; int32_t p, old; uint32_t old_place; } input_clock_change;
/* in segments of INPUT_CLOCK_CHANGE_SEG: the change i at
   input_clock_change_at(i) */
#define INPUT_CLOCK_CHANGE_SEG 65536
extern input_clock_change *const *const input_clock_change_segs;
extern const int32_t input_clock_change_count;
static inline const input_clock_change *input_clock_change_at(int32_t i)
{
  return &input_clock_change_segs[i / INPUT_CLOCK_CHANGE_SEG][i % INPUT_CLOCK_CHANGE_SEG];
}
/* The errors, by index: the message (text_len bytes of UTF-8 at text in
   input_clock_error_texts), the place being read in a file (raised), the
   control sequence at fault (cs, 0 if a character token or none) and the
   tag of the token (guilty), the context of the macro calls (ctx). The
   control sequences below INPUT_CLOCK_SINGLE_BASE are active characters,
   their names one character. */
typedef struct { uint32_t raised, guilty, ctx; int32_t cs, text, text_len; } input_clock_error;
extern input_clock_error *input_clock_errors;
extern int32_t input_clock_error_count;
extern char *input_clock_error_texts;
#define INPUT_CLOCK_SINGLE_BASE 1114113
#endif
