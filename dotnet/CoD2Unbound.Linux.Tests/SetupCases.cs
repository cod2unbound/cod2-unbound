using CoD2Unbound.Core;
using System.IO.Compression;

namespace CoD2Unbound.Linux.Tests;

internal static class SetupCases
{
    internal static async Task RunAsync()
    {
        var temp = Directory.CreateTempSubdirectory("setup-");
        try
        {
            string root = Path.Join(temp.FullName, "Games", "CoD2");
            Directory.CreateDirectory(Path.Join(root, "main"));
            var setup = LinuxSetup.CreateTrial(step: SetupStep.Welcome);
            Check(await setup.ContinueAsync() && setup.Step == SetupStep.Data, "Welcome advances to game data");
            Check(!await setup.ContinueAsync(), "A folder is required");
            for (int i = 0; i < 16; ++i)
                Archive(Path.Join(root, "main", $"iw_{i:00}.iwd"));
            Check(setup.ChooseData(root, picked: true).State == SetupDataState.Found, "Valid archive set");
            var files = new LinuxGameFiles();
            var complete = GameFilesCheck.Full(files, root, new(), TimeProvider.System);
            Check(complete.Damaged.IsEmpty && complete.Files.Length == 16, "Read all archive entries");
            var last = Path.Join(root, "main/iw_15.iwd");
            File.Delete(last);
            Check(!await setup.ContinueAsync() && setup.Step == SetupStep.Data &&
                  setup.Data.Look?.Missing.Single() == "main/iw_15.iwd", "Recheck on Continue");
            File.WriteAllBytes(last, []);
            Check(setup.CheckDataAgain().Look?.Damaged.Single() == "main/iw_15.iwd", "Incomplete download");
            File.Delete(last);
            Archive(last);
            Check(setup.CheckDataAgain().State == SetupDataState.Found, "Repaired file");
            Check(await setup.ContinueAsync() && setup.Step == SetupStep.Key && setup.DataPath == root, "Accepted folder");
            Check(setup.Back() && setup.Step == SetupStep.Data, "Back to data");
            Directory.CreateDirectory(Path.Join(root, ".DepotDownloader"));
            Check(setup.CheckDataAgain().State == SetupDataState.UnfinishedSteam, "Unfinished Steam download");
            Console.WriteLine("PASS: setup navigation, archive contents, missing and repaired files, unfinished download");
        }
        finally { temp.Delete(recursive: true); }
    }

    private static void Archive(string name)
    {
        using var zip = ZipFile.Open(name, ZipArchiveMode.Create);
        using var entry = zip.CreateEntry("sample.txt").Open();
        entry.Write("example"u8);
    }

    private static void Check(bool success, string message)
    {
        if (!success) throw new InvalidOperationException(message);
    }
}
