using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    enum AboutSection { Overview, Credits, Notes, Help }
    readonly LinuxCredits credits = new(typeof(Window).Assembly);
    AboutSection aboutSection;
    LinuxCreditDocument? creditDocument;
    int creditIndex, creditPage;
    string? releaseVersion;

    Task SelectCredit(int index)
    {
        creditDocument = credits.Read(index);
        creditIndex = index;
        creditPage = 0;
        return Task.CompletedTask;
    }

    nint CreditsPanel()
    {
        nint Tab(string title, AboutSection section) => Button(title, () =>
        {
            aboutSection = section;
            creditDocument = null;
            return section == AboutSection.Credits ? SelectCredit(0) : Task.CompletedTask;
        }, aboutSection == section ? "selected" : "button");
        var tabs = Segments(Tab("Acknowledgements", AboutSection.Credits), Tab("What's New", AboutSection.Notes),
            Tab("Help", AboutSection.Help), Button("Keyboard Shortcuts", () => Execute(ShellCommand.ShortcutHelp)));
        if (aboutSection == AboutSection.Overview) return tabs;
        var detail = aboutSection switch
        {
            AboutSection.Credits => CreditText(),
            AboutSection.Notes => SavedReleaseNotes(),
            _ => LocalHelp()
        };
        return Stack(tabs, Row(Tab("Back to About", AboutSection.Overview)), detail);
    }

    nint CreditText()
    {
        var entries = LinuxCredits.Entries;
        var document = creditDocument!;
        var entry = document.Entry;
        var rows = new List<nint>
        {
            Text("Acknowledgements", "heading"),
            Row(Select([.. entries.Select(item => item.Name)], creditIndex, SelectCredit), Space(),
                Text($"{creditIndex + 1} of {entries.Length}", "muted")),
            Row(Button("Previous Component", () => SelectCredit(creditIndex - 1), enabled: creditIndex > 0),
                Button("Next Component", () => SelectCredit(creditIndex + 1), enabled: creditIndex + 1 < entries.Length)),
            Text(entry.Role), Text($"{entry.Author}  ·  {entry.Licence}", "muted")
        };
        if (!document.Complete)
            rows.Add(Text("The full notice for this component is unavailable in this build.", "warning"));
        if (document.Text.Length != 0)
        {
            const int perPage = 32;
            var lines = document.Text.Split('\n');
            int pages = (lines.Length + perPage - 1) / perPage;
            Task Move(int offset) { creditPage += offset; return Task.CompletedTask; }
            if (pages > 1)
                rows.Add(Row(Text($"Page {creditPage + 1} of {pages}", "muted"), Space(),
                    Button("Previous Page", () => Move(-1), "quiet", creditPage > 0),
                    Button("Next Page", () => Move(1), "quiet", creditPage + 1 < pages)));
            rows.Add(Separator());
            rows.Add(Text(string.Join("\n", lines.Skip(creditPage * perPage).Take(perPage)), "code"));
        }
        return Card([.. rows]);
    }

    nint SavedReleaseNotes()
    {
        var releases = LinuxTips.Notes(launcher.Updates.State, launcher.Servers.Library);
        if (releases.IsEmpty)
            return Empty("newspaper", "What's New", "No release notes are saved on this computer.");
        var shown = releases.FirstOrDefault(item => item.Version == releaseVersion) ?? releases[0];
        List<nint> rows =
        [
            Row(Text("What's New", "heading"), Space(),
                Select([.. releases.Select(item => "Version " + ServerShort(item.Version, 32))], releases.IndexOf(shown), index =>
                {
                    releaseVersion = releases[index].Version;
                    return Task.CompletedTask;
                }))
        ];
        if (releaseVersion != null && shown.Version != releaseVersion)
            rows.Add(Text($"Version {releaseVersion} is unavailable. Showing saved notes for {shown.Version}.", "muted"));
        foreach (var note in shown.Notes)
        {
            rows.Add(Separator());
            rows.Add(Box(true, 5, Text(note.Tag, "eyebrow"), Text(note.Title, "heading"), Text(note.Detail)));
        }
        return Card([.. rows]);
    }

    nint LocalHelp() => Card(
        Text("Getting the game running", "heading"),
        Text("Choose the Call of Duty 2 folder that contains main. Use Verify Game Files to check the archives in your copy."),
        Row(Button("Open Game Data", () => SettingsPaneAsync(2))),
        Separator(),
        Text("Graphics", "heading"),
        Text("Start from an X11 or Wayland desktop. The game needs a 64-bit Vulkan loader and Vulkan 1.3 or later with descriptor indexing. Update your graphics driver or try another graphics chip."),
        Row(Button("Open Display Settings", () => SettingsPaneAsync(1))),
        Separator(),
        Text("Reporting a problem", "heading"),
        Text("Describe the problem and review the text before copying it. Use Review Problem Report in About to save a separate diagnostics ZIP."),
        Row(Button("Describe Problem…", OpenReportFormAsync)));
}
