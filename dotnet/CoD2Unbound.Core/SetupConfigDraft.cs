namespace CoD2Unbound.Core;

/// <summary>A setup import is reviewed on Make it yours and published only on Ready.</summary>
public sealed class SetupConfigDraft
{
    private string? nameBeforeImport;

    private SetupConfigDraft(ConfigImportSession review) => Review = review;

    public ConfigImportSession Review { get; }
    public bool Accepted { get; private set; }
    public string? ImportedName { get; private set; }

    public static SetupConfigDraft? Create(ConfigImportSession review, ConfigProfileStore store)
    {
        var profiles = store.List();
        var main = profiles.FirstOrDefault(profile => profile.DisplayName.Equals("Main", StringComparison.OrdinalIgnoreCase));
        review.SetTarget(main is null
            ? new ConfigImportTarget.NewLoadout(LoadoutName.Identifier("Main", profiles.Select(profile => profile.Id)), "Main")
            : new ConfigImportTarget.Existing(store.Read(main.Id)));
        return review.Rows.Any(row => row.CanSelect) ? new(review) : null;
    }

    public string Accept(string currentName)
    {
        string? incoming = Review.PreviewSelectedPlayerName();
        if (incoming != ImportedName)
        {
            currentName = RestoreName(currentName);
            nameBeforeImport = currentName;
            ImportedName = incoming;
            currentName = incoming ?? currentName;
        }
        Accepted = true;
        return currentName;
    }

    public string RestoreName(string currentName) =>
        currentName == ImportedName ? nameBeforeImport ?? "" : currentName;

    internal async ValueTask ApplyAsync(ConfigProfileStore store, string? name)
    {
        var receipt = Review.Receipt ?? await Review.ApplySetupAsync(store, name).ConfigureAwait(false);
        var active = store.ActiveSelection();
        if (active.ProfileId is null)
            store.Select(receipt.ProfileId, active.OriginalBytes);
    }
}
