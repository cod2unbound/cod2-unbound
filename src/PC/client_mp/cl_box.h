#ifndef CL_BOX_H
#define CL_BOX_H

/* A small box over the picture in the look of the game's own pop-ups: a title over
   the gold line, a few lines of text, and one or two buttons under each other.

   Open it with CL_BoxOpen. While it is open, the owner of the pointer calls
   CL_BoxPointer and then CL_BoxDraw once per frame, and the pointer is drawn after
   it. The keys come by themselves from CL_KeyEvent. The box closes on an answer and
   then calls result, which may open the next box. */

enum { CL_BOX_LINES = 4, CL_BOX_BUTTONS = 2 };

typedef enum {
    CL_BOX_TEXT,    /* white; broken into as many lines as it needs */
    CL_BOX_NAME,    /* larger, in the highlight colour; too long: cut at its front */
    CL_BOX_ADDRESS  /* smaller and dimmer; too long: cut in its middle */
} clBoxKind_t;

typedef struct {
    const char *title;
    struct {
        clBoxKind_t kind;
        const char *text; /* NULL ends the lines */
    } lines[CL_BOX_LINES];
    const char *buttons[CL_BOX_BUTTONS]; /* the second one may be NULL */
    int chosen;                          /* the button Enter presses at first */
    int escape;                          /* the button Escape stands for */
    void (*result)(int button);
} clBox_t;

/* The texts are copied. A key that is down now does not count until it was let go. */
void CL_BoxOpen(const clBox_t *box);
/* Closes it without an answer. */
void CL_BoxClose(void);
int CL_BoxActive(void);

/* Remembers the keys that are down now as held for the box opened next. For a box
   that is opened only after the engine has dropped the connection, which forgets them. */
void CL_BoxHoldKeys(void);

/* Where the pointer is, in the units the menus use: 640 by 480 over the whole screen. */
void CL_BoxPointer(float x, float y);
void CL_BoxDraw(void);

/* From CL_KeyEvent: 1 when the box takes the key. */
int CL_BoxKeyEvent(int key, int down, int repeated, unsigned int time);

/* "..." and "'" as the player's font has them. */
const char *CL_BoxEllipsis(void);
const char *CL_BoxApostrophe(void);

#endif
