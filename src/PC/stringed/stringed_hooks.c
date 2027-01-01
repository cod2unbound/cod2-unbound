#include "common_types.h"
#if COD2_HOSTED
#include "stringed_hooks/01.inc"
#endif
#if COD2_RECONCILED
#define COD2_IMAGE_CONSTANT_4096 4096
#else
#define COD2_IMAGE_CONSTANT_4096 (int)&__mh_execute_header
#endif
#include "imports.h"

#include <string.h>

#if COD2_RECONCILED
#define SEH_LANGUAGE_COUNT 15
#define SEH_LANGUAGE_MAX 14

#endif
#if defined(_MSC_VER)
#define STRINGED_NOINLINE __declspec(noinline)
#else
#define STRINGED_NOINLINE __attribute__((noinline))
#endif

extern const dvar_t *loc_language;
extern const dvar_t *loc_forceEnglish;
extern const dvar_t *loc_translate;
extern const dvar_t *loc_warnings;
extern const dvar_t *loc_warningsAsErrors;
#if defined(COD2_CODX_147) && COD2_CODX_147
#include "strings147.h"
#endif
static char szErrorString[1024];
static int iCurrString;
static char szStrings[2][1024];

__attribute__((used, packed, aligned(4)))
languageInfo_t g_languages[] = {
    { "english", 0 },
    { "french", 0 },
    { "german", 0 },
    { "italian", 0 },
    { "spanish", 0 },
    { "british", 0 },
    { "russian", 0 },
    { "polish", 0 },
    { "korean", 0 },
    { "taiwanese", 0 },
    { "japanese", 0 },
    { "chinese", 0 },
    { "thai", 0 },
    { "leet", 0 },
#if COD2_RECONCILED
    { "czech", 0 },
#else
    { NULL, 0 },
#endif
    { NULL, 0 },
};
static qboolean g_currentAsian;

extern const dvar_t *com_developer;
extern int __mh_execute_header;
extern byte *__DefaultRuneLocale;

extern void SE_Init(void);
extern void SE_ShutDown(void);
extern STRINGED_NOINLINE const char *SE_GetString(const char *pszReference);
extern const char *SE_LoadLanguage(int forceEnglish);
extern qboolean FS_LanguageHasAssets(int iLanguage);
#if !COD2_HOSTED
extern const dvar_t *Dvar_RegisterInt(const char *name, int value, int min, int max, unsigned int flags);
extern const dvar_t *Dvar_RegisterBool(const char *name, qboolean value, unsigned int flags);
#endif
extern void Dvar_SetInt(const dvar_t *dvar, int value);
extern int I_stricmp(const char *s1, const char *s2);
extern void I_strncpyz(char *dest, const char *src, int destsize);
#if COD2_RECONCILED
extern void I_strncat(char *, int, const char *);
#else
extern void I_strncat(char *dest, const char *src, int destsize);
#endif
extern void Com_Printf(const char *fmt, ...);
extern void Com_Error(int level, const char *fmt, ...);
extern const char *va(const char *fmt, ...);

int SEH_GetCurrentLanguage(void);
int SEH_VerifyLanguageSelection(int iLanguageSelection);
void SEH_Init_StringEd(void);
void SEH_Shutdown_StringEd(void);
const char *SEH_GetLanguageName(const int iLanguage);
const char *SEH_StringEd_GetString(const char *pszReference);
qboolean SEH_GetLanguageIndexForName(const char *pszLanguageName, int *piLanguageIndex);
void SEH_InitLanguage(void);
static qboolean SEH_StringEd_SetLanguageStrings(int iLanguage);
void SEH_UpdateLanguageInfo(void);
qboolean Language_IsAsian(void);
unsigned int SEH_ReadCharFromString(const char **ppsText, qboolean *pbIsTrailingPunctuation);
int SEH_PrintStrlen(const char *string);
const char *SEH_SafeTranslateString(const char *pszReference);
const char *SEH_LocalizeTextMessage(const char *pszInputBuffer, const char *pszMessageType, msgLocErrType_t errType);

int SEH_GetCurrentLanguage(void)
{
    return loc_language->current.integer;
}

