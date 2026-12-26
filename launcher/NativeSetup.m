#import <AppKit/AppKit.h>
#import "NativeSetup.h"
#include <dirent.h>
#include <stdio.h>
#include "../src/platform/cod2x_native_setup.h"
#include "../src/PC/qcommon/cod2x_url.h"

NSString *LauncherHome(void)
{
    /* The first thing the launcher asks for, before anything can make the folder. */
    static dispatch_once_t once;
    dispatch_once(&once, ^{ Cod2xAdoptOldName(); });
    return Cod2xAppHome();
}
void LauncherMigrate(void)
{
    [NSFileManager.defaultManager createDirectoryAtPath:LauncherHome() withIntermediateDirectories:YES attributes:nil error:nil];
    Cod2xMigrate();
}
static NSArray<NSString *> *LauncherGameDataCandidates(void)
{
    NSString *override = Cod2xSetupOverride("COD2_SETUP_GAME_DIR");
    if (override) return @[override];
    NSString *saved = [NSString stringWithContentsOfFile:[Cod2xAppHome() stringByAppendingPathComponent:@"data-path.txt"] encoding:NSUTF8StringEncoding error:nil];
    NSMutableArray *candidates = [NSMutableArray array];
    if (saved) [candidates addObject:[saved stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet]];
    id configured = [NSBundle.mainBundle objectForInfoDictionaryKey:@"CoD2GameDirectory"];
    if ([configured isKindOfClass:NSString.class]) [candidates addObject:configured];
    [candidates addObject:[NSHomeDirectory() stringByAppendingPathComponent:@"Games/CoD2"]];
    [candidates addObjectsFromArray:Cod2xInstallFolders()];
    return candidates;
}

static NSString *const CrossOverBottles = @"Library/Application Support/CrossOver/Bottles";
static NSString *const WinePrefix = @".wine";

BOOL LauncherIsBottleDataFolder(NSString *folder)
{
    for (NSString *root in @[CrossOverBottles, WinePrefix, @"Library/Containers/com.isaacmarovitz.Whisky/Bottles"]) {
        NSString *prefix = [[NSHomeDirectory() stringByAppendingPathComponent:root] stringByAppendingString:@"/"];
        if ([folder.stringByStandardizingPath hasPrefix:prefix]) return YES;
    }
    return NO;
}

/* Use only physical paths under the known defaults. A link anywhere in a
   bottle path (including an archive) could lead into a protected folder. */
static NSString *LauncherDataInPrefix(NSString *prefix)
{
    NSArray<NSString *> *installs = @[@"Activision/Call of Duty 2", @"Call of Duty 2",
                                     @"Steam/steamapps/common/Call of Duty 2"];
    for (NSString *programFiles in @[@"drive_c/Program Files (x86)", @"drive_c/Program Files"]) {
        NSString *programs = [prefix stringByAppendingPathComponent:programFiles];
        for (NSString *install in installs) {
            NSString *folder = [programs stringByAppendingPathComponent:install];
            int root = open(folder.fileSystemRepresentation, O_RDONLY | O_DIRECTORY | O_NOFOLLOW_ANY | O_CLOEXEC);
            if (root < 0) continue;
            struct stat marker;
            BOOL complete = fstatat(root, ".DepotDownloader", &marker, AT_SYMLINK_NOFOLLOW) != 0 ? errno == ENOENT
                : Cod2xSteamNotesFinished(root) && Cod2xHasLanguageArchive(root);
            for (int index = 0; complete && index < 16; ++index) {
                char path[16];
                snprintf(path, sizeof(path), "main/iw_%02d.iwd", index);
                int archive = openat(root, path, O_RDONLY | O_NONBLOCK | O_NOFOLLOW_ANY | O_CLOEXEC);
                struct stat info;
                complete = archive >= 0 && fstat(archive, &info) == 0 && S_ISREG(info.st_mode);
                if (archive >= 0) close(archive);
            }
            close(root);
            if (complete) return folder;
        }
    }
    return nil;
}

static NSString *LauncherFindBottleData(void)
{
    NSString *bottles = [NSHomeDirectory() stringByAppendingPathComponent:CrossOverBottles];
    int fd = open(bottles.fileSystemRepresentation, O_RDONLY | O_DIRECTORY | O_NOFOLLOW_ANY | O_CLOEXEC);
    if (fd >= 0) {
        DIR *directory = fdopendir(fd);
        if (!directory) close(fd);
        else {
            NSMutableArray<NSString *> *names = [NSMutableArray array];
            for (struct dirent *entry; (entry = readdir(directory)); ) {
                if (entry->d_name[0] == '.' || entry->d_type == DT_LNK) continue;
                NSString *name = [NSString stringWithUTF8String:entry->d_name];
                if (name) [names addObject:name];
            }
            closedir(directory);
            for (NSString *name in [names sortedArrayUsingSelector:@selector(compare:)]) {
                NSString *data = LauncherDataInPrefix([bottles stringByAppendingPathComponent:name]);
                if (data) return data;
            }
        }
    }
    /* Whisky's default is another app's protected container. Do not probe it. */
    return LauncherDataInPrefix([NSHomeDirectory() stringByAppendingPathComponent:WinePrefix]);
}

NSString *LauncherFindData(NSString *selected)
{
    if (selected) return Cod2xDataInFolder(selected);
    for (NSString *candidate in LauncherGameDataCandidates()) {
        NSString *data = Cod2xDataInFolder(candidate);
        if (data) return data;
    }
    return Cod2xSetupOverride("COD2_SETUP_GAME_DIR") ? nil : LauncherFindBottleData();
}
NSString *LauncherFindUnfinishedData(void)
{
    for (NSString *candidate in LauncherGameDataCandidates())
        if (Cod2xSteamDownloadUnfinished(candidate)) return candidate;
    return nil;
}
BOOL LauncherSteamDownloadUnfinished(NSString *folder) { return Cod2xSteamDownloadUnfinished(folder); }
BOOL LauncherSteamRecordFinished(NSData *record, NSArray<NSString *> *names) { return Cod2xSteamRecordFinished(record, names); }
NSString *LauncherSteamDataArchives(NSString *folder) { return Cod2xDataArchivesInFolder(folder); }
BOOL LauncherKeyValid(NSString *key) { return Cod2xKeyValid(key); }
BOOL LauncherPrepareShaders(NSString *data, NSString *selected)
{
    BOOL directory = NO;
    NSMutableArray *binaries = Cod2xShaderBinaries(selected ?: data).mutableCopy;
    if (selected && [NSFileManager.defaultManager fileExistsAtPath:selected isDirectory:&directory] && !directory)
        [binaries insertObject:selected atIndex:0];
    /* A Mac copy the player picked is used only when building from the game files fails. */
    return Cod2xShadersSetup(data, binaries, [Cod2xAppHome() stringByAppendingPathComponent:@"shaders"]);
}
BOOL LauncherVerifyShaders(void)
{
    return Cod2xShadersVerify([Cod2xAppHome() stringByAppendingPathComponent:@"shaders"]);
}
NSDictionary *LauncherParseLink(NSString *link)
{
    Cod2xURL parsed;
    if (!Cod2x_ParseURL(link.UTF8String, &parsed)) return nil;
    return @{@"address": @(parsed.address), @"password": @(parsed.password)};
}
