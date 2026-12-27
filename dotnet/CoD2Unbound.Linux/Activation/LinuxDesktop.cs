using CoD2Unbound.Core;
using System.Collections.Immutable;

namespace CoD2Unbound.Linux;

internal enum LinuxPage { Setup, Home, Servers, Library, Configs, Settings }

// Dispatch on the window thread. A desktop link opens a review, and never presses Join,
// imports a loadout or runs a recording on behalf of the player.
internal sealed class LinuxDesktop(LinuxLauncherSession app)
{
    private readonly Queue<LinuxActivation> pending = new();
    private readonly LauncherCommandGate commands = new();
    private LinuxPage page = LinuxPage.Home;
    private long arrivals;
    private bool closing;

    internal LinuxPage Page => app.Ready ? page : LinuxPage.Setup;
    internal bool Busy => commands.IsBusy;
    internal LinuxActivation? Review { get; private set; }
    internal ConfigImportSession? Import { get; private set; }
    internal bool SidebarVisible { get; private set; } = true;
    internal event Action? RaiseWindow;
    internal event Action? Changed;
    internal event Action<string>? Notice;

    internal void Receive(LinuxActivation? request)
    {
        ++arrivals;
        RaiseWindow?.Invoke();
        switch (request)
        {
            case null: return;
            case LinuxActivation.Invalid error: Notice?.Invoke(error.Message); return;
            case LinuxActivation.Demo when !app.Ready:
                Notice?.Invoke("Finish setup, then open the recording again.");
                return;
        }
        pending.Enqueue(request);
        Changed?.Invoke();
    }

    internal bool Navigate(LinuxPage next)
    {
        if (!app.Ready || Busy || Review is not null || closing || next == LinuxPage.Setup)
            return false;
        page = next;
        Changed?.Invoke();
        return true;
    }

    internal void ToggleSidebar()
    {
        if (Page == LinuxPage.Setup) return;
        SidebarVisible = !SidebarVisible;
        Changed?.Invoke();
    }

    // Call after setup, after a command settles and when the previous review closes.
    internal async Task<bool> OpenNextAsync(CancellationToken token = default)
    {
        if (!app.Ready || Review is not null || pending.Count == 0 ||
            !await commands.EnterAsync(() => closing, waitForBusyCommand: false))
            return false;
        try
        {
            token.ThrowIfCancellationRequested();
            var item = pending.Peek();
            switch (item)
            {
                case LinuxActivation.Connect:
                    page = LinuxPage.Servers;
                    break;
                case LinuxActivation.Demo:
                    page = LinuxPage.Library;
                    break;
                case LinuxActivation.Setup:
                    page = LinuxPage.Configs;
                    break;
                case LinuxActivation.Config or LinuxActivation.Pasted:
                    var edition = app.Settings.Engine == GameEdition.Original ? ConfigDialect.Stock : ConfigDialect.Cod2x;
                    try
                    {
                        if (item is LinuxActivation.Config config)
                            Import = await LinuxConfigImportFiles.ReviewAsync(new ConfigImportInput.File(new Uri(config.Path)),
                                edition, Path.GetFileNameWithoutExtension(config.Path), token);
                        else
                            Import = await LinuxConfigImportFiles.ReviewAsync(((LinuxActivation.Pasted)item).Input,
                                edition, "Pasted config", token);
                    }
                    catch (Exception error) when (error is IOException or UnauthorizedAccessException or
                        ConfigImportException or ConfigImportSessionException or ArgumentException or FormatException)
                    {
                        pending.Dequeue();
                        Notice?.Invoke(item is LinuxActivation.Pasted ? "Couldn’t review the pasted config. Paste plain config text." :
                            "Couldn’t open this config. Choose a readable local .cfg file.");
                        return false;
                    }
                    page = LinuxPage.Configs;
                    break;
            }
            Review = pending.Dequeue();
            return true;
        }
        finally
        {
            commands.Leave();
            Changed?.Invoke();
        }
    }

    internal void CloseReview()
    {
        if (Busy || Review is null) return;
        Review = null;
        Import = null;
        Changed?.Invoke();
    }

    internal async Task<bool> RunAsync(Func<Task> work)
    {
        if (!await commands.EnterAsync(() => closing, waitForBusyCommand: false)) return false;
        try
        {
            Changed?.Invoke();
            await work();
            return true;
        }
        finally
        {
            commands.Leave();
            Changed?.Invoke();
        }
    }

    // A second activation during a close prompt keeps the window alive to handle it.
    internal async Task<bool> RequestCloseAsync(Func<Task<bool>> confirm)
    {
        long before = arrivals;
        if (!await commands.EnterAsync(() => closing, waitForBusyCommand: false)) return false;
        try
        {
            closing = await confirm() && before == arrivals;
            return closing;
        }
        finally
        {
            commands.Leave();
            if (!closing) Changed?.Invoke();
        }
    }

    internal ImmutableArray<JumpTarget> Search(string query, LauncherLibrary library,
        IEnumerable<ConfigProfile> profiles, IEnumerable<JumpTarget> settingsAndBindings,
        Func<ShellCommand, bool> enabled)
    {
        if (!app.Ready || Review is not null) return [];
        if (string.IsNullOrWhiteSpace(query))
        {
            var recent = library.Recent.Where(Valid).Distinct().Take(3)
                .Select(address => JumpIndex.Server(ServerBrowser.SavedServer(library, address)));
            return [.. recent, .. Actions().Take(6)];
        }
        return [.. JumpIndex.Search(Entries(), query).GroupBy(target => target.Group)
            .SelectMany(group => group.Take(group.Key == JumpGroup.Actions ? 5 : 6))];

        static bool Valid(string address) => !string.IsNullOrWhiteSpace(address) && ServerBrowser.TryAddress(address) is not null;

        IEnumerable<JumpTarget> Entries()
        {
            foreach (var server in library.Cache.Where(item => Valid(item.Address))
                .Concat(library.Favorites.Concat(library.Recent).Where(Valid)
                .Select(address => ServerBrowser.SavedServer(library, address))).DistinctBy(server => server.Address))
                yield return LinuxJump.Server(server);
            foreach (var profile in profiles)
                yield return JumpIndex.Loadout(profile) with { SearchName = "loadout" };
            foreach (var entry in settingsAndBindings)
                if (entry.Enabled) yield return entry;
            foreach (var item in Actions()) yield return item;
        }

        IEnumerable<JumpTarget> Actions() => LinuxJump.Actions(enabled, app.Game.State.Running, app.Game.State.Quitting);
    }
}
