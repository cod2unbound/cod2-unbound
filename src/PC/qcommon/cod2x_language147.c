/* One opt-in language inventory per native client start. A reply can
   select keys from this inventory only. It never supplies a local path. */
#include "cod2_platform.h"
#include "cod2_feature_config.h"
#if defined(COD2_CODX_147) && COD2_CODX_147 && COD2_X64 && !defined(DEDICATED)
#include "cod2x.h"
#include "cod2x_http.h"
#include "cod2x_json.h"
#include <zlib.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>
#if COD2_WINDOWS_NATIVE
#include <windows.h>
#include <io.h>
#include "win32/win_files.h"
#include "win32/win_paths.h"
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#else
#include <dirent.h>
#include <strings.h>
#include <unistd.h>
#endif

enum { LANG_FILE = 4*1024*1024, LANG_ZIP = 8*1024*1024, LANG_COUNT = 8192, LANG_IWDS = 256 };
typedef struct {
    char name[256], key[24];
    unsigned archive, method, crc, bytes, packed, offset;
    int wanted;
} LangEntry;
typedef struct {
    char root[1024], cache[1024], endpoint[192];
    char install[48], device[33], game[32], system[16];
    char archive[LANG_IWDS][256];
    FILE *handle[LANG_IWDS];
    unsigned archives, count;
    LangEntry *entry;
    int invalid;
} LangJob;

/* Capture the launcher's grant before a startup command or a mod can
   change the environment. A later opt-in requires a new process. */
static struct {
    char settings[4096], install[37], system[16];
    int read;
} grant;

void Cod2x_LanguageCapture(void)
{
    if (grant.read)
        return;
    grant.read = 1;
    const char *yes = getenv(COD2X_LANGUAGE_CONSENT_ENV);
    const char *installation = getenv("COD2_UNBOUND_LANGUAGE_INSTALL_ID");
    const char *system = getenv("COD2_UNBOUND_SYSTEM_LANGUAGE");
    const char *file = getenv("COD2_UNBOUND_LANGUAGE_SETTINGS");
    if (!yes || strcmp(yes,"1") || !installation || strlen(installation) != 36 ||
        strspn(installation,"0123456789ABCDEFabcdef-") != 36 || !system || !*system ||
        strlen(system) >= sizeof(grant.system) ||
        strspn(system,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_") != strlen(system) ||
        !file || !*file || strlen(file) >= sizeof(grant.settings))
        return;
    strcpy(grant.settings,file);
    strcpy(grant.install,installation);
    strcpy(grant.system,system);
}

static FILE *LanguageOpen(const char *path, int create)
{
#if COD2_WINDOWS_NATIVE
    wchar_t *native = Win_OSPath(path,create);
    if (!native) return NULL;
    HANDLE h = CreateFileW(native,create ? GENERIC_WRITE : GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,
                          NULL,create ? CREATE_NEW : OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    free(native);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    BY_HANDLE_FILE_INFORMATION info;
    if (!GetFileInformationByHandle(h,&info) || GetFileType(h) != FILE_TYPE_DISK ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))) {
        CloseHandle(h);
        return NULL;
    }
    int fd = _open_osfhandle((intptr_t)h,_O_BINARY | (create ? _O_WRONLY : _O_RDONLY));
    if (fd < 0) { CloseHandle(h); return NULL; }
    FILE *f = _fdopen(fd,create ? "wb" : "rb");
    if (!f) _close(fd);
#else
    int fd = open(path,O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC|(create ? O_CREAT|O_EXCL|O_WRONLY : O_RDONLY),0600);
    if (fd < 0) return NULL;
    struct stat st;
    if (fstat(fd,&st) || !S_ISREG(st.st_mode)) { close(fd); return NULL; }
    FILE *f = fdopen(fd,create ? "wb" : "rb");
    if (!f) close(fd);
#endif
    return f;
}

static int LangEnds(const char *s, const char *suffix)
{
    size_t n = strlen(s), m = strlen(suffix);
    return n >= m && !strcasecmp(s+n-m,suffix);
}

