#ifndef CG_DEMO_BAR_H
#define CG_DEMO_BAR_H

/* The control bar over a recording: its drawing, its pointer and its keys. In a match, in a timedemo and in
 * a recording in which the mouse and the bar's keys are left alone, none of this draws or takes anything. */

struct displayContextDef_s;
struct rectDef_s;

#if defined(COD2_X64) && !defined(DEDICATED)
void CL_DemoBarReset(void);
void CL_DemoBarDraw(void); /* after the picture, before the menus */
/* 1: the bar takes the key. Before the free camera and before any other use of it. */
int CL_DemoBarKeyEvent(int key, int down, int repeated);
/* 1: a control has been used in this recording, so a key without a meaning must not end it. */
int CL_DemoBarUsed(void);
/* 1: this binding still runs then. */
int CL_DemoBarPasses(const char *binding);
void CL_DemoBarMouse(int dx, int dy);
void CL_DemoBarMouseTo(int x, int y); /* in the menus' 640 by 480 */
int CL_DemoBarWantsFacts(void);

/* What the bar covers, by its place on the screen; see "The lower HUD" in cg_demo_bar.c. */
int CG_DemoBarShown(void);
int CG_DemoBarHides(float top, float height);
int CG_DemoBarHidesItem(const struct displayContextDef_s *dc, const void *rect);
int CG_DemoBarHudHidden(void);
#else
static inline void CL_DemoBarReset(void) {}
static inline void CL_DemoBarDraw(void) {}
static inline int CL_DemoBarKeyEvent(int key, int down, int repeated)
{
    (void)key;
    (void)down;
    (void)repeated;
    return 0;
}
static inline int CL_DemoBarUsed(void)
{
    return 0;
}
static inline int CL_DemoBarPasses(const char *binding)
{
    (void)binding;
    return 1;
}
static inline void CL_DemoBarMouse(int dx, int dy)
{
    (void)dx;
    (void)dy;
}
static inline void CL_DemoBarMouseTo(int x, int y)
{
    (void)x;
    (void)y;
}
static inline int CL_DemoBarWantsFacts(void)
{
    return 0;
}
static inline int CG_DemoBarShown(void)
{
    return 0;
}
static inline int CG_DemoBarHides(float top, float height)
{
    (void)top;
    (void)height;
    return 0;
}
static inline int CG_DemoBarHidesItem(const struct displayContextDef_s *dc, const void *rect)
{
    (void)dc;
    (void)rect;
    return 0;
}
static inline int CG_DemoBarHudHidden(void)
{
    return 0;
}
#endif

#endif
