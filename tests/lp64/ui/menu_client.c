/* The menu harness supplies its own renderer. Keep the client's real
 * reliable queue and packet writer, without replacing those stand-ins. */
#define CL_TextWidth Unused_CL_TextWidth
#define CL_RegisterFont Unused_CL_RegisterFont
#define CL_NormalizedTextScale Unused_CL_NormalizedTextScale
#include "PC/client_mp/cl_main_mp.c"
