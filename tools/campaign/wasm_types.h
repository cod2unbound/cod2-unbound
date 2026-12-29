/* The reconstructed 32-bit headers declare their own jmp_buf. Keep that
   legacy typedef private and use the SDK type for all campaign jumps. */
#define jmp_buf SpLegacyJmpBuf
#include "common_types.h"
#undef jmp_buf
#include <setjmp.h>
