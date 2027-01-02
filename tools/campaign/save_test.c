#include "progress.h"
#include "detail_table.h"
#include "run_file.h"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "checksum.h"
#ifdef _WIN32
#include <direct.h>
#include <process.h>
#define mkdir(p, mode) _mkdir(p)
#endif

static const char file[] = "campaign-local/current.sp";
static void Write(const char *name, const void *p, size_t n)
{
    FILE *f = fopen(name, "wb");
    assert(f && fwrite(p, 1, n, f) == n && !fclose(f));
}

static void Check(unsigned char *p, size_t n, SpResult expected, SpSave *live)
{
    Write(file, p, n);
    unsigned char *old = live->state.data;
    assert(SpReadSave(".", 0, "demo", NULL, live) == expected);
    assert(live->state.data == old && SpWord(old) == 7);
}

static void BattleTable(void)
{
    /* Extra columns may contain commas. The preset columns can move. */
    char header[1024] = "gpu,comment", row[256] = "\"Radeon 7*\",\"one, two\"";
    const char pattern[] = "0100001111001";
    for (int i = SP_DETAIL_COUNT-1; i >= 0; --i) {
        size_t used = strlen(header);
        snprintf(header+used,sizeof(header)-used,",%s",SpDetailKey(i));
        used = strlen(row);
        snprintf(row+used,sizeof(row)-used,",%c",pattern[i]);
    }
    char text[3072], switches[SP_DETAIL_COUNT+1];
    snprintf(text,sizeof(text),"other,settings\r\n%s\r\n%s\r\n",header,row);
    assert(SpDetailTable(text,switches) && !strcmp(switches,pattern));
    snprintf(text,sizeof(text),"%s\n%s\n%s",header,row,row);
    assert(!SpDetailTable(text,switches));
    snprintf(text,sizeof(text),"%s,%s\n%s,1",header,SpDetailKey(0),row);
    assert(!SpDetailTable(text,switches));
    snprintf(text,sizeof(text),"%s\n%s",header,row);
    *strstr(text,SpDetailKey(2)) = 'X';
    assert(!SpDetailTable(text,switches));
    row[strlen(row)-1] = '2';
    snprintf(text,sizeof(text),"%s\n%s",header,row);
    assert(!SpDetailTable(text,switches));
    row[strlen(row)-1] = 0;
    snprintf(text,sizeof(text),"%s\n%s\"0",header,row);
    assert(!SpDetailTable(text,switches)); /* Missing closing quote. */
}

static void BattleDetail(void)
{
    const char first[] = "0100001111001", other[] = "1011110000110";
    SpSave save = {0};
    unsigned char base[SP_PROGRESS_BYTES] = {0};
    SpBytes(&save.progress,base,sizeof(base));
    assert(SpFreezeDetail(&save,NULL,first) && save.progress.size == sizeof(base));
    assert(SpFreezeDetail(&save,"1","01") && !SpSavedDetail(&save.progress));
    save.state.size = 1;
    assert(SpFreezeDetail(&save,"1",first) && save.progress.size == sizeof(base));
    save.state.size = 0;
    assert(SpFreezeDetail(&save,"1",first) && save.progress.size == SP_PROGRESS_MAX);
    assert(!memcmp(save.progress.data,base,sizeof(base)));
    save.state.size = 1;
    assert(SpFreezeDetail(&save,"0",NULL));
    assert(SpFreezeDetail(&save,"1",other));
    assert(!strcmp(SpSavedDetail(&save.progress),first));
    for (size_t i = sizeof(base); i < SP_PROGRESS_MAX; ++i) {
        unsigned char previous = save.progress.data[i];
        save.progress.data[i] = 'x';
        assert(!SpProfileProgress(&save.progress));
        save.progress.data[i] = previous;
    }
    --save.progress.size;
    assert(!SpProfileProgress(&save.progress));
    SpClear(&save.progress);
}

