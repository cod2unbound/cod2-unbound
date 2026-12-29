using System.Collections.Immutable;
using System.Globalization;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

// Guided edits stay local until Save. DPI is loadout metadata, so changing it
// alone updates the estimate without changing the speed the game uses.
internal sealed class LinuxMouseSpeed
{
    private readonly ConfigStudioSession studio;
    private readonly ConfigStudioModel model;
    private readonly ConfigRules rules;
    private readonly Func<ImmutableArray<string>> selectedRules;
    private readonly ConfigSettingSpec spec;
    private readonly ConfigDialect dialect;
    private ConfigProfileRead profile;
    private string? pendingSensitivity, dpiError, speedError;

    internal LinuxMouseSpeed(ConfigStudioSession studio, ConfigStudioModel model, ConfigRules rules,
        Func<ImmutableArray<string>> selectedRules)
    {
        this.studio = studio;
        this.model = model;
        this.rules = rules;
        this.selectedRules = selectedRules;
        dialect = studio.Dialect;
        if (model.Mode != (dialect == ConfigDialect.Stock ? ConfigCatalogMode.Stock : ConfigCatalogMode.Cod2x))
            throw new ConfigProfileException(ConfigProfileFailure.Conflict);
        spec = model.Specs.Single(setting => setting.Name == "sensitivity");
        profile = studio.State.Current ?? throw new ConfigProfileException(ConfigProfileFailure.MissingProfile);
        Cancel();
    }

    internal bool Matches(ConfigStudioSession session, ConfigProfileRead current) =>
        session == studio && session.Dialect == dialect && profile.Profile.Id == current.Profile.Id &&
        profile.Version.Matches(current.Version);

    internal double? Dpi { get; private set; }
    private string? SavedSensitivity => ConfigStudioModel.State(spec, profile.Document, profile.Metadata).Value;
    internal double? Sensitivity => (pendingSensitivity ?? SavedSensitivity) is { } text
        ? ConfigValues.Number(text, spec.Type) : null;

    private double? Reference => dpiError is null && Dpi is { } dpi
        ? Positive(ConfigMouseDpi.DistancePerSensitivity(profile with { Metadata = profile.Metadata with { Dpi = dpi } }))
        : null;

    internal double? Centimetres => speedError is null && Sensitivity is > 0 and var speed
        ? Positive(Reference / speed) : null;

    // Include valid speeds outside the usual slider range until the player moves it.
    internal (double Min, double Max)? DistanceRange
    {
        get
        {
            if (Reference is not { } basis || Centimetres is not { } distance ||
                spec.SliderRange is not { Min: > 0 } range ||
                Positive(basis / range.Max) is not { } min || Positive(basis / range.Min) is not { } max)
                return null;
            return (Math.Min(distance, min), Math.Max(distance, max));
        }
    }

    internal string? DpiBlock
    {
        get
        {
            var state = studio.State;
            if (state.ReadOnly) return ConfigProfileException.ReadOnlyWhilePlaying;
            if (state.Draft is not null) return "Save or discard the loadout draft first.";
            return state.Current is { } current && Matches(studio, current)
                ? null : "The loadout changed. Open Mouse speed again.";
        }
    }

    internal string? SpeedBlock
    {
        get
        {
            if (DpiBlock is { } block) return block;
            var ids = selectedRules();
            if (ids.IsDefault || !ids.IsEmpty && !rules.KnowsSelection(ids, model.Mode))
                return "Choose rules for this game version.";
            return model.TakeTheirsBlock(spec, studio.State, rules, ids, "the selected rules");
        }
    }

    internal string? Problem => dpiError ?? speedError;
    internal bool HasChanges => Dpi != profile.Metadata.Dpi || pendingSensitivity is not null || Problem is not null;
    internal bool CanSave => HasChanges && Problem is null && DpiBlock is null &&
        (pendingSensitivity is null || SpeedBlock is null);

    internal bool EditDpi(string text)
    {
        if (DpiBlock is not null) return false;
        if (string.IsNullOrWhiteSpace(text)) Dpi = null;
        else if (Parse(text) is >= 1 and <= 100_000 and var value) Dpi = value;
        else
        {
            dpiError = "Enter a DPI from 1 to 100000, or leave it blank.";
            return false;
        }
        dpiError = null;
        return true;
    }

    internal bool EditSensitivity(string text)
    {
        if (SpeedBlock is not null) return false;
        if (Parse(text) is not { } value || value < spec.Minimum || value > spec.Maximum)
        {
            speedError = FormattableString.Invariant($"Enter a mouse speed from {spec.Minimum} to {spec.Maximum}.");
            return false;
        }
        return Stage(value);
    }

    internal bool EditDistance(string text)
    {
        if (SpeedBlock is not null) return false;
        if (Reference is not { } basis || Parse(text) is not { } distance ||
            Positive(basis / distance) is not { } speed || speed < spec.Minimum || speed > spec.Maximum)
        {
            speedError = Reference is null ? "Set a mouse DPI and a nonzero horizontal turn rate first." :
                "Enter a distance that fits the mouse speed range.";
            return false;
        }
        return Stage(speed);
    }

    private bool Stage(double speed)
    {
        string value = ConfigValues.Clamped(speed, spec);
        pendingSensitivity = SavedSensitivity is { } saved && ConfigValues.Same(spec, saved, value) ? null : value;
        speedError = null;
        return true;
    }

    internal void Cancel()
    {
        Dpi = profile.Metadata.Dpi;
        pendingSensitivity = dpiError = speedError = null;
    }

    internal bool Save()
    {
        if (!HasChanges || Problem is not null) return false;
        if (studio.IsReadOnly) throw new ConfigProfileException(ConfigProfileFailure.GameRunning);
        if (DpiBlock is not null) throw new ConfigProfileException(ConfigProfileFailure.Conflict);
        if (pendingSensitivity is not { } speed)
            ConfigMouseDpi.Save(studio, profile, Dpi);
        else
        {
            if (SpeedBlock is not null) return false;
            var document = profile.Document.SetSetting(spec.Name, speed);
            bool updateDpi = Dpi != profile.Metadata.Dpi;
            studio.Mutate(profile.Profile.Id, store => store.Update(profile.Profile.Id, document, profile.Version,
                updateDpi ? profile.Metadata with { Dpi = Dpi } : null,
                updateDpi ? "Changed mouse speed and DPI" : "Changed mouse speed"));
        }
        profile = studio.State.Current ?? throw new ConfigProfileException(ConfigProfileFailure.MissingProfile);
        Cancel();
        return true;
    }

    private static double? Positive(double? value) => value is > 0 and var number && double.IsFinite(number) ? number : null;

    private static double? Parse(string text)
    {
        if (text.Any(char.IsControl)) return null;
        return double.TryParse(text, NumberStyles.Float, CultureInfo.CurrentCulture, out double value) ||
            double.TryParse(text, NumberStyles.Float, CultureInfo.InvariantCulture, out value) ? Positive(value) : null;
    }
}
