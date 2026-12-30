#import <Foundation/Foundation.h>
NS_ASSUME_NONNULL_BEGIN
NSString *LauncherHome(void);
void LauncherMigrate(void);
NSString * _Nullable LauncherFindData(NSString * _Nullable selected);
NSString * _Nullable LauncherFindUnfinishedData(void);
NSString * _Nullable LauncherDataInPrefix(NSString *prefix);
BOOL LauncherIsBottleDataFolder(NSString *folder);
BOOL LauncherSteamDownloadUnfinished(NSString *folder);
BOOL LauncherSteamRecordFinished(NSData *record, NSArray<NSString *> *names);
NSString * _Nullable LauncherSteamDataArchives(NSString *folder);
BOOL LauncherKeyValid(NSString *key);
BOOL LauncherPrepareShaders(NSString *data, NSString * _Nullable selected);
BOOL LauncherVerifyShaders(void);
NSDictionary<NSString *, NSString *> * _Nullable LauncherParseLink(NSString *link);
NS_ASSUME_NONNULL_END