static int LanguagePath(const char *s)
{
    if (!*s || s[strlen(s)-1] == '/' || strstr(s,"//") || strstr(s,"/./") ||
        strstr(s,"/../") || LangEnds(s,"/..") || LangEnds(s,"/.") || strpbrk(s,"\\:")) return 0;
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p)
        if (*p < 32 || *p == 127) return 0;
    return (!strncasecmp(s,"localizedstrings/",17) && LangEnds(s,".str")) ||
           !strncasecmp(s,"fonts/",6) || !strncasecmp(s,"materials/fonts/",16) ||
           (!strncasecmp(s,"images/gamefonts",16) && LangEnds(s,".iwi"));
}

static unsigned Lang16(const unsigned char *p) { return p[0] | p[1]<<8; }
static unsigned Lang32(const unsigned char *p) { return Lang16(p) | Lang16(p+2)<<16; }
static int LangRead(FILE *f, unsigned pos, void *out, size_t n)
{
    return pos <= INT_MAX && !fseek(f,(long)pos,SEEK_SET) && fread(out,1,n,f) == n;
}

/* Require both the central entry and a matching local record. Some
   translations use a different separator in the directory. Only the
   local path determines what is eligible. Keep the handle across both
   requests so a replacement archive cannot change the selected file. */
static void LanguageIndex(LangJob *job, unsigned archive)
{
    FILE *f = job->handle[archive];
    if (!f || fseek(f,0,SEEK_END)) return;
    long end = ftell(f);
    if (end < 22 || end > INT_MAX) return;
    unsigned char tail[65557];
    unsigned length = end > (long)sizeof(tail) ? sizeof(tail) : (unsigned)end;
    if (!LangRead(f,end-length,tail,length)) return;
    int i = (int)length-22;
    while (i >= 0 && (Lang32(tail+i) != 0x06054b50 || i+22+Lang16(tail+i+20) != length)) --i;
    if (i < 0 || Lang32(tail+i+4) || Lang16(tail+i+8) != Lang16(tail+i+10)) return;
    unsigned pos = Lang32(tail+i+16), stop = end-length+i, base = pos;
    if (pos > stop || Lang32(tail+i+12) != stop-pos) return;
    for (unsigned n = Lang16(tail+i+10); n; --n) {
        unsigned char dir[46], local[30];
        if (stop-pos < 46 || !LangRead(f,pos,dir,46) || Lang32(dir) != 0x02014b50) return;
        unsigned span = 46 + Lang16(dir+28) + Lang16(dir+30) + Lang16(dir+32);
        if (span > stop-pos) return;
        pos += span;
        LangEntry item = {0};
        item.method = Lang16(dir+10);
        item.packed = Lang32(dir+20);
        item.bytes = Lang32(dir+24);
        item.crc = Lang32(dir+16);
        unsigned at = Lang32(dir+42);
        if ((Lang16(dir+8)&1) || (item.method && item.method != 8) ||
            !item.bytes || item.bytes > LANG_FILE || !item.packed || item.packed > LANG_FILE ||
            at > base || base-at < 30 || !LangRead(f,at,local,30) || Lang32(local) != 0x04034b50 ||
            (Lang16(local+6)&1) || Lang16(local+8) != item.method) continue;
        unsigned size = Lang16(local+26), head = 30+size+Lang16(local+28);
        if (!size || size >= sizeof(item.name) || head > base-at || item.packed > base-at-head ||
            !LangRead(f,at+30,item.name,size) || memchr(item.name,0,size)) continue;
        for (char *p = item.name; *p; ++p) if (*p == '\\') *p = '/';
        if (!LanguagePath(item.name)) continue;
        if (job->count == LANG_COUNT) { job->invalid = 1; return; }
        item.offset = at+head;
        item.archive = archive;
        snprintf(item.key,sizeof(item.key),"%08x-%u",item.crc,item.bytes);
        job->entry[job->count++] = item;
    }
}

static int LangCompare(const void *a, const void *b)
{
    int order = strcasecmp(a,b);
    return order ? order : strcmp(a,b);
}

