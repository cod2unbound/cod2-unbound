using CoD2Unbound.Linux;
using CoD2Unbound.Linux.Tests;

if (LinuxDisplays.TryRunProbe(args)) return;
if (args is ["--check-display", var driver, var logical, var pixels])
{
    await DisplayCases.CheckAsync(driver, logical, pixels);
    return;
}
if (args is ["--check-client", var edition, var executable, var data])
{
    await ClientCases.RunAsync(edition, executable, data);
    return;
}
if (args is ["--check-server", var variant, var binary, var root])
{
    await ServerCases.RunAsync(variant, binary, root);
    return;
}
if (args is ["--check-recording", var recording, var map])
{
    await LibraryCases.CheckRecordingAsync(recording, map);
    return;
}
if (args is ["--check-join", var mode, var player, var dedicated, var folder])
{
    await LocalJoinCases.RunAsync(mode, player, dedicated, folder);
    return;
}
if (args is ["--check-portal", var portalRoot])
{
    await PortalCases.RunAsync(portalRoot);
    return;
}
if (args.Length != 0)
    throw new ArgumentException("Expected no arguments, --check-display DRIVER LOGICAL PIXELS, --check-client/--check-server EDITION BINARY DATA, --check-join EDITION CLIENT SERVER DATA, --check-portal ROOT, or --check-recording PATH MAP.");

await InstallationCases.RunAsync();
GameDiscoveryCases.Run();
await SettingsFolderCases.RunAsync();
Cod2xFileCases.Run((home, game) => new LinuxCod2xStorage(home, game));
GameProcessCases.Run();
await SetupCases.RunAsync();
DiscCases.Run();
await HostingFilesCases.RunAsync();
ConfigCases.Run();
ActivationCases.Run();
await SessionCases.RunAsync();
await LibraryCases.RunAsync();
await InstanceCases.RunAsync();
await ServerBrowserCases.RunAsync();
ServerSelectionCases.Run();
await ReportCases.RunAsync();
UpdateCases.Run();
ConnectionReviewCases.Run();
await LibrarySessionCases.RunAsync();
await RecordingMapCases.RunAsync();
HomeCases.Run();
await SettingsSessionCases.RunAsync();
await FileDialogCases.RunAsync();
ShortcutCases.Run();
JumpCases.Run();
BindingCases.Run();
await HostingProfileCases.RunAsync();
await SteamCases.RunAsync();
await DirectoryCases.RunAsync();
GameRecoveryCases.Run();
DisplayCases.Run();
await QuitCases.RunAsync();
await PlayerCardCases.RunAsync();
await DataRepairCases.RunAsync();
await InstalledProfileCases.RunAsync();
await ServerDownloadsCases.RunAsync();
await MatchHistoryCases.RunAsync();
await BindingEditorCases.RunAsync();
await CheckupCases.RunAsync();
await ExpertSettingsCases.RunAsync();
await LoadoutExportCases.RunAsync();
await ConfigCheckerCases.RunAsync();
await HistoryReviewCases.RunAsync();
await FolderDropCases.RunAsync();
await SteamWatchCases.RunAsync();
SteamSessionCases.Run();
SteamLibraryCases.Run();
await CreditsCases.RunAsync();
await MouseSpeedCases.RunAsync();
await HostedDashboardCases.RunAsync();
await TipsCases.RunAsync();
