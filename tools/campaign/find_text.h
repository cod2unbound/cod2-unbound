#ifndef SP_FIND_TEXT_H
#define SP_FIND_TEXT_H
#include <string.h>
#include <strings.h>

/* Menu commands and model names are ASCII. MinGW has no strcasestr. */
static inline const char *SpFindText(const char *action, const char *word)
{
    size_t length = strlen(word);
    for (; *action; ++action)
        if (!strncasecmp(action,word,length)) return action;
    return NULL;
}

#endif
