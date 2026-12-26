using CoD2Unbound.Linux.Tests;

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
if (args.Length != 0)
    throw new ArgumentException("Expected no arguments or --check-client/--check-server EDITION BINARY DATA.");

GameDiscoveryCases.Run();
await SettingsFolderCases.RunAsync();
GameProcessCases.Run();
await SetupCases.RunAsync();
await HostingFilesCases.RunAsync();
ConfigCases.Run();
ActivationCases.Run();
await SessionCases.RunAsync();
