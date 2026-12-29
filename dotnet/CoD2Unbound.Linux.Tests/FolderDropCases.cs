using System.IO.Compression;
using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class FolderDropCases
{
    internal static async Task RunAsync()
    {
        var temp = Directory.CreateTempSubdirectory("linux-folder-drop-");
        try
        {
            string library = temp.CreateSubdirectory("Library").FullName;
            string relative = "steamapps/common/Call of Duty 2";
            string game = Path.Join(library, relative);
            Directory.CreateDirectory(Path.Join(game, "main"));
            foreach (string archive in GameArchives.Required)
            {
                using var zip = ZipFile.Open(Path.Join(game, archive), ZipArchiveMode.Create);
                using var entry = zip.CreateEntry("example.txt").Open();
                entry.Write("synthetic"u8);
            }

            string uri = new Uri(game).AbsoluteUri;
            string? Drop(string text) => LinuxFolderDrop.Resolve(Encoding.UTF8.GetBytes(text));
            Check(Drop("# one selection\r\n" + uri + "/\r\n") == game &&
                Drop(uri.Replace("file:///", "file://localhost/") + "\n") == game, "Single local folder");
            string alias = Path.Join(temp.FullName, "alias");
            Directory.CreateSymbolicLink(alias, library);
            Check(Drop(new Uri(Path.Join(alias, relative)).AbsoluteUri) == game, "Steam library alias");
            string directLink = Path.Join(temp.FullName, "install-link");
            Directory.CreateSymbolicLink(directLink, game);
            string escaped = temp.CreateSubdirectory("literal%20 #é").FullName;
            Check(Drop(new Uri(temp.FullName).AbsoluteUri + "/literal%2520%20%23%C3%A9") == escaped, "Decode filename once");

            foreach (string input in new[]
            {
                "", "# comment only", game, uri + "\r\n" + uri, uri + "\nhttps://example.invalid/", uri + "\0", uri + "\rfile:",
                "file://remote.invalid" + game, "file:relative", "https://example.invalid/", uri + "?extra", uri + "#extra",
                uri + "/%2E%2E", uri + "/%2F", uri + "/%5C", uri + "/%00", uri + "/%x0", uri + "/%ff",
                new Uri(Path.Join(game, "main/iw_00.iwd")).AbsoluteUri, new Uri(directLink).AbsoluteUri
            }) Check(Drop(input) is null, "Rejected unsupported or ambiguous selection");
            Check(LinuxFolderDrop.Resolve([0xff]) is null &&
                Drop("#" + new string('x', LinuxFolderDrop.MaximumBytes) + "\n" + uri) is null, "Strict UTF-8 and size limit");

            var setup = LinuxSetup.CreateTrial();
            var choice = setup.ChooseData(Drop(uri)!, picked: true);
            Check(choice.State == SetupDataState.Found && setup.DataWasPicked && setup.Step == SetupStep.Data,
                "Drop uses ordinary setup inspection and does not advance");
            Check(await setup.ContinueAsync() && setup.DataPath == game, "Explicit Continue accepts the folder");
            Check(setup.Back(), "Back to Game Data");
            File.Delete(Path.Join(game, "main/iw_15.iwd"));
            Check(setup.ChooseData(Drop(uri)!, picked: true).State == SetupDataState.Damaged &&
                !await setup.ContinueAsync(), "Incomplete copy cannot advance");
        }
        finally { temp.Delete(recursive: true); }
        Console.WriteLine("PASS Linux folder drop URI validation, Steam library resolution and explicit setup confirmation");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidDataException("Linux folder drop failed for " + scenario);
    }
}
