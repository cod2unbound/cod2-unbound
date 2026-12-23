#include "common_types.h"
#include "imports.h"
#include "cl_box.h"
#include "cl_web_question.h"
#include <string.h>

extern int Com_sprintf(char *dest, int size, const char *fmt, ...);
extern void Com_Printf(const char *fmt, ...);
extern int Sys_OpenWebPage(const char *address);

enum { WEB_NONE, WEB_ASKED, WEB_SHOWN };
enum { WEB_YES, WEB_NO };

static int webState;
static webAddress_t webPage;
static char webFile[64];

static void WebQuestion_Done(int button)
{
    (void)button;
    webState = WEB_NONE;
}

static void WebQuestion_Show(const char *title, const char *sentence, clBox_t *box)
{
    box->title = title;
    box->lines[0].kind = CL_BOX_TEXT;
    box->lines[0].text = sentence;
    box->lines[1].kind = CL_BOX_NAME;
    box->lines[1].text = webPage.host;
    box->lines[2].kind = CL_BOX_ADDRESS;
    box->lines[2].text = webPage.text;
    CL_BoxOpen(box);
    webState = WEB_SHOWN;
}

static void WebQuestion_Answer(int button)
{
    clBox_t box;
    char title[64], sentence[256];

    webState = WEB_NONE;
    if (button != WEB_YES)
        return;
    memset(&box, 0, sizeof(box));
    box.buttons[0] = "Exit";
    box.result = WebQuestion_Done;
    if (Sys_OpenWebPage(webPage.text)) {
        Com_Printf("Opened in your browser: %s\n", webPage.text);
        Com_sprintf(sentence, sizeof(sentence), "Get %s there, then join the server again.", webFile);
        WebQuestion_Show("The page is open in your browser", sentence, &box);
    } else {
        Com_Printf("Could not open in your browser: %s\n", webPage.text);
        Com_sprintf(title, sizeof(title), "The page couldn%st be opened", CL_BoxApostrophe());
        Com_sprintf(sentence, sizeof(sentence),
                    "Open this address in your browser yourself to get %s, then join the server again.", webFile);
        WebQuestion_Show(title, sentence, &box);
    }
}

void CL_WebQuestionAsk(const webAddress_t *address, const char *file)
{
    const char *slash = strrchr(file, '/');

    webPage = *address;
    CL_PlainFileName(webFile, sizeof(webFile), slash ? slash + 1 : file);
    if (!webFile[0])
        Com_sprintf(webFile, sizeof(webFile), "a file");
    CL_BoxHoldKeys();
    webState = WEB_ASKED;
}

void CL_WebQuestionPointer(int pointerX, int pointerY)
{
    if (webState == WEB_SHOWN)
        CL_BoxPointer((float)pointerX, (float)pointerY);
}

void CL_WebQuestionFrame(int pointerX, int pointerY)
{
    clBox_t box;
    char sentence[256];

    if (webState == WEB_NONE)
        return;
    if ((*(clientConnection_t **)imp_clc)->state != CA_DISCONNECTED) {
        /* The player went on, from the console or a link: the question is over. */
        if (webState == WEB_SHOWN)
            CL_BoxClose();
        webState = WEB_NONE;
        return;
    }
    if (webState == WEB_ASKED) {
        memset(&box, 0, sizeof(box));
        Com_sprintf(sentence, sizeof(sentence), "This server asks you to get %s from a web page:", webFile);
        box.lines[3].kind = CL_BOX_TEXT;
        box.lines[3].text = "It opens in your browser. The game keeps running.";
        box.buttons[WEB_YES] = "Yes";
        box.buttons[WEB_NO] = "No";
        box.chosen = box.escape = WEB_NO;
        box.result = WebQuestion_Answer;
        WebQuestion_Show("Open this web page?", sentence, &box);
    }
    CL_BoxPointer((float)pointerX, (float)pointerY);
    CL_BoxDraw();
}
