using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed record LinuxDisplaySettings(string Mode, string RequestedResolution, bool UsesLoadout,
    ImmutableArray<DisplayResolution> Choices, DisplayResolution Fitting);

// The presentation host serializes edits and applies Changed immediately. The portable session
// serializes writes and coalesces rapid changes. Invalid editor text never becomes a launch option.
internal sealed class LinuxSettingsSession(GameSettings initial, GameSettingsStorage storage, ISettingsFolder home,
    Func<string> dataPath, ImmutableArray<GameBinary> binaries, TimeProvider? clock = null)
{
    internal static ImmutableArray<string> Panes { get; } =
        ["General", "Display", "Game Data", "Privacy", "Updates", "Advanced", "About"];
    internal static ImmutableArray<string> Modes { get; } = ["borderless", "exclusive", "windowed"];
    internal static ImmutableArray<LauncherAppearance> Appearances { get; } =
        [LauncherAppearance.System, LauncherAppearance.Light, LauncherAppearance.Dark];

    private readonly LauncherSettingsSession settings = new(initial, storage, clock ?? TimeProvider.System);
    private (string Mode, string Resolution)? previousDisplay;
    private string? draft;
    private int reviewId;

    internal ImmutableArray<GameEdition> Editions { get; } =
        [.. binaries.Where(binary => binary.Role == EngineRole.Client).Select(binary => binary.Edition).Distinct().Order()];
    internal GameSettings Working => settings.Working;
    internal GameSettings Saved => settings.Saved;
    internal bool HasUnsavedChanges => Working != Saved || AdvancedDraft != Working.Advanced;
    internal string? SaveProblem { get; private set; }
    internal string AdvancedDraft => draft ?? Working.Advanced;
    internal string? AdvancedProblem { get; private set; }
    internal ImmutableArray<int> LoadoutOwnedLines { get; private set; } = [];
    internal bool AlwaysUseServerVersion => Working.DismissedWarnings.Contains(LinuxConnectionReview.SwitchVersionWarning);
    internal bool CanUndoDisplayReset => previousDisplay.HasValue;
    internal event Action<GameSettings>? Changed;

    internal void Replace(GameSettings choice)
    {
        if (choice.Advanced != Working.Advanced)
            throw new LaunchPlanException("Review additional game options before applying them.");
        ValidateChoices(choice);
        SetWorking(choice);
    }

    private void ValidateChoices(GameSettings choice)
    {
        if (!Enum.IsDefined(choice.Engine) || (choice.Engine != Working.Engine && !Editions.Contains(choice.Engine)))
            throw new LaunchPlanException("This installation doesn’t include the selected game version.");
        if (!Appearances.Contains(choice.Appearance) || choice.LastSettingsPane < 0 || choice.LastSettingsPane >= Panes.Length)
            throw new LaunchPlanException("Choose a valid appearance and settings page.");
        if (!Enum.IsDefined(choice.UsageConsent))
            throw new LaunchPlanException("Choose a valid usage data preference.");
        if (!Modes.Contains(choice.Fullscreen) || !DisplayResolution.TryParse(choice.Resolution, out _))
            throw new LaunchPlanException("Choose a valid display mode and resolution.");
        if (choice.Fps is < 0 or > 1000 || choice.Anisotropy is not (2 or 4 or 8 or 16) ||
            !(choice.Sensitivity is >= 0.01 and <= 100) || !(choice.Volume is >= 0 and <= 1) ||
            !double.IsFinite(choice.Dpi) || choice.Dpi <= 0)
            throw new LaunchPlanException("Check the frame cap, texture filtering, mouse sensitivity, DPI and volume.");
    }

    private void SetWorking(GameSettings value)
    {
        if (value.DismissedWarnings.SetEquals(Saved.DismissedWarnings))
            value = value with { DismissedWarnings = Saved.DismissedWarnings };
        if (value == Working)
            return;
        settings.Replace(value);
        Changed?.Invoke(value);
    }

    internal void SwitchEdition(GameEdition edition) => Replace(Working with { Engine = edition });
    internal void RememberServerVersion() => Replace(Working with
    {
        DismissedWarnings = Working.DismissedWarnings.Add(LinuxConnectionReview.SwitchVersionWarning)
    });
    internal void ResetWarnings() => Replace(Working with { DismissedWarnings = [] });

    internal void Reset()
    {
        ClearDraft();
        previousDisplay = null;
        var defaults = new GameSettings();
        if (!Editions.Contains(defaults.Engine))
            defaults = defaults with { Engine = Editions.IsEmpty ? Working.Engine : Editions[0] };
        SetWorking(Working.Reset(defaults));
        SaveProblem = null;
    }

    internal void Discard()
    {
        ClearDraft();
        previousDisplay = null;
        SetWorking(Saved);
        SaveProblem = null;
    }

    private void ClearDraft()
    {
        reviewId++;
        draft = AdvancedProblem = null;
        LoadoutOwnedLines = [];
    }

    internal async ValueTask<LinuxDisplaySettings> DisplayAsync(DisplayResolution native, IEnumerable<DisplayResolution> modes,
        CancellationToken token = default)
    {
        var active = await ConfigProfileStore.ReadActiveForDisplayAsync(home, token, Dialect(Working.Engine));
        var choices = DisplayResolutions.Offered(native, modes);
        string requested = active?.RequestedResolution ?? Working.Resolution;
        return new(Working.Fullscreen, requested, active is not null, choices, DisplayResolutions.Fitting(requested, choices));
    }

    internal async Task ResetDisplayAsync(CancellationToken token = default)
    {
        var active = await ConfigProfileStore.ReadActiveForDisplayAsync(home, token);
        var defaults = new GameSettings();
        previousDisplay = (Working.Fullscreen, Working.Resolution);
        Replace(Working with { Fullscreen = defaults.Fullscreen, Resolution = active is null ? defaults.Resolution : Working.Resolution });
    }

    internal void UndoDisplayReset()
    {
        if (previousDisplay is not { } previous)
            return;
        previousDisplay = null;
        Replace(Working with { Fullscreen = previous.Mode, Resolution = previous.Resolution });
    }

    private static ConfigDialect Dialect(GameEdition edition) =>
        edition == GameEdition.Original ? ConfigDialect.Stock : ConfigDialect.Cod2x;

    internal async ValueTask<AdvancedSettingsReview> EditAdvancedAsync(string text, CancellationToken token = default)
    {
        token.ThrowIfCancellationRequested();
        int id = ++reviewId;
        draft = text = text.ReplaceLineEndings("\n");
        var current = Working;
        var profile = await ConfigProfileStore.ReadActiveForLaunchAsync(home, Dialect(current.Engine), token);
        string data = dataPath();
        var result = AdvancedSettings.Inspect(current, text, profile is not null, candidate =>
        {
            var request = new ClientLaunchRequest(candidate.Engine, candidate, data.Length == 0 ? home.Root : data, home.Root)
            {
                Studio = profile?.Studio, Loadout = profile?.Values
            };
            try { _ = GameLaunchPlan.Client(request, new LinuxGameFiles()); }
            catch (LaunchPlanException error) { return error.Message; }
            return null;
        });
        token.ThrowIfCancellationRequested();
        if (id != reviewId)
            return result;
        if (current != Working)
            return await EditAdvancedAsync(text, token);
        AdvancedProblem = result.Problem;
        LoadoutOwnedLines = result.LoadoutOwnedLines;
        if (result.Candidate is { } valid)
        {
            draft = null;
            SetWorking(valid);
        }
        return result;
    }

    internal Task SaveAfterQuietAsync(CancellationToken token = default) => PersistAsync(immediately: false, token);
    internal Task FlushAsync(CancellationToken token = default) => PersistAsync(immediately: true, token);

    private async Task PersistAsync(bool immediately, CancellationToken token)
    {
        try
        {
            if (immediately)
                await settings.FlushAsync(token);
            else
                await settings.SaveAfterQuietAsync(token);
            SaveProblem = null;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            SaveProblem = "Couldn’t save launcher settings. Your changes are still here. Try again.";
            throw;
        }
    }

    // Setup and intro completion are direct commits. On failure roll back that change, keeping
    // any earlier settings edits available for retry. An editor save failure keeps the draft.
    internal async ValueTask SaveAsync(GameSettings choice, CancellationToken token = default)
    {
        token.ThrowIfCancellationRequested();
        var previous = Working;
        Replace(choice);
        var applied = Working;
        try { await FlushAsync(token); }
        catch
        {
            if (Working == applied)
                SetWorking(previous);
            throw;
        }
    }
}