static int LanguageScan(LangJob *job)
{
#if COD2_WINDOWS_NATIVE
    Win_Directory *d = Win_OpenDirectory(job->root);
    struct Win_DirectoryEntry *e;
    if (!d) return 0;
    while ((e = Win_ReadDirectory(d))) {
#else
    DIR *d = opendir(job->root);
    struct dirent *e;
    if (!d) return 0;
    while ((e = readdir(d))) {
#endif
        const char *name = e->d_name;
        if (strncasecmp(name,"localized_",10) || !strncasecmp(name,"localized_cod2x",15) ||
            !LangEnds(name,".iwd") || strpbrk(name,"/\\:") || strlen(name) >= 256) continue;
        if (job->archives == LANG_IWDS) { job->invalid = 1; break; }
        strcpy(job->archive[job->archives++],name);
    }
#if COD2_WINDOWS_NATIVE
    Win_CloseDirectory(d);
#else
    closedir(d);
#endif
    if (!job->archives || job->invalid) return 0;
    qsort(job->archive,job->archives,sizeof(job->archive[0]),LangCompare);
    unsigned used = 0;
    for (unsigned i = 0; i < job->archives; ++i) {
        char path[1280];
        snprintf(path,sizeof(path),"%s/%s",job->root,job->archive[i]);
        FILE *f = LanguageOpen(path,0);
        if (!f) continue;
        if (used != i) strcpy(job->archive[used],job->archive[i]);
        job->handle[used] = f;
        LanguageIndex(job,used++);
    }
    job->archives = used;
    return job->count && !job->invalid;
}

static void LangQuote(Cod2xText *out, const char *s)
{
    Cod2x_TextAppendString(out,"\"");
    Cod2x_TextAppendJson(out,s,strlen(s));
    Cod2x_TextAppendString(out,"\"");
}

static void LanguageManifest(const LangJob *job, Cod2xText *out)
{
    Cod2x_TextAppendString(out,"{\"version\":\"" COD2X_RELEASE "\",\"installId\":");
    LangQuote(out,job->install);
    Cod2x_TextAppendString(out,",\"hwid2\":");
    LangQuote(out,job->device);
    Cod2x_TextAppendString(out,",\"language\":");
    LangQuote(out,job->game);
    Cod2x_TextAppendString(out,",\"systemLanguage\":");
    LangQuote(out,job->system);
    Cod2x_TextAppendString(out,",\"iwds\":[");
    for (unsigned i = 0; i < job->archives; ++i) {
        if (i) Cod2x_TextAppendString(out,",");
        LangQuote(out,job->archive[i]);
    }
    Cod2x_TextAppendString(out,"],\"files\":[");
    for (unsigned i = 0; i < job->count; ++i) {
        const LangEntry *item = job->entry+i;
        Cod2x_TextPrintf(out,"%s{\"iwd\":",i ? "," : "");
        LangQuote(out,job->archive[item->archive]);
        Cod2x_TextAppendString(out,",\"path\":");
        LangQuote(out,item->name);
        Cod2x_TextPrintf(out,",\"key\":\"%s\",\"size\":%u}",item->key,item->bytes);
    }
    Cod2x_TextAppendString(out,"]}");
}

static void LangPut(Cod2xText *out, unsigned n, unsigned value)
{
    char bytes[4];
    for (unsigned i = 0; i < n; ++i) bytes[i] = (char)(value>>(8*i));
    Cod2x_TextAppend(out,bytes,n);
}

static int LanguageVerify(const LangEntry *e, unsigned char *packed)
{
    if (!e->method)
        return e->packed == e->bytes && crc32(0,packed,e->bytes) == e->crc;
    unsigned char *plain = malloc(e->bytes);
    if (!plain) return 0;
    z_stream z = {0};
    z.next_in = packed;
    z.avail_in = e->packed;
    z.next_out = plain;
    z.avail_out = e->bytes;
    int ok = 0;
    if (inflateInit2_(&z,-15,zlibVersion(),sizeof(z)) == Z_OK) {
        ok = inflate(&z,Z_FINISH) == Z_STREAM_END && !z.avail_in && !z.avail_out &&
             crc32(0,plain,e->bytes) == e->crc;
        inflateEnd(&z);
    }
    free(plain);
    return ok;
}

static int LanguageZip(const LangJob *job, unsigned *index, Cod2xText *out)
{
    Cod2xText directory = {0};
    unsigned count = 0;
    int ok = 1;
    for (; *index < job->count; ++*index) {
        const LangEntry *e = &job->entry[*index];
        if (!e->wanted) continue;
        char name[514];
        unsigned len = snprintf(name,sizeof(name),"%s/%s",job->archive[e->archive],e->name);
        if (out->length+directory.length+e->packed+76+2*len+22 > LANG_ZIP) break;
        unsigned char *data = malloc(e->packed);
        if (!data || !LangRead(job->handle[e->archive],e->offset,data,e->packed) || !LanguageVerify(e,data)) {
            free(data);
            ok = 0;
            break;
        }
        unsigned local = out->length;
        for (int central = 0; central < 2; ++central) {
            Cod2xText *record = central ? &directory : out;
            LangPut(record,4,central ? 0x02014b50 : 0x04034b50);
            if (central) LangPut(record,2,20);
            LangPut(record,2,20);
            LangPut(record,2,0);
            LangPut(record,2,e->method);
            LangPut(record,4,0x00210000);
            LangPut(record,4,e->crc);
            LangPut(record,4,e->packed);
            LangPut(record,4,e->bytes);
            LangPut(record,2,len);
            LangPut(record,2,0);
            if (central) {
                LangPut(record,4,0);
                LangPut(record,2,0);
                LangPut(record,4,0);
                LangPut(record,4,local);
            }
            Cod2x_TextAppend(record,name,len);
        }
        Cod2x_TextAppend(out,(const char *)data,e->packed);
        free(data);
        ++count;
        if (out->failed || directory.failed) { ok = 0; break; }
    }
    if (count && ok) {
        unsigned offset = out->length;
        Cod2x_TextAppend(out,directory.data,directory.length);
        LangPut(out,4,0x06054b50);
        LangPut(out,4,0);
        LangPut(out,2,count);
        LangPut(out,2,count);
        LangPut(out,4,directory.length);
        LangPut(out,4,offset);
        LangPut(out,2,0);
    }
    Cod2x_TextFree(&directory);
    return ok && !out->failed && (count || *index == job->count);
}

/* Re-read the saved choice before each request, including the first one.
   A missing, incomplete or replaced settings file revokes this session. */
static int LanguageAllowed(void)
{
    FILE *f = LanguageOpen(grant.settings,0);
    if (!f)
        return 0;
    const size_t limit = 1024*1024;
    char *json = malloc(limit+1);
    size_t n = json ? fread(json,1,limit,f) : 0;
    int ok = n && n < limit && !ferror(f) && !memchr(json,0,n);
    fclose(f);
    if (ok) {
        json[n] = 0;
        int yes = 0;
        size_t length;
        char id[48];
        const char *object = Cod2x_JsonFind(json,"$",&length);
        ok = object && *object == '{' && !object[length+strspn(object+length," \t\r\n")] &&
             Cod2x_JsonBool(json,"$.shareCoD2xTranslations",&yes) && yes &&
             Cod2x_JsonString(json,"$.translationInstallId",id,sizeof(id)) && !strcasecmp(id,grant.install);
    }
    free(json);
    return ok;
}

static int LanguageWant(void *context, int i, const char *key, const char *s, size_t n)
{
    LangJob *job = context;
    if (key || i >= LANG_COUNT || n < 2 || s[0] != '"' || s[n-1] != '"') {
        job->invalid = 1;
        return 0;
    }
    for (unsigned j = 0; j < job->count; ++j) {
        LangEntry *e = job->entry+j;
        if (strlen(e->key) == n-2 && !memcmp(s+1,e->key,n-2)) {
            e->wanted = 1;
            return 1;
        }
    }
    /* Ignore an unknown key. Only entries in this inventory can be marked. */
    return 1;
}

static int LanguagePost(LangJob *job, const Cod2xText *body, int upload)
{
    char url[224];
    if (!LanguageAllowed() || body->failed || !body->length) return 0;
    snprintf(url,sizeof(url),"%s%s",job->endpoint,upload ? "/upload" : "");
    Cod2xHttpRequest request = {0};
    request.url = url;
    request.method = "POST";
    request.body = body->data;
    request.bodyLength = body->length;
    request.headers = upload ? "Content-Type: application/octet-stream\r\n" : "Content-Type: application/json\r\n";
    request.maxBody = 256*1024;
    request.timeoutMs = upload ? 60000 : 10000;
    request.connectTimeoutMs = 10000;
    Cod2xHttpResponse response = {0};
    int ok = Cod2x_HttpPerform(&request,&response) && response.status >= 200 && response.status < 300;
    if (ok && !upload) {
        const char *list = response.body ? Cod2x_JsonFind(response.body,"$.wanted",NULL) : NULL;
        ok = list && *list == '[' && Cod2x_JsonEach(response.body,"$.wanted",LanguageWant,job) && !job->invalid;
    }
    Cod2x_HttpResponseFree(&response);
    return ok;
}

static void LanguageWorker(void *arg)
{
    LangJob *job = arg;
    Cod2xText manifest = {0};
    job->entry = calloc(LANG_COUNT,sizeof(LangEntry));
    if (!job->entry || !LanguageAllowed() || !LanguageScan(job)) goto done;
    LanguageManifest(job,&manifest);
    if (!manifest.length || manifest.failed) goto done;
    char digest[9], previous[9] = {0};
    snprintf(digest,sizeof(digest),"%08x",(unsigned)crc32(0,(const unsigned char *)manifest.data,manifest.length));
    FILE *f = LanguageOpen(job->cache,0);
    if (f) {
        size_t read = fread(previous,1,sizeof(previous),f);
        fclose(f);
        if (read == 8 && !memcmp(previous,digest,8)) goto done;
    }
    if (!LanguagePost(job,&manifest,0)) goto done;
    for (unsigned i = 0; i < job->count;) {
        Cod2xText zip = {0};
        int ok = LanguageZip(job,&i,&zip) && (!zip.length || LanguagePost(job,&zip,1));
        Cod2x_TextFree(&zip);
        if (!ok) goto done;
    }
    char tmp[1060];
    unsigned nonce;
    Cod2x_Random(&nonce,sizeof(nonce));
    snprintf(tmp,sizeof(tmp),"%s-%08x.tmp",job->cache,nonce);
    f = LanguageOpen(tmp,1);
    if (f) {
        int ok = fwrite(digest,1,8,f) == 8;
        if (fclose(f) || !ok || !Cod2x_ReplaceFile(tmp,job->cache)) {
#if COD2_WINDOWS_NATIVE
            Win_Remove(tmp);
#else
            unlink(tmp);
#endif
        }
    }
done:
    for (unsigned i = 0; i < job->archives; ++i)
        if (job->handle[i]) fclose(job->handle[i]);
    free(job->entry);
    Cod2x_TextFree(&manifest);
    free(job);
}

/* Production posts have one fixed TLS destination. A test override is
   accepted only as an explicit numeric loopback origin with a port. */
static int LanguageEndpoint(LangJob *job)
{
    const char *test = getenv("COD2X_TEST_LANGUAGE_URL");
    if (!test) test = getenv("COD2X_TEST_SERVICE_URL");
    const char *origin = "https://master.cod2x.me";
    if (test) {
        const char prefix[] = "http://127.0.0.1:";
        if (strncmp(test,prefix,sizeof(prefix)-1)) return 0;
        const char *port = test+sizeof(prefix)-1;
        if (!*port || strlen(port) > 5 || strspn(port,"0123456789") != strlen(port) ||
            !atoi(port) || atoi(port) > 65535) return 0;
        origin = test;
    }
    snprintf(job->endpoint,sizeof(job->endpoint),"%s/api/telemetry/language-files",origin);
    return 1;
}

extern const char *Dvar_GetString(const char *);
extern int SEH_GetCurrentLanguage(void);
extern const char *SEH_GetLanguageName(int);
void Cod2x_LanguageFrame(void)
{
    static int started;
    if (started) return;
    started = 1;
    if (!grant.install[0]) return;
    const char *hwid = Cod2x_Hwid();
    if (!hwid || strlen(hwid) != 32 || strspn(hwid,"0123456789ABCDEFabcdef") != 32) return;
    LangJob *job = calloc(1,sizeof(*job));
    if (!job) return;
    const char *base = Dvar_GetString("fs_basepath");
    const char *home = Dvar_GetString("fs_homepath");
    if (!*base || !*home || !LanguageEndpoint(job) ||
        snprintf(job->root,sizeof(job->root),"%s/main",base) >= (int)sizeof(job->root) ||
        snprintf(job->cache,sizeof(job->cache),"%s/.cod2x-language%s",home,
                 !strncmp(job->endpoint,"http://",7) ? "-test" : "") >= (int)sizeof(job->cache)) {
        free(job);
        return;
    }
    strcpy(job->install,grant.install);
    strcpy(job->device,hwid);
    strcpy(job->system,grant.system);
    snprintf(job->game,sizeof(job->game),"%s",SEH_GetLanguageName(SEH_GetCurrentLanguage()));
    Cod2x_HttpInit();
    if (!Cod2x_ThreadStart(LanguageWorker,job)) free(job);
}
#endif
