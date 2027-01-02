using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using System.Text;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    const string DropGtk = "libgtk-3.so.0";
    const string FolderHint = "Choose or drop one local Call of Duty 2 folder containing “main”.";
    [DllImport(DropGtk)] static extern void gtk_widget_set_receives_default(nint widget, int receivesDefault);
    [DllImport(DropGtk)] static extern void gtk_drag_dest_set(nint widget, int defaults, nint targets, int count, int actions);
    [DllImport(DropGtk)] static extern void gtk_drag_dest_add_uri_targets(nint widget);
    [DllImport(DropGtk)] static extern nint gtk_drag_dest_find_target(nint widget, nint context, nint targets);
    [DllImport(DropGtk)] static extern void gtk_drag_get_data(nint widget, nint context, nint target, uint time);
    [DllImport(DropGtk)] static extern void gtk_drag_finish(nint context, int success, int delete, uint time);
    [DllImport(DropGtk)] static extern int gtk_selection_data_get_format(nint selection);
    [DllImport(DropGtk)] static extern nint gtk_selection_data_get_target(nint selection);
    [DllImport(DropGtk)] static extern nint gtk_selection_data_get_data_with_length(nint selection, out int length);
    [DllImport("libgdk-3.so.0")] static extern nint gdk_atom_intern(string name, int onlyIfExists);

    delegate int FolderDrop(nint widget, nint context, int x, int y, uint time, nint data);
    delegate void FolderData(nint widget, nint context, int x, int y, nint selection, uint info, uint time, nint data);

    bool OnFolderStep(SetupSession setup) => !closed && !quitting && app.Setup == setup &&
        launcher.Desktop.Page == LinuxPage.Setup && setup.Step == SetupStep.Data;

    nint SetupFolderPicker(SetupSession setup, bool found)
    {
        nint choose = Button(found ? "Choose a Different Folder…" : "Choose Folder…", async () =>
        {
            if (!OnFolderStep(setup)) return;
            if (await dialogs.PickFolderAsync("Choose the Call of Duty 2 folder") is { } path)
                SelectSetupFolder(setup, LinuxFolderDrop.ResolveFolder(path));
        });
        nint check = Button("Check Again", () =>
        {
            if (OnFolderStep(setup))
            {
                StopSteamWatch();
                setup.CheckDataAgain();
            }
            return Task.CompletedTask;
        }, "quiet");
        // Preserve the wizard's Continue default unless a picker button has keyboard focus.
        nint discsButton = Button("Install from Discs…", () => AddDiscAsync(setup));
        gtk_widget_set_receives_default(discsButton, 1);
        gtk_widget_set_receives_default(choose, 1);
        gtk_widget_set_receives_default(check, 1);
        return Stack(Text("Drag your Call of Duty 2 folder here", "heading"), Row(choose, discsButton, check));
    }

    nint SetupFolderCard(SetupSession setup, nint card) =>
        UriDropWidget(card, () => OnFolderStep(setup), data => ReceiveFolderDrop(setup, data));

    bool AcceptFileDrop() => !closed && !quitting && app.Ready && !PlayerOpen && !jumpOpen &&
        launcher.Desktop.Review is null && (launcher.Desktop.Page != LinuxPage.Configs || directoryImport is null);

    nint EnableFileDrop(nint body) => AcceptFileDrop() ? UriDropWidget(body, AcceptFileDrop, ReceiveFileDrop) : body;

    // A drop cannot open a URL, a directory or a profile backup. Use the same validation
    // and serialized review queue as the desktop entry, including credential-file exclusions.
    static LinuxActivation? DroppedFile(ReadOnlySpan<byte> data)
    {
        if (data.Length is 0 or > LinuxFolderDrop.MaximumBytes || data.Contains((byte)0)) return null;
        string text;
        try { text = new UTF8Encoding(false, true).GetString(data); }
        catch (DecoderFallbackException) { return null; }

        LinuxActivation? file = null;
        foreach (var item in text.Replace("\r\n", "\n").Split('\n'))
        {
            if (item.Any(char.IsControl)) return null;
            if (item.Length == 0 || item.StartsWith('#')) continue;
            if (file is not null || !item.StartsWith("file:", StringComparison.OrdinalIgnoreCase)) return null;
            file = LinuxActivation.Parse([item]);
            if (file is not (LinuxActivation.Config or LinuxActivation.Demo)) return null;
        }
        return file;
    }

    bool ReceiveFileDrop(byte[] bytes)
    {
        if (working || !AcceptFileDrop()) return false;
        var file = DroppedFile(bytes);
        Queue(() =>
        {
            if (!AcceptFileDrop()) return Task.CompletedTask;
            if (file is null) Notice("Drop one local .cfg config file or a .dm_1 recording.");
            else launcher.Desktop.Receive(file);
            return Task.CompletedTask;
        });
        return file is not null;
    }

    nint UriDropWidget(nint card, Func<bool> active, Func<byte[], bool> receive)
    {
        // GTK handles matching, hover and highlight. Finish the drop ourselves after checking the data.
        const int motion = 1, highlight = 2, copy = 2;
        gtk_drag_dest_set(card, motion | highlight, 0, 0, copy);
        gtk_drag_dest_add_uri_targets(card);
        nint uriList = gdk_atom_intern("text/uri-list", 0);
        On(card, "drag-drop", (FolderDrop)((widget, context, _, _, time, _) =>
        {
            if (working || !active() || gtk_drag_dest_find_target(widget, context, 0) != uriList) return 0;
            gtk_drag_get_data(widget, context, uriList, time);
            return 1;
        }));
        On(card, "drag-data-received", (FolderData)((_, context, _, _, selection, _, time, _) =>
        {
            bool accepted = false;
            try
            {
                if (working || !active()) return;
                byte[] bytes = [];
                if (selection != 0 && gtk_selection_data_get_target(selection) == uriList &&
                    gtk_selection_data_get_format(selection) == 8)
                {
                    nint value = gtk_selection_data_get_data_with_length(selection, out int length);
                    if (value != 0 && length is > 0 and <= LinuxFolderDrop.MaximumBytes)
                    {
                        bytes = new byte[length];
                        Marshal.Copy(value, bytes, 0, length);
                    }
                }
                accepted = receive(bytes);
            }
            finally { gtk_drag_finish(context, accepted ? 1 : 0, 0, time); }
        }));
        return card;
    }

    bool ReceiveFolderDrop(SetupSession setup, byte[] selection)
    {
        if (working || !OnFolderStep(setup)) return false;
        string? path = LinuxFolderDrop.Resolve(selection);
        Queue(() =>
        {
            SelectSetupFolder(setup, path);
            return Task.CompletedTask;
        });
        return path is not null;
    }

    void SelectSetupFolder(SetupSession setup, string? path)
    {
        if (!OnFolderStep(setup)) return;
        if (path is null) Notice(FolderHint);
        else
        {
            StopSteamWatch();
            setup.ChooseData(path, picked: true);
        }
    }
}