int main(void)
{
    BattleTable();
    BattleDetail();
#ifdef _WIN32
    char dir[64];
    snprintf(dir, sizeof(dir), "profile-test-%d", _getpid());
    assert(!mkdir(dir, 0700) && !chdir(dir));
#else
    char dir[] = "profile-test-XXXXXX";
    assert(mkdtemp(dir) && !chdir(dir));
#endif
    FILE *record = SpRunFile("options");
    assert(record && fputs("one\n", record) >= 0 && !fclose(record));
    assert(!SpRunFile("options"));
    record = fopen("options", "rb");
    char line[8];
    assert(record && fgets(line, sizeof(line), record) && !strcmp(line, "one\n"));
    assert(!fclose(record) && !unlink("options"));
    SpSave save = {.map = "demo", .content = {1}}, live = {0};
    SpNumber(&save.progress, 1);
    SpNumber(&save.state, 7);
    SpBytes(&save.inputs, "abc", 3);
    Write("multiplayer", "unchanged", 9);
    assert(SpReadSave(".", 0, NULL, NULL, &live) == SP_MISSING);
    assert(SpPublish(".", &save) == SP_OK);
    /* The running journal advances beyond the last published checkpoint. */
    assert(!mkdir("slot-1",0700));
    SpBytes(&save.inputs,"d",1);
    assert(SpKeepCheckpoint(".",0,&save) == SP_CHOICE);
    assert(SpKeepCheckpoint(".",SP_SLOTS+1,&save) == SP_CHOICE);
    assert(SpKeepCheckpoint(".",1,&save) == SP_OK);
    SpSave kept = {0};
    assert(SpReadSave("slot-1",0,"demo",save.content,&kept) == SP_OK);
    assert(kept.inputs.size == 3 && !memcmp(kept.inputs.data,"abc",3));
    save.inputs.data[0] = 'z';
    assert(SpKeepCheckpoint(".",1,&save) == SP_DIVERGED);
    save.inputs.data[0] = 'a';
    --save.inputs.size;
    save.state.data[0] = 9;
    assert(SpPublish(".", &save) == SP_OK);
    assert(SpReadSave(".", 0, "demo", save.content, &live) == SP_OK && SpWord(live.state.data) == 9);
    assert(SpReadSave("slot-1",0,"demo",save.content,&kept) == SP_OK && SpWord(kept.state.data) == 7);
    assert(SpKeepCheckpoint(".",1,&save) == SP_OK);
    assert(SpReadSave("slot-1",0,"demo",save.content,&kept) == SP_OK && SpWord(kept.state.data) == 9);
    SpDiscard(&kept);
    assert(!unlink("slot-1/campaign-local/current.sp") && !unlink("slot-1/campaign-local/previous.sp"));
    assert(!rmdir("slot-1/campaign-local") && !rmdir("slot-1"));
    assert(SpReadSave(".", 1, "demo", save.content, &live) == SP_OK && SpWord(live.state.data) == 7);
    assert(SpReadSave(".", 0, "other", NULL, &live) == SP_MAP);
    save.content[3] = 1;
    assert(SpReadSave(".", 0, "demo", save.content, &live) == SP_CONTENT);
    assert(SpWord(live.state.data) == 7);
    /* Fail before replacing either generation, even with a complete temp file. */
    assert(!mkdir("campaign-local/backup.sp", 0700));
    assert(SpPublish(".", &save) == SP_IO);
    assert(!rmdir("campaign-local/backup.sp"));
    save.state.failed = 1;
    assert(SpPublish(".", &save) == SP_IO);
    save.state.failed = 0;
    unsigned char p[512];
    FILE *f = fopen(file, "rb");
    assert(f);
    size_t n = fread(p, 1, sizeof(p), f);
    assert(feof(f) && !fclose(f) && n == 119 && p[n-8] == 9);
    for (size_t i = 0; i < n; i++)
        Check(p, i, SP_DAMAGED, &live);
    for (size_t i = 0; i < n; i++) {
        p[i] ^= 1;
        Check(p, n, i >= 8 && i < 12 ? SP_VERSION : SP_DAMAGED, &live);
        p[i] ^= 1;
    }
    p[n] = 0;
    Check(p, n+1, SP_DAMAGED, &live);
    for (unsigned i = 0; i < 5; i++) {
        unsigned char bad[512];
        memcpy(bad, p, n);
        if (i < 3)
            memset(bad + 92 + i*4, 255, 4);
        else if (i == 3)
            memset(bad + 12, 'x', 48);
        else
            bad[12] = '/';
        uint32_t crc = SpChecksum(bad, n-4);
        for (int j = 0; j < 4; j++)
            bad[n-4+j] = crc >> (8*j);
        Check(bad, n, SP_DAMAGED, &live);
    }
    assert(SpPublish(".", &save) == SP_OK);
    assert(SpReadSave(".", 1, NULL, NULL, &live) == SP_OK && SpWord(live.state.data) == 7);
    assert(!unlink(file));
#ifdef _WIN32
    /* Creating symlinks requires a privilege ordinary players may lack. */
    assert(!mkdir(file, 0700));
#else
    assert(!symlink("../multiplayer", file));
#endif
    assert(SpPublish(".", &save) == SP_IO && SpReadSave(".", 0, NULL, NULL, &live) == SP_IO);
    f = fopen("multiplayer", "rb");
    assert(f && fread(p, 1, sizeof(p), f) == 9 && !memcmp(p, "unchanged", 9) && !fclose(f));
    SpDiscard(&save);
    SpDiscard(&live);
#ifdef _WIN32
    assert(!rmdir(file));
#else
    assert(!unlink(file));
#endif
    assert(!unlink("campaign-local/previous.sp") && !unlink("multiplayer"));
    assert(!rmdir("campaign-local") && !chdir("..") && !rmdir(dir));
    puts("PASS atomic save, previous generation, isolation and damaged files");
    return 0;
}
