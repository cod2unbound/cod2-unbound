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

static NSString *const WinePrefix = @".wine";
static NSString *const HeroicGames = @"Games/Heroic";
static NSString *const LutrisGames = @"Games/Lutris";

static NSArray<NSString *> *LauncherBottleRoots(void)
{
    return @[@"Library/Application Support/CrossOver/Bottles", @".cxoffice",
             @"Whisky/Bottles", @"Games/Whisky", HeroicGames, @"Games/Heroic/Prefixes",
             @"Games/Heroic/Prefixes/default", LutrisGames];
}

BOOL LauncherIsBottleDataFolder(NSString *folder)
{
    NSString *path = folder.stringByStandardizingPath;
    // Also cover a bottle picked by hand outside the default locations.
    if ([path.pathComponents containsObject:@"drive_c"]) return YES;
    for (NSString *root in [LauncherBottleRoots() arrayByAddingObjectsFromArray:
            @[WinePrefix, @"Library/Containers/com.isaacmarovitz.Whisky/Bottles"]]) {
        NSString *prefix = [[NSHomeDirectory() stringByAppendingPathComponent:root] stringByAppendingString:@"/"];
        if ([path hasPrefix:prefix]) return YES;
    }
    return NO;
}

/* Use only physical paths under the known defaults. A link anywhere in a
   bottle path (including an archive) could lead into a protected folder. */
static NSString *LauncherPhysicalGame(NSString *folder)
{
    int root = open(folder.fileSystemRepresentation, O_RDONLY | O_DIRECTORY | O_NOFOLLOW_ANY | O_CLOEXEC);
    if (root < 0) return nil;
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
    return complete ? folder : nil;
}

/* Native Steam libraries can live on linked drives. A bottle scan must not
   follow even a linked parent. Read the bounded record on the verified file
   descriptor, then accept the same single folder name as Cod2xAddSteamLibrary. */
static NSString *LauncherBottleSteamName(NSString *apps)
{
    NSString *path = [apps stringByAppendingPathComponent:@"appmanifest_2630.acf"];
    int file = open(path.fileSystemRepresentation, O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW_ANY);
    if (file < 0) return nil;
    struct stat info;
    NSMutableData *record = nil;
    if (fstat(file, &info) == 0 && S_ISREG(info.st_mode) && info.st_size > 0 && info.st_size <= 64 * 1024) {
        record = [NSMutableData dataWithLength:(NSUInteger)info.st_size];
        if (read(file, record.mutableBytes, record.length) != (ssize_t)record.length) record = nil;
    }
    close(file);
    if (!record) return nil;
    NSString *manifest = [[NSString alloc] initWithData:record encoding:NSUTF8StringEncoding];
    NSRegularExpression *pattern = [NSRegularExpression regularExpressionWithPattern:@"\"installdir\"\\s*\"([^\"]*)\"" options:NSRegularExpressionCaseInsensitive error:nil];
    NSTextCheckingResult *match = manifest ? [pattern firstMatchInString:manifest options:0 range:NSMakeRange(0, manifest.length)] : nil;
    if (match) {
        /* One folder name only: never a path, so a manifest cannot point outside the library. */
        NSString *name = [manifest substringWithRange:[match rangeAtIndex:1]];
        NSCharacterSet *unsafe = [NSCharacterSet characterSetWithCharactersInString:@"/\\:"];
        if (name.length && ![name isEqualToString:@"."] && ![name isEqualToString:@".."] &&
            [name rangeOfCharacterFromSet:unsafe].location == NSNotFound &&
            [name rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].location == NSNotFound)
            return name;
    }
    return nil;
}

static NSString *LauncherDataInDrive(NSString *drive)
{
    int fd = open(drive.fileSystemRepresentation, O_RDONLY | O_DIRECTORY | O_NOFOLLOW_ANY | O_CLOEXEC);
    if (fd < 0) return nil;
    close(fd);
    NSArray<NSString *> *installs = @[@"Activision/Call of Duty 2", @"Call of Duty 2"];
    for (NSString *programFiles in @[@"Program Files (x86)", @"Program Files"]) {
        NSString *programs = [drive stringByAppendingPathComponent:programFiles];
        for (NSString *install in installs) {
            NSString *data = LauncherPhysicalGame([programs stringByAppendingPathComponent:install]);
            if (data) return data;
        }
        for (NSString *relative in @[@"Steam/steamapps", @"Steam/SteamApps"]) {
            NSString *apps = [programs stringByAppendingPathComponent:relative];
            NSString *common = [apps stringByAppendingPathComponent:@"common"];
            NSString *name = LauncherBottleSteamName(apps);
            NSString *data = name ? LauncherPhysicalGame([common stringByAppendingPathComponent:name]) : nil;
            if (!data) data = LauncherPhysicalGame([common stringByAppendingPathComponent:@"Call of Duty 2"]);
            if (data) return data;
        }
    }
    for (NSString *install in @[@"Call of Duty 2", @"Activision/Call of Duty 2", @"Games/Call of Duty 2"]) {
        NSString *data = LauncherPhysicalGame([drive stringByAppendingPathComponent:install]);
        if (data) return data;
    }
    return nil;
}

NSString *LauncherDataInPrefix(NSString *prefix)
{
    return LauncherDataInDrive([prefix stringByAppendingPathComponent:@"drive_c"]) ?:
           LauncherDataInDrive([prefix stringByAppendingPathComponent:@"pfx/drive_c"]);
}

static NSString *LauncherFindBottleData(void)
{
    /* Whisky's default is another app's protected container. Do not probe it.
       Scan just one level of each known folder, never a whole home or drive. */
    for (NSString *relative in LauncherBottleRoots()) {
        NSString *bottles = [NSHomeDirectory() stringByAppendingPathComponent:relative];
        int fd = open(bottles.fileSystemRepresentation, O_RDONLY | O_DIRECTORY | O_NOFOLLOW_ANY | O_CLOEXEC);
        if (fd < 0) continue;
        DIR *directory = fdopendir(fd);
        if (!directory) { close(fd); continue; }
        NSMutableArray<NSString *> *names = [NSMutableArray array];
        for (struct dirent *entry; names.count < 512 && (entry = readdir(directory)); ) {
            if (entry->d_name[0] == '.' || (entry->d_type != DT_DIR && entry->d_type != DT_UNKNOWN)) continue;
            NSString *name = [NSString stringWithUTF8String:entry->d_name];
            if (name) [names addObject:name];
        }
        closedir(directory);
        for (NSString *name in [names sortedArrayUsingSelector:@selector(compare:)]) {
            NSString *folder = [bottles stringByAppendingPathComponent:name];
            NSString *data = LauncherDataInPrefix(folder);
            if (!data && ([relative isEqual:HeroicGames] || [relative isEqual:LutrisGames]))
                data = LauncherPhysicalGame(folder);
            if (data) return data;
        }
    }
    NSString *wine = LauncherDataInPrefix([NSHomeDirectory() stringByAppendingPathComponent:WinePrefix]);
    if (wine) return wine;
    // Steam libraries include the extra drives recorded by the player.
    for (NSString *game in Cod2xSteamFolders()) {
        NSString *apps = game.stringByDeletingLastPathComponent.stringByDeletingLastPathComponent;
        NSString *data = LauncherDataInDrive([apps stringByAppendingPathComponent:@"compatdata/2630/pfx/drive_c"]);
        if (data) return data;
    }
    return nil;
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
