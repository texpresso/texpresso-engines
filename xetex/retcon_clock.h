/* The input clock of the compartment (xetex/patches/input-clock.patch), read by
   the outside between the compartment calls. (Not const: the compartment
   changes them between the reads, and a compiler may keep the value of a
   const object across calls, as clang does in the wasm build.) */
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
/* The contexts of the macro calls: numbered by the compartment only when
   something keeps them, each given to the outside as it is numbered
   (ttstub_input_clock_call, which the outside defines: it keeps them); the
   count, which a backtrack restores (the outside drops those after) */
extern int32_t input_clock_call_count;
void ttstub_input_clock_call(uint32_t id, uint32_t parent, uint32_t tag);
/* the leaves (tokens and characters read in a call, flagged in their tag):
   kept in the compartment, their count */
extern int32_t input_clock_leaf_count;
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
/* the place being read in the innermost file (0: none) */
uint32_t input_clock_position(void);
/* the breakpoint: the engine yields as it reads the clocks from lo to hi
   (none: lo > hi) in a file, once */
void input_clock_set_break(uint32_t lo, uint32_t hi);
/* the replacement text of a macro (code points; -1: not a macro) */
int32_t input_clock_cs_text(int32_t p, int32_t *text, int32_t max);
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