int SEH_VerifyLanguageSelection(int iLanguageSelection)
{
    int i;

#if defined(COD2_CODX_147) && COD2_CODX_147
    if ((unsigned)iLanguageSelection >= SEH_LANGUAGE_COUNT)
        return 0;
#endif
    if (g_languages[iLanguageSelection].bPresent) {
        return iLanguageSelection;
    }

#if COD2_RECONCILED
    for (i = 0; i < SEH_LANGUAGE_COUNT; i++) {
#else
    for (i = 0; i < 14; i++) {
#endif
#if COD2_RECONCILED
        int candidate = (i + iLanguageSelection) % SEH_LANGUAGE_COUNT;
#else
        int candidate = (i + iLanguageSelection) % 14;
#endif
        if (g_languages[candidate].bPresent) {
            return candidate;
        }
    }

    iLanguageSelection = 0;
    return iLanguageSelection;
}

void SEH_Init_StringEd(void)
{
    SE_Init();
}

void SEH_Shutdown_StringEd(void)
{
    SE_ShutDown();
}

const char *SEH_GetLanguageName(const int iLanguage)
{

#if COD2_RECONCILED
    if ((unsigned int)iLanguage > SEH_LANGUAGE_MAX) {
#else
    if ((unsigned int)iLanguage > 13) {
#endif
        return g_languages[0].pszName;
    }
    return g_languages[iLanguage].pszName;
}

static inline __attribute__((always_inline)) const char *SEH_StringEd_GetString_core(const char *pszReference)
{
    if (!loc_translate || !loc_translate->current.enabled) {
        return pszReference;
    }
    if (pszReference[0] == '\0' || pszReference[1] == '\0') {
        return pszReference;
    }
    return SE_GetString(pszReference);
}

const char *SEH_StringEd_GetString(const char *pszReference)
{
    return SEH_StringEd_GetString_core(pszReference);
}

qboolean SEH_GetLanguageIndexForName(const char *pszLanguageName, int *piLanguageIndex)
{
    int i;

#if COD2_RECONCILED
    for (i = 0; i < SEH_LANGUAGE_COUNT; i++) {
#else
    for (i = 0; i < 14; i++) {
#endif
        if (I_stricmp(pszLanguageName, g_languages[i].pszName) == 0) {
            *piLanguageIndex = i;
            return 1;
        }
    }

    *piLanguageIndex = 0;
    return 0;
}

#if defined(COD2_CODX_147) && COD2_CODX_147
extern const dvar_t *Dvar_RegisterEnum(const char *, const char **, int, unsigned short);
extern const dvar_t *Dvar_RegisterString(const char *, const char *, unsigned short);
extern const dvar_t *Dvar_FindVar(const char *);
extern Bool Dvar_GetBool(const char *);
extern void Dvar_SetString(const dvar_t *, const char *);
static const char *textLanguages[] = {"game", "english", "french", "german", "italian", "spanish", "russian",
    "polish", "czech", "hungarian", "portuguese", "croatian", "turkish", "dutch", "slovenian", "danish", NULL};
static const char *textCodes[] = {"", "EN", "FR", "DE", "IT", "ES", "RU", "PL", "CZ", "HU", "PT", "HR", "TR", "NL", "SL", "DA"};
static const char *installCodes[] = {"EN", "FR", "DE", "IT", "ES", "EN", "RU", "PL", "KO", "ZH", "JA", "ZH", "TH", "EN", "CZ"};
static const dvar_t *textLanguage, *languageInfo, *languageCode;

const char *SEH_TextLanguage(void)
{
    if (textLanguage && (unsigned)textLanguage->current.integer < 16 && textLanguage->current.integer)
        return textLanguages[textLanguage->current.integer];
    return loc_language ? SEH_GetLanguageName(loc_language->current.integer) : "english";
}

static void SEH_RegisterLanguages(void)
{
    static const char *languageNames[SEH_LANGUAGE_COUNT+1];
    static const char *styles[] = {"original", "cod4", "arial", NULL};
    languageNames[0] = "auto";
    for (int i = 1; i < SEH_LANGUAGE_COUNT; ++i)
        languageNames[i] = g_languages[i].pszName;
    loc_language = Dvar_RegisterEnum("loc_language", languageNames, 0, 0x1021);
    const dvar_t *old = Dvar_FindVar("loc_forceEnglish");
    /* Startup registers the enum before the profile runs. Consume the old
       archived flag once, after any explicit text choice has been latched. */
    int migrate = old && (old->flags & 1) && Dvar_GetBool("loc_forceEnglish");
    if (old)
        ((dvar_t *)old)->flags &= ~1;
    loc_forceEnglish = NULL;
    textLanguage = Dvar_RegisterEnum("loc_textLanguage", textLanguages, 0, 0x21);
    if (migrate && !textLanguage->current.integer)
        Dvar_SetInt(textLanguage, 1);
    Dvar_RegisterEnum("cl_fontStyle", styles, 0, 1);
    languageInfo = Dvar_RegisterString("cl_language", SEH_TextLanguage(), 0x42);
    languageCode = Dvar_RegisterString("ui_textLanguageCode", "", 0x40);
}

static void SEH_PublishLanguage(int language)
{
    int text = textLanguage->current.integer;
    Dvar_SetString(languageInfo, SEH_TextLanguage());
    Dvar_SetString(languageCode, text > 0 && text < 16 ? textCodes[text] : installCodes[language]);
}

#endif
void SEH_InitLanguage(void)
{
#if defined(COD2_CODX_147) && COD2_CODX_147
    SEH_RegisterLanguages();
#else
#if COD2_RECONCILED
    loc_language = Dvar_RegisterInt("loc_language", 0, 0, SEH_LANGUAGE_MAX, 0x1021);
#else
    loc_language = Dvar_RegisterInt("loc_language", 0, 0, 13, 0x1021);
#endif
    loc_forceEnglish = Dvar_RegisterBool("loc_forceEnglish", 0, 0x1021);
#endif
    loc_translate = Dvar_RegisterBool("loc_translate", 1, 0x1020);
    loc_warnings = Dvar_RegisterBool("loc_warnings", 0, COD2_IMAGE_CONSTANT_4096);
    loc_warningsAsErrors = Dvar_RegisterBool("loc_warningsAsErrors", 0, COD2_IMAGE_CONSTANT_4096);

    g_currentAsian = ((unsigned int)(loc_language->current.integer - 8) <= 4);
}

qboolean Language_IsAsian(void)
{
    return g_currentAsian;
}

static qboolean SEH_StringEd_SetLanguageStrings(int iLanguage)
{
    const char *pszError;

    if (!g_languages[iLanguage].bPresent) {
        return 0;
    }

#if defined(COD2_CODX_147) && COD2_CODX_147
    SEH_PublishLanguage(iLanguage);
    pszError = SE_LoadLanguage(textLanguage->current.integer == 1);
#else
    pszError = SE_LoadLanguage(loc_forceEnglish ? loc_forceEnglish->current.enabled : 0);
#endif
    if (!pszError) {
        return 1;
    }

#if COD2_SYSTEM_SDK
    /* Mac 1.3 (0x317f1) and Windows 1.3 (0x4ab4b0) stay quiet here when
     * localized files are being ignored; they do not look at developer. */
    {
        extern const dvar_t *fs_ignoreLocalized;
        if (fs_ignoreLocalized && fs_ignoreLocalized->current.enabled) {
            return 0;
        }
    }
#elif defined(__x86_64__) || defined(__aarch64__) || defined(_M_X64) || COD2_WINDOWS_NATIVE

    if (com_developer && com_developer->current.enabled) {
        return 0;
    }
#else
    if (com_developer->current.enabled) {
        return 0;
    }
#endif
    if (!loc_warnings->current.enabled) {
        return 0;
    }

    if (loc_warningsAsErrors->current.enabled) {
        Com_Error(6, "Could not load localization strings for %s: %s", SEH_GetLanguageName(iLanguage), pszError);
        return 0;
    } else {
        Com_Printf("^3WARNING: Could not load localization strings for %s: %s\n", SEH_GetLanguageName(iLanguage), pszError);
        return 0;
    }
}

void SEH_UpdateLanguageInfo(void)
{
    int i;
    int iNumLanguages;

    if (!loc_language) {
        SEH_InitLanguage();
    }

#if defined(COD2_CODX_147) && COD2_CODX_147
    SEH_RegisterLanguages();
#else
#if COD2_RECONCILED
    Dvar_RegisterInt(loc_language->name, 0, 0, SEH_LANGUAGE_MAX, 0x1021);
#else
    Dvar_RegisterInt(loc_language->name, 0, 0, 13, 0x1021);
#endif
    Dvar_RegisterBool(loc_forceEnglish->name, 0, 0x1021);
#endif

    g_currentAsian = ((unsigned int)(loc_language->current.integer - 8) <= 4);

    iNumLanguages = 0;
#if COD2_RECONCILED
    for (i = 0; i < SEH_LANGUAGE_COUNT; i++) {
#else
    for (i = 0; i < 14; i++) {
#endif
        if (FS_LanguageHasAssets(i)) {
            g_languages[i].bPresent = 1;
            iNumLanguages++;
        } else {
            g_languages[i].bPresent = 0;
        }
    }

    if (iNumLanguages <= 0) {
        Com_Printf("^1ERROR: No languages available because no localized assets were found\n");
    }

    if (SEH_StringEd_SetLanguageStrings(loc_language->current.integer)) {
        return;
    }

#if COD2_RECONCILED
    for (i = 0; i < SEH_LANGUAGE_COUNT; i++) {
#else
    for (i = 0; i < 14; i++) {
#endif
        Dvar_SetInt(loc_language, i);
        g_currentAsian = ((unsigned int)(loc_language->current.integer - 8) <= 4);
        if (SEH_StringEd_SetLanguageStrings(i)) {
            return;
        }
    }

    Dvar_SetInt(loc_language, 0);
    g_currentAsian = ((unsigned int)(loc_language->current.integer - 8) <= 4);
}

static int SEH_IsJapaneseDoubleByte(unsigned char lead, unsigned char follow)
{
#if COD2_RECONCILED
    if ((unsigned char)(lead + 0x50) <= 0x18) {
#else
    if ((unsigned char)(lead + 0x50) <= 0x18 || (unsigned char)(lead + 0x20) <= 0x0F) {
#endif
        if (follow > 0xA0 && follow != 0xFF) {
            return 1;
        }
    }
    return 0;
}

static int SEH_IsKoreanDoubleByte(unsigned char hi, unsigned char lo)
{
    if ((unsigned char)(hi + 0x5F) > 0x25) {
        if ((unsigned char)(hi + 0x37) > 0x30) {
            return 0;
        }
    }
    if ((unsigned char)(lo - 0x40) > 0x3E) {
        if ((unsigned char)(lo + 0x5F) > 0x5D) {
            return 0;
        }
    }
    return 1;
}

static int SEH_IsChineseDoubleByte(unsigned char lead, unsigned char follow)
{
    if ((unsigned char)(lead + 0x7F) > 0x1E) {
        if ((unsigned char)(lead + 0x20) > 0x0F) {
            return 0;
        }
    }
    if ((unsigned char)(follow - 0x40) > 0x3E) {
        if ((unsigned char)(follow + 0x80) > 0x7C) {
            return 0;
        }
    }
    return 1;
}

static int SEH_IsThaiDoubleByte(unsigned char hi, unsigned char lo)
{
#if COD2_RECONCILED
    if ((unsigned char)(hi + 0x7F) > 0x7D) {
#else
    if ((unsigned char)(hi + 0x5F) > 0x56) {
#endif
        return 0;
    }
#if COD2_RECONCILED
    if (lo <= 0x40) {
#else
    if (lo <= 0xA0) {
#endif
        return 0;
    }
    if ((unsigned char)(lo + 1) == 0) {
        return 0;
    }
    return 1;
}

#if defined(COD2_CODX_147) && COD2_CODX_147
#include "PC/qcommon/cod2x_text147.h"
#endif
unsigned int SEH_ReadCharFromString(const char **ppsText, qboolean *pbIsTrailingPunctuation)
{
    const char *p = *ppsText;
    unsigned int uiLetter;
    unsigned char lead, follow;
    int language;

#if defined(COD2_CODX_147) && COD2_CODX_147
    if ((unsigned char)*p >= 0xc2) {
        int n = Cod2x_ReadScalar(p, &uiLetter);
        if (n > 1) {
            *ppsText += n;
            if (pbIsTrailingPunctuation)
                *pbIsTrailingPunctuation = 0;
            return uiLetter == 0xff05 ? '%' : uiLetter;
        }
    }
#endif
    if (g_currentAsian) {
        language = loc_language->current.integer;

        if (language == 8) {

            follow = (unsigned char)p[1];
            lead = (unsigned char)p[0];
            if (SEH_IsJapaneseDoubleByte(lead, follow)) {
                uiLetter = ((unsigned int)lead << 8) | follow;
                *ppsText = p + 2;
                if (pbIsTrailingPunctuation) {
                    *pbIsTrailingPunctuation = 0;
                }
                return uiLetter;
            }
        } else if (language == 9) {

            uiLetter = ((unsigned int)(unsigned char)p[0] << 8) | (unsigned char)p[1];
            if (SEH_IsKoreanDoubleByte((unsigned char)(uiLetter >> 8), (unsigned char)uiLetter)) {
                *ppsText = p + 2;
                if (pbIsTrailingPunctuation) {
                    *pbIsTrailingPunctuation = ((unsigned int)(uiLetter - 0xA140) <= 0x13);
                }
                return uiLetter;
            }
        } else if (language == 10) {

            follow = (unsigned char)p[1];
            lead = (unsigned char)p[0];
            if (SEH_IsChineseDoubleByte(lead, follow)) {
                uiLetter = ((unsigned int)lead << 8) | follow;
                *ppsText = p + 2;
                if (pbIsTrailingPunctuation) {
                    *pbIsTrailingPunctuation = ((unsigned int)(uiLetter - 0x8140) <= 0x11);
                }
                return uiLetter;
            }
        } else if (language == 11) {

            uiLetter = ((unsigned int)(unsigned char)p[0] << 8) | (unsigned char)p[1];
            if (SEH_IsThaiDoubleByte((unsigned char)(uiLetter >> 8), (unsigned char)uiLetter)) {
                *ppsText = p + 2;
                if (pbIsTrailingPunctuation) {
#if COD2_RECONCILED
                    *pbIsTrailingPunctuation = ((unsigned int)(uiLetter - 0x8141) <= 0x0C);
#else
                    *pbIsTrailingPunctuation = ((unsigned int)(uiLetter - 0xA1A1) <= 0x0C);
#endif
                }
                return uiLetter;
            }
        }
    }

    uiLetter = (unsigned char)*p;
    *ppsText = p + 1;

    if (pbIsTrailingPunctuation) {
        if (uiLetter == '!' || uiLetter == '?' || uiLetter == ',' ||
            uiLetter == '.' || uiLetter == ';' || uiLetter == ':') {
            *pbIsTrailingPunctuation = 1;
        } else {
            *pbIsTrailingPunctuation = 0;
        }
    }

    return uiLetter;
}

int SEH_PrintStrlen(const char *string)
{
    const char *p;
    int len;
    unsigned int c;

    if (!string) {
        return 0;
    }

    p = string;
    len = 0;
    while (*p) {
        c = SEH_ReadCharFromString(&p, NULL);
        if (c == '^') {
            if (p && *p != '^' && *p > '/' && *p <= '9') {
                p++;
                continue;
            }
        } else if (c == '\n' || c == '\r') {
            continue;
        }
        len++;
    }
    return len;
}

const char *SEH_SafeTranslateString(const char *pszReference)
{
    const char *result;

    result = SEH_StringEd_GetString_core(pszReference);
    if (result) {
        return result;
    }

    if (loc_warnings->current.enabled) {
        if (loc_warningsAsErrors->current.enabled) {
            Com_Error(6, "Could not translate exe string \"%s\"", pszReference);
        } else {
            Com_Printf("^3WARNING: Could not translate exe string \"%s\"\n", pszReference);
        }
        strcpy(szErrorString, "^1UNLOCALIZED(^7");

#if COD2_RECONCILED
        I_strncat(szErrorString, 1024, pszReference);
#else
        I_strncat(szErrorString, pszReference, 1024);
#endif

#if COD2_RECONCILED
        I_strncat(szErrorString, 1024, "^1)^7");
#else
        I_strncat(szErrorString, "^1)^7", 1024);
#endif
        return szErrorString;
    }

    I_strncpyz(szErrorString, pszReference, 1024);
    return szErrorString;
}

static int SEH_IsDigit(int c)
{
    if ((unsigned int)c > 0xFF) {
        return 0;
    }
#if defined(COD2_X64)
    return ((unsigned int *)((byte *)__DefaultRuneLocale + 0x34))[(unsigned char)c] & 4;
#else
    return (((unsigned long *)((byte *)__DefaultRuneLocale + 0x34))[(unsigned char)c] >> 0) & 4;
#endif
}

const char *SEH_LocalizeTextMessage(const char *pszInputBuffer, const char *pszMessageType, msgLocErrType_t errType)
{
#if defined(COD2_CODX_147) && COD2_CODX_147
#if !defined(DEDICATED)
    extern int Cod2x_TextEnabled(void);
    if (pszInputBuffer && Cod2x_TextEnabled() && !strchr(pszInputBuffer, 0x16)) {
        static char results[4][1024];
        static unsigned slot;
        char *out = results[slot++ % 4];
        if (StringRender147(out, pszInputBuffer, SEH_StringEd_GetString_core,
                            pszMessageType && !I_stricmp(pszMessageType, "Hint String")))
            return out;
    }
#endif
#endif
    char szTokenBuf[1024];
    char szInsertBuf[1024];
    char *pszString;
    const char *pszIn;
    const char *pszScanStart;
    int bLocOn;
    int bInsertEnabled;
    int iInsertLevel;
    int insertIndex;
    int bLocSkipped;
    int outputLen;
    int iTokenLen;
    int iLen;
    int i;
    const char *pszTranslated;

    iCurrString = (iCurrString + 1) % 2;
    pszString = szStrings[iCurrString];
    memset(pszString, 0, 1024);

    pszIn = pszInputBuffer;
    outputLen = 0;
    bLocOn = 1;
    bInsertEnabled = 1;
    iInsertLevel = 0;
    insertIndex = 1;
    bLocSkipped = 0;

    while (*pszIn) {

        pszScanStart = pszIn;
        while (*pszIn && *pszIn != 0x14 && *pszIn != 0x15 && *pszIn != 0x16) {
            pszIn++;
        }

        if (pszScanStart < pszIn) {
            size_t tokenLen = (size_t)(pszIn - pszScanStart);
            /* The length check below sees the whole component, as the original's did;
               only the copy is cut to the buffer. */
            size_t fullLen = tokenLen;
            if (tokenLen >= sizeof(szTokenBuf))
                tokenLen = sizeof(szTokenBuf) - 1;
            I_strncpyz(szTokenBuf, pszScanStart, (int)tokenLen + 1);
            iTokenLen = (int)tokenLen;

            if (bLocOn) {

                pszTranslated = NULL;
                if (loc_translate && loc_translate->current.enabled &&
                    szTokenBuf[0] != '\0' && szTokenBuf[1] != '\0') {
                    pszTranslated = SE_GetString(szTokenBuf);
                }

#if COD2_RECONCILED
                if (!pszTranslated && szTokenBuf[0] != '\0' && szTokenBuf[1] == '\0') {
                    pszTranslated = szTokenBuf;
                }
#endif
                if (!pszTranslated) {
                    if (!loc_translate || !loc_translate->current.enabled ||
                        szTokenBuf[0] == '\0') {
                        pszTranslated = szTokenBuf;
                    } else {

                        if (loc_warnings && loc_warnings->current.enabled) {
                            if (loc_warningsAsErrors && loc_warningsAsErrors->current.enabled) {
                                if (errType != LOCMSG_NOERR) {
                                    Com_Error(6, "Could not translate part of %s: \"%s\"", pszMessageType, szTokenBuf);
                                }
                            }
                            Com_Printf("^3WARNING: Could not translate part of %s: \"%s\"\n", pszMessageType, szTokenBuf);
                        }

                        if (!loc_warnings || !loc_warnings->current.enabled) {
                            pszTranslated = va("%s", szTokenBuf);
                        } else {
                            pszTranslated = va("^1UNLOCALIZED(^7%s^1)^7", szTokenBuf);
                        }

                        if (errType == LOCMSG_NOERR) {
                            return NULL;
                        }
                    }
                }

                if (pszTranslated != szTokenBuf) {
                    fullLen = strlen(pszTranslated);
                    I_strncpyz(szTokenBuf, pszTranslated, sizeof(szTokenBuf));
                }
                iTokenLen = strlen(szTokenBuf);
            }

            iLen = (int)fullLen + outputLen;
            if (iLen >= 1024) {
                if (loc_warnings && loc_warnings->current.enabled &&
                    loc_warningsAsErrors && loc_warningsAsErrors->current.enabled) {
                    if (errType != LOCMSG_NOERR) {
                        Com_Error(1, "%s too long when translated: \"%s\"", pszMessageType, pszInputBuffer);
                    }
                }
                Com_Printf("%s too long when translated: \"%s\"\n", pszMessageType, pszInputBuffer);
            }

            if (iTokenLen - 2 > 0) {
                if (bInsertEnabled) {

                    for (i = 0; i < iTokenLen - 2; i++) {
                        if (szTokenBuf[i] == '&' && szTokenBuf[i + 1] == '&' &&
                            SEH_IsDigit((signed char)szTokenBuf[i + 2])) {
                            iInsertLevel++;
                        }
                    }
                } else {

                    for (i = 0; i < iTokenLen - 2; i++) {
                        if (szTokenBuf[i] == '&' && szTokenBuf[i + 1] == '&' &&
                            SEH_IsDigit((signed char)szTokenBuf[i + 2])) {
                            szTokenBuf[i] = 0x16;
                            bLocSkipped = 1;
                        }
                    }
                }
            }

            int insertOffset = outputLen;
            if (iInsertLevel > 0 && outputLen > 0) {
                iInsertLevel--;
                for (int searchIdx = 0; searchIdx + 2 < outputLen; searchIdx++) {
                    if (pszString[searchIdx] != '&' || pszString[searchIdx + 1] != '&' ||
                        !SEH_IsDigit((signed char)pszString[searchIdx + 2])) {
                        continue;
                    }
                    int digit = (signed char)pszString[searchIdx + 2] - '0';
                    if (digit == 0) {
                        Com_Printf("%s cannot have &&0 as conversion format: \"%s\"\n", pszMessageType, pszInputBuffer);
                    }
                    if (digit == insertIndex) {
                        insertOffset = searchIdx;
                        break;
                    }
                }
            }

            if (insertOffset < outputLen) {
                I_strncpyz(szInsertBuf, pszString + insertOffset + 3, sizeof(szInsertBuf));
                I_strncpyz(pszString + insertOffset, szTokenBuf, sizeof(szStrings[0]) - insertOffset);
                int suffixOffset = (int)strlen(pszString);
                I_strncpyz(pszString + suffixOffset, szInsertBuf, sizeof(szStrings[0]) - suffixOffset);
                insertIndex++;
            } else {
                I_strncpyz(pszString + outputLen, szTokenBuf, sizeof(szStrings[0]) - outputLen);
            }
            outputLen = (int)strlen(pszString);
        }

        if (*pszIn == 0x14) {
            pszIn++;
            bLocOn = 1;
        } else if (*pszIn == 0x15) {
            pszIn++;
            bLocOn = 0;
        }

        if (*pszIn == 0x16) {
            pszIn++;
            bInsertEnabled = 0;
        }
    }

    if (bLocSkipped && outputLen > 0) {
        for (i = 0; i < outputLen; i++) {
            if (pszString[i] == 0x16) {
                pszString[i] = '%';
            }
        }
    }

    return pszString;
}
