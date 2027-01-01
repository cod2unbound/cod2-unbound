using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    DateTimeOffset nextUpdateCheck = DateTimeOffset.UtcNow.AddSeconds(8);
    CancellationTokenSource? updateRequest;
    Task updateWork = Task.CompletedTask;
    bool automaticUpdate;
    string? updateProblem;

    LauncherActivity UpdateActivity => new(launcher.Game.Running || campaignRunning, dashboard.HasActive);
    bool ShowingUpdates => launcher.Desktop.Page == LinuxPage.Home ||
        launcher.Desktop.Page == LinuxPage.Settings && app.Settings.LastSettingsPane == 4;

    // Run from the existing window timer. Core owns the last-attempt and
    // successful-check clocks. A slow check must not hold the GTK command queue.
    void PollUpdates()
    {
        if (launcher.Hosting.LoopbackOnly || !launcher.Updates.CanCheck || updateRequest is not null ||
            !app.Settings.CheckUpdatesAutomatically || launcher.Game.Running || DateTimeOffset.UtcNow < nextUpdateCheck)
            return;
        BeginUpdateCheck(automatic: true);
    }

    void BeginUpdateCheck(bool automatic)
    {
        if (launcher.Hosting.LoopbackOnly || !launcher.Updates.CanCheck || updateRequest is not null) return;
        updateProblem = null;
        automaticUpdate = automatic;
        updateRequest = new();
        updateWork = RunUpdateCheckAsync(automatic, updateRequest);
    }

    async Task RunUpdateCheckAsync(bool automatic, CancellationTokenSource request)
    {
        try
        {
            var candidate = await launcher.Updates.CheckAsync(automatic, app.Settings, UpdateActivity, request.Token);
            if (candidate is not null && !closed && app.Settings.CheckUpdatesAutomatically)
            {
                bool foreground = gtk_window_is_active(win) != 0;
                await launcher.Updates.NotifyAsync(candidate, foreground, UpdateActivity, ShowUpdateNotification, request.Token);
            }
        }
        catch (OperationCanceledException) when (request.IsCancellationRequested) { }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or HttpRequestException)
        {
            updateProblem = "The check couldn’t finish. Check your connection and whether the launcher can save its settings.";
        }
        finally
        {
            nextUpdateCheck = DateTimeOffset.UtcNow + launcher.Updates.WaitForAutomaticCheck();
            updateRequest = null;
            request.Dispose();
            if (!closed && ShowingUpdates) Invalidate();
        }
    }

    async Task StopUpdatesAsync()
    {
        updateRequest?.Cancel();
        await updateWork;
    }

    async Task SetAutomaticUpdatesAsync(bool enabled)
    {
        if (!enabled && automaticUpdate) await StopUpdatesAsync();
        await SettingsSaveAsync(app.Settings with { CheckUpdatesAutomatically = enabled });
        if (enabled) nextUpdateCheck = DateTimeOffset.UtcNow.AddSeconds(8);
    }

    Task OpenReleasePageAsync(string version)
    {
        // Only a Core-validated version on the fixed project release site.
        if (launcher.Hosting.LoopbackOnly || !UpdateNotification.IsVersion(version) ||
            gtk_show_uri_on_window(win, WindowsReleaseAssets.NotesPage(version).AbsoluteUri, 0, 0) == 0)
            Notice("Couldn’t open the project release page in your browser.");
        return Task.CompletedTask;
    }

    nint UpdateControls()
    {
        var updates = launcher.Updates;
        var state = updates.State;
        bool checking = updateRequest is not null || state.IsBusy;
        bool managed = !checking && !updates.CanCheck;
        bool offline = launcher.Hosting.LoopbackOnly;
        string version = LinuxTips.ReleaseVersion(launcher.Version, state);
        string checkedLine = launcher.Servers.Library.DispatchesCheckedAt is { } date
            ? $"Last checked {date.ToLocalTime():g}." : "Not checked yet.";
        var installed = UpdateInstalledNotice.ShownIn(state) ? updates.InstalledNotice : null;
        List<nint> card = [Text(installed?.SettingsTitle ?? $"CoD2 Unbound {launcher.Version}", "heading")];
        if (managed)
        {
            if (installed is not null) card.Add(Text(installed.PreviousLine, "muted"));
            card.Add(Text(updates.Instructions));
        }
        else
        {
            if (checking) card.Add(Text("Checking for updates…", "muted"));
            else if (installed is null && (state.WasChecked || state.Issue != UpdateIssue.None))
                card.Add(Text(updates.Status, state.Issue == UpdateIssue.None ? "body" : "warning"));
            if (updateProblem is { } problem) card.Add(Text(problem, "warning"));
            card.Add(Text(installed?.SettingsDetail(checkedLine) ?? checkedLine, "muted"));
            card.Add(Text(updates.Instructions, "muted"));
            card.Add(Toggle("Check for updates automatically", app.Settings.CheckUpdatesAutomatically,
                SetAutomaticUpdatesAsync));
            card.Add(Text(offline ? "Online checks are unavailable in local-only mode." :
                "Checks for releases and project news once a day while the game is closed.", "muted"));
        }

        var actions = new List<nint> { Button(UpdateWords.WhatsNew, () => HomeNotes(version)) };
        if (checking) actions.Add(Button("Cancel Check", StopUpdatesAsync));
        else if (!managed)
        {
            actions.Add(Button(state.Issue == UpdateIssue.None ? UpdateWords.CheckNow : UpdateWords.TryAgain, () =>
            {
                BeginUpdateCheck(automatic: false);
                return Task.CompletedTask;
            }, enabled: !offline));
            if (state is { Phase: UpdatePhase.Offered, Issue: UpdateIssue.None, Offer: { } offer })
            {
                card.Add(Text(offer.Archive.Name, "code"));
                actions.Add(Button("Open Release Page", () => OpenReleasePageAsync(offer.Version), "primary", !offline));
            }
        }
        card.Add(Row([.. actions]));
        return Card([.. card]);
    }

    [DllImport("libgtk-3.so.0")] static extern int gtk_window_is_active(nint window);
    [DllImport("libgtk-3.so.0")] static extern int gtk_show_uri_on_window(nint window, string uri, uint timestamp, nint error);

    // GIO is already used by the GTK desktop. Only an acknowledged notification
    // counts toward the one-per-release limit. No action or URI is attached.
    static bool ShowUpdateNotification(string version)
    {
        if (!UpdateNotification.IsVersion(version) || !version.All(ch => char.IsAsciiDigit(ch) || ch == '.')) return false;
        nint bus = g_bus_get_sync(2, 0, 0); // G_BUS_TYPE_SESSION
        if (bus == 0) return false;
        nint args = 0, reply = 0;
        try
        {
            const string service = "org.freedesktop.Notifications";
            string message = $"('CoD2 Unbound', uint32 0, '', 'CoD2 Unbound {version} is available', " +
                "'Open Settings › Updates in the launcher.', @as [], @a{sv} {}, int32 -1)";
            args = g_variant_parse(0, message, 0, 0, 0);
            if (args == 0) return false;
            reply = g_dbus_connection_call_sync(bus, service, "/org/freedesktop/Notifications", service,
                "Notify", args, "(u)", 1, 1000, 0, 0);
            return reply != 0;
        }
        finally
        {
            if (reply != 0) g_variant_unref(reply);
            if (args != 0) g_variant_unref(args);
            g_object_unref(bus);
        }
    }

    [DllImport("libgio-2.0.so.0")] static extern nint g_bus_get_sync(int type, nint cancel, nint error);
    [DllImport("libgio-2.0.so.0")] static extern nint g_dbus_connection_call_sync(nint bus, string destination,
        string path, string service, string method, nint args, string resultType, uint flags, int timeout, nint cancel, nint error);
    [DllImport("libglib-2.0.so.0")] static extern nint g_variant_parse(nint type, string text, nint limit, nint end, nint error);
    [DllImport("libglib-2.0.so.0")] static extern void g_variant_unref(nint value);
}
