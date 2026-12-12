namespace CoD2Unbound.Windows.Platform;

internal static class WindowsCommandLineActivation
{
    internal static string[] ReadArguments(int count, Func<int, string> readArgument)
    {
        if (count < 2)
            return [];
        // Setup's command contains exactly one quoted %1.
        if (count != 2)
            return [""];
        string argument = readArgument(1);
        return argument == "----AppNotificationActivated:" ? [] : [argument];
    }
}
