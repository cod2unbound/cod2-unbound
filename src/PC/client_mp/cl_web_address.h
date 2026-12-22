#ifndef CL_WEB_ADDRESS_H
#define CL_WEB_ADDRESS_H

/* A web page's address that came from a server: checked once, kept once. What the
   player reads and what is opened are both taken from this copy. */
typedef struct {
    char text[256]; /* the whole address, exactly as it is opened */
    char host[256]; /* the host in it, without the port */
} webAddress_t;

/* 1 and *address filled for an http or https address with a plain host; 0 and
   *address empty for anything else. */
int CL_CheckWebAddress(const char *text, webAddress_t *address);

/* A file name from a server as plain text: no colour codes, no control characters. */
void CL_PlainFileName(char *out, int size, const char *name);

#endif
