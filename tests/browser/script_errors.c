/* See script_errors.py. The native error test, for the browser's 32-bit build:
 * the engine declares jmp_buf itself, so <setjmp.h> cannot be included. */
#define main Recovery_UnusedCallbackTests /* as the included test does, before the types */
#include "common_types.h"
#define g_classMap Host_UnusedClassMap /* the real one is in scr_variable.c */
#define _SETJMP_H
extern int setjmp(jmp_buf place) __attribute__((returns_twice));
extern void longjmp(jmp_buf place, int value) __attribute__((noreturn));
extern void Scr_MakeArray(void);
extern void Scr_AddArray(void);
#include "../lp64/script/f1_error_recovery.c"

/* The scanner's variables, which the browser build keeps in src/blobs/bss.c. */
int yychar, yynerrs, yyleng, yy_n_chars, yy_start, yy_did_buffer_switch_on_eof;
stype_t yylval;
FILE *yyin, *yyout;
char *yytext, *yy_c_buf_p, *yy_last_accepting_cpos, yy_hold_char;
sval_t yaccResult, g_dummyVal;
unsigned int g_out_pos, g_sourcePos;
unsigned char g_parse_user;
YY_BUFFER_STATE yy_current_buffer;
yy_state_type yy_last_accepting_state;
