using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Windows.Platform;

/// <summary>The part of the uninstaller that touches the player's files. The uninstaller starts the installed launcher
/// for it, without a window: <c>--uninstall-look FILE</c> says what is there, <c>--uninstall-remove FILE files,key</c>
/// removes what the player chose. The answer goes into FILE, which the uninstaller made.</summary>
internal static class WindowsUninstall
{
    private const string Look = "--uninstall-look", Remove = "--uninstall-remove";

    /// <summary>The exit code when this start was for the uninstaller; null for any other start.</summary>
    internal static int? Run(string[] arguments)
    {
        if (arguments is not [Look or Remove, ..])
            return null;
        try
        {
            string folder = WindowsLauncherSession.ResolveHome();
            var platform = new Platform();
            switch (arguments)
            {
                case [Look, var answer]:
                    Write(answer, Uninstall.Facts(Uninstall.Read(folder, platform)));
                    return 0;
                case [Remove, var answer, "files" or "key" or "files,key"]:
                    string[] chosen = arguments[2].Split(',');
                    Write(answer, Uninstall.Result(Uninstall.Remove(folder, chosen.Contains("files"), chosen.Contains("key"), platform)));
                    return 0;
                default:
                    return 2;
            }
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or InvalidOperationException or
            Win32Exception or COMException)
        {
            return 1;
        }
    }

    // Windows reads an ini file as Unicode only when it starts with this mark.
    private static void Write(string path, string text) =>
        File.WriteAllText(path, text, new UnicodeEncoding(bigEndian: false, byteOrderMark: true));

    private sealed class Platform : IUninstallPlatform
    {
        private readonly WindowsCredentials credentials = new();

        private long moved;

        public void Recycle(string path)
        {
            // The files can go in several pieces: a later one must not push an earlier one out of the bin.
            long size = WindowsRecycleBin.Room(path, moved);
            WindowsRecycleBin.Recycle(path, owner: 0);
            moved += size;
        }

        public string? RealPath(string path) => WindowsFiles.RealPath(path);

        public bool CdKeyStored() =>
            credentials.ReadAsync(SetupSession.KeySecret, default).AsTask().GetAwaiter().GetResult() is not null;

        public void DeleteCdKey() =>
            credentials.WriteAsync(SetupSession.KeySecret, null, default).AsTask().GetAwaiter().GetResult();

        public void DeleteServerPasswords()
        {
#if !UPDATE_FIXTURES
            // A test build shares these names with the installed launcher, so it leaves them.
            WindowsCredentials.DeleteServerPasswords();
#endif
        }

        public bool SeparateServerRuns()
        {
            string install = Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..")) + Path.DirectorySeparatorChar;
            bool found = false;
            foreach (var process in Process.GetProcessesByName("cod2_win32_ded"))
                using (process)
                    try
                    {
                        found |= !process.HasExited &&
                            process.MainModule?.FileName?.StartsWith(install, StringComparison.OrdinalIgnoreCase) != true;
                    }
                    catch (Win32Exception) { found = true; } // Another account's: nothing says it isn't using the folder.
                    catch (InvalidOperationException) { } // It ended meanwhile.
            return found;
        }
    }
}
