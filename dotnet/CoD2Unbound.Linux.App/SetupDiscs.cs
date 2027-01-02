using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    readonly LinuxDiscs discs = new(Environment.GetEnvironmentVariable("XDG_RUNTIME_DIR"));
    DiscInstall? discPlan;
    string? saveDiscsTo;
    nint setupDescription;

    void LeaveDiscs()
    {
        discPlan = null;
        discs.Dispose();
        saveDiscsTo = null;
    }

    async Task AddDiscAsync(SetupSession setup)
    {
        if (!OnFolderStep(setup)) return;
        if (await dialogs.PickFolderAsync("Choose your DVD, a CD or a folder copied from a disc.") is not { } path ||
            !OnFolderStep(setup)) return;
        StopSteamWatch();
        gtk_label_set_text(setupDescription, "Keep the disc in the drive until Setup finishes reading it.");
        try { discPlan = await Task.Run(() => discs.Read(path)); }
        catch (UnauthorizedAccessException) { Notice("Choose a disc or folder you can read."); }
        catch (IOException error) { Notice(error.Message); }
    }

    nint DiscCard(SetupSession setup, DiscInstall plan)
    {
        var missing = plan.Missing;
        string detail = missing switch
        {
            [] => plan.Size,
            ["iw_15.iwd"] when !plan.NeedsVolume => "Add the version 1.3 folder with iw_15.iwd.",
            _ => "Add another disc or a folder from your copy."
        };
        var add = Button("Add Disc…", () => AddDiscAsync(setup));
        var choose = Button("Choose Folder…", async () =>
        {
            if (await dialogs.PickWritableFolderAsync("Choose the Call of Duty 2 folder") is { } path &&
                OnFolderStep(setup)) saveDiscsTo = path;
        });
        var cancel = Button("Cancel", () => { LeaveDiscs(); return Task.CompletedTask; });
        bool ready = missing.Length == 0 && saveDiscsTo != null;
        var install = Button("Install", async () =>
        {
            if (!OnFolderStep(setup) || saveDiscsTo is not { } parent) return;
            try
            {
                string game = await Task.Run(() => app.InstallDiscs(plan, parent));
                LeaveDiscs();
                SelectSetupFolder(setup, game);
            }
            catch (UnauthorizedAccessException) { Notice("Choose a folder where you can save the game."); }
            catch (IOException error) { Notice(error.Message); }
        }, "primary", ready);
        setupFocus = missing.Length != 0 ? add : ready ? install : choose;

        nint Line(string label, string description, nint button) =>
            Row(Widget(Icon("folder", 19), "gold"), Grow(Box(true, 3,
                Text(label, "name"), Text(description, "muted"))), button);
        return Card(Line($"{16 - missing.Length} of 16 game archives found", detail, add),
            Separator(), Line("Save to", saveDiscsTo ?? "Choose a folder for the new copy.", choose),
            Row(Space(), cancel, install));
    }
}
