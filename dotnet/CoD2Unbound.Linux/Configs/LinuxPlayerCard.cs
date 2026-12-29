using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

// Window-owned editor. The presenter can debounce SaveAsync or call it on submit.
// Only retain the active selection and its name, never a copy of the full config.
internal sealed class LinuxPlayerCard(LinuxSettingsFolder home, LinuxConfigStudio configs, Func<GameEdition> engine,
    Func<bool> running)
{
    internal LinuxPlayerCard(LinuxLauncherSession app) : this(app.Folders.Data, app.Configs, () => app.Settings.Engine,
        () => app.Game.State.Running || !app.Processes.FindRunning(EngineRole.Client, default).IsEmpty) { }

    internal static ImmutableArray<string> Colors { get; } =
        ["Black", "Red", "Green", "Yellow", "Blue", "Cyan", "Pink", "White", "Allies team colour", "Axis team colour"];

    private ConfigActiveSelection? selection;
    private GameEdition edition;
    private string original = "";
    internal ImmutableArray<ConfigProfile> Choices { get; private set; } = [];
    internal ConfigProfile? Active => Choices.FirstOrDefault(profile => profile.IsActive);
    internal string Name { get; private set; } = "";
    internal bool Busy { get; private set; }
    internal bool ReadOnly => running() || selection is null || engine() != edition;
    internal bool CanEdit => !Busy && Active is not null && !ReadOnly;
    internal bool HasChanges => Name != original;
    internal ImmutableArray<ColorRun> Preview => QuakeColors.Runs(string.IsNullOrWhiteSpace(Name) ? SetupPlayer.Unknown : Name);
    internal string Tag
    {
        get
        {
            string plain = QuakeColors.Plain(Name).Trim();
            return (plain.Length == 0 ? SetupPlayer.Unknown : plain).ToUpperInvariant();
        }
    }

    internal string? Problem
    {
        get
        {
            string text = Name.Trim();
            if (SetupPlayer.NameProblem(text) is { } problem) return problem;
            try { _ = ConfigDocument.Encode(text); }
            catch (ConfigEditException error) { return error.Message; }
            return null;
        }
    }

    internal bool Edit(string text)
    {
        if (!CanEdit) return false;
        Name = text;
        return true;
    }

    // Offsets refer to the current .NET string. Omit start to append a swatch.
    internal int InsertColor(int code, int? start = null, int length = 0)
    {
        if ((uint)code >= Colors.Length) throw new ArgumentOutOfRangeException(nameof(code));
        int position = Math.Clamp(start ?? Name.Length, 0, Name.Length);
        if (!CanEdit) return position;
        string marker = "^" + (char)('0' + code);
        Name = Name.Remove(position, Math.Clamp(length, 0, Name.Length - position)).Insert(position, marker);
        return position + marker.Length;
    }

    internal Task LoadAsync(CancellationToken token = default) => UpdateAsync(true, null, token);
    internal Task SaveAsync(CancellationToken token = default) => UpdateAsync(false, null, token);
    internal Task SelectAsync(string id, CancellationToken token = default) => UpdateAsync(false, id, token);

    private async Task UpdateAsync(bool reload, string? next, CancellationToken token)
    {
        token.ThrowIfCancellationRequested();
        if (Busy) throw new ConfigProfileException(ConfigProfileFailure.Conflict);
        if (!reload && !HasChanges && next is null) return;
        Busy = true;
        try
        {
            await using var launch = await LinuxGameSession.OpenLeaseAsync(home.Root, ".launcher-start.lock", token);
            await using var lease = await LinuxGameSession.OpenLeaseAsync(home.Root, "main/players/.studio.lock", token);
            var requested = engine();
            var store = configs.Store(requested, lease);
            if (reload)
            {
                // Use Studio's normal first-load migration. While playing, only read
                // Core's display selection, which hides temporary server loadouts.
                if (!running()) configs.Open(requested, lease);
            }
            else
            {
                token.ThrowIfCancellationRequested();
                if (running()) throw new ConfigProfileException(ConfigProfileFailure.GameRunning);
                if (selection is null || requested != edition || !SameSelection(selection, store.ActiveSelection()))
                    throw new ConfigProfileException(ConfigProfileFailure.Conflict);
                if (next is not null)
                {
                    if (!Choices.Any(profile => profile.Id == next))
                        throw new ConfigProfileException(ConfigProfileFailure.MissingProfile);
                    _ = store.Read(next);
                }
                if (HasChanges)
                {
                    if (Problem is { } problem) throw new ArgumentException(problem);
                    if (Active is not { } target || !target.Id.Equals(selection.ProfileId, StringComparison.OrdinalIgnoreCase))
                        throw new ConfigProfileException(ConfigProfileFailure.Conflict);
                    string? latest = store.Read(target.Id).Document.EffectiveSetting("name");
                    if (EditableName(latest) != original) throw new ConfigProfileException(ConfigProfileFailure.Conflict);
                    store.SavePlayerName(target.Id, Name);
                }
                if (next is not null && next != Active?.Id)
                    configs.Select(configs.Open(requested, lease), next);
                // Once saved, finish publishing the matching card even on late cancellation.
                token = CancellationToken.None;
            }

            var selected = store.ActiveSelection();
            var choices = await ConfigProfileStore.ReadChoicesAsync(home, configs.Profiles.ListDirectories("main/players"),
                token, store.Dialect);
            var name = await ConfigProfileStore.ReadPlayerNameAsync(home, store.Dialect, token, preserveColors: true);
            edition = requested;
            selection = selected;
            Choices = choices;
            original = Name = EditableName(name);
        }
        finally { Busy = false; }
    }

    private static string EditableName(string? value) =>
        string.IsNullOrWhiteSpace(value) || value == SetupPlayer.Unknown ? "" : value;

    private static bool SameSelection(ConfigActiveSelection expected, ConfigActiveSelection actual) =>
        expected.OriginalBytes.HasValue == actual.OriginalBytes.HasValue &&
        expected.OriginalBytes.GetValueOrDefault().AsSpan().SequenceEqual(actual.OriginalBytes.GetValueOrDefault().AsSpan());
}
