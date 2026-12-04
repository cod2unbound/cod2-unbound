using System.Collections.Immutable;

namespace CoD2Unbound.Core;

public sealed record LauncherArguments(string[] Activations, ImmutableArray<string> Engine = default)
{
    public static LauncherArguments FromCommandLine(string[] arguments)
    {
        int separator = Array.IndexOf(arguments, "--");
        return separator < 0
            ? new(arguments)
            : new(arguments[..separator], [.. arguments[(separator + 1)..]]);
    }
}
