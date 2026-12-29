/* The web client normally supplies this scanner storage in its data
   image. The standalone campaign compiler does not load that image. */
#include "common_types.h"
int yychar, yynerrs, yyleng, yy_n_chars, yy_start, yy_did_buffer_switch_on_eof;
stype_t yylval;
FILE *yyin, *yyout;
char *yytext, yy_hold_char, *yy_c_buf_p, *yy_last_accepting_cpos;
sval_t yaccResult, g_dummyVal;
unsigned g_out_pos, g_sourcePos;
unsigned char g_parse_user;
YY_BUFFER_STATE yy_current_buffer;
yy_state_type yy_last_accepting_state;
