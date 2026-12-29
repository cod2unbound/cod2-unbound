using CoD2Unbound.Core;
using System.Collections.Immutable;

namespace CoD2Unbound.Linux;

/// <summary>Review one setting at a time without importing the rest of the comparison profile.</summary>
internal sealed class LinuxExpertSettings(ConfigStudioSession studio, ConfigStudioModel model, ConfigProfileRead target)
{
    internal sealed record Difference(ConfigSettingSpec Spec, string Label, string Source);
    private (Difference Review, ConfigProfileRead? Source, string Value)? pending;

    internal Difference? Compare(ConfigSettingSpec spec, ConfigProfileRead source) =>
        Compare(spec, source, null);

    internal Difference? Compare(ConfigSettingSpec spec, LinuxSetupComparison player) =>
        Compare(spec, null, player);

    private Difference? Compare(ConfigSettingSpec spec, ConfigProfileRead? source, LinuxSetupComparison? player)
    {
        pending = null;
        if (source?.Profile.Id == target.Profile.Id || (source?.Document.Dialect ?? player?.Dialect) != target.Document.Dialect ||
            !model.Specs.Contains(spec) || spec.LauncherOwned)
            return null;
        var mine = ConfigStudioModel.State(spec, target.Document, target.Metadata);
        var other = ConfigStudioModel.Compare(spec, mine, source, player?.Values);
        if (other?.Value is not { } value || !Valid(spec, value)) return null;
        var review = new Difference(spec, other.Display, source?.Profile.DisplayName ?? player!.Player);
        pending = (review, source, value);
        return review;
    }

    internal ConfigHistoryEntry Take(Difference review, ConfigRules rules, ImmutableArray<string> policies)
    {
        RequireCurrent();
        if (pending is not { } shown || !ReferenceEquals(shown.Review, review) ||
            shown.Source is { } source && !source.Version.Matches(studio.ReadProfile(source.Profile.Id).Version))
            throw new ConfigProfileException(ConfigProfileFailure.Conflict);
        pending = null;
        return model.TakeTheirs(studio, review.Spec, target.Version, shown.Value, review.Source, rules, policies, "the selected rules");
    }

    internal ConfigHistoryEntry Lock(ConfigSettingSpec spec, bool locked)
    {
        RequireCurrent();
        return ConfigExpertEdits.EditMetadata(studio, target, spec, locked, null);
    }

    internal ConfigHistoryEntry Note(ConfigSettingSpec spec, string note)
    {
        RequireCurrent();
        if (!Visible(note)) throw new InvalidDataException("Remove private text from the note.");
        return ConfigExpertEdits.EditMetadata(studio, target, spec, null, note);
    }

    internal ConfigHistoryEntry Reset(ConfigSettingSpec spec)
    {
        RequireCurrent();
        return ConfigExpertEdits.Reset(model, studio, target, spec);
    }

    internal static bool Visible(string value) =>
        GameSessionLog.Filter(value, [], "") == value && PlayerReport.Clean(value) == value.Trim();

    private void RequireCurrent()
    {
        if (studio.State.Current is not { } current || current.Profile.Id != target.Profile.Id ||
            studio.Dialect != target.Document.Dialect || !target.Version.Matches(current.Version))
            throw new ConfigProfileException(ConfigProfileFailure.Conflict);
    }

    // Only copy values supported by the same controls used for a manual edit.
    private static bool Valid(ConfigSettingSpec spec, string value)
    {
        if (!Visible(value)) return false;
        if (spec.Type == "bool") return value is "0" or "1";
        if (spec.Type == "enum") return spec.Choices.Contains(value, StringComparer.OrdinalIgnoreCase);
        if (spec.Type is not ("float" or "int") ||
            !double.TryParse(value, System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture,
                out var number) || !double.IsFinite(number) || number < spec.Minimum || number > spec.Maximum)
            return false;
        return spec.Type == "int" ? number == Math.Truncate(number) && number is >= int.MinValue and <= int.MaxValue
            : float.IsFinite((float)number);
    }
}
