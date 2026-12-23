#ifndef CL_WEB_QUESTION_H
#define CL_WEB_QUESTION_H

#include "cl_web_address.h"

/* A server asked the player to get a file from a web page. Asks them over the main
   menu, once the connection has ended, and opens the page only on Yes. */
void CL_WebQuestionAsk(const webAddress_t *address, const char *file);

/* From the menus, once per frame and before the pointer is drawn there. */
void CL_WebQuestionFrame(int pointerX, int pointerY);
/* From the menus when the pointer moves: a click can follow in the same frame. */
void CL_WebQuestionPointer(int pointerX, int pointerY);

#endif
