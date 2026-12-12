using CoD2Unbound.Core;
using static CoD2Unbound.Windows.Views.PagePresentation;
using static CoD2Unbound.Windows.Views.ImportReviewDialog;

namespace CoD2Unbound.Windows.Views;

public sealed partial class ConfigsPage
{
    private async Task ShowImportReviewAsync(string initialName, ImportSource source,
        Func<CancellationToken, Task<ConfigImportSession>> load, bool newOnly = false,
        Func<double?>? setupDistance = null, string? catalogueId = null)
    {
        if (!CanEdit)
            return;
        string title = catalogueId is null ? "Review this config" : $"Review {initialName}’s setup";
        ConfigImportReceipt? receipt = null;
        bool created = false;
        string targetName = initialName;
        var destinations = new ImportReviewDestinations(model.NewId(initialName),
            newOnly ? [] : model.State.Profiles, model.Studio.ReadImportTarget, TrackGameState);
        var result = await ImportReviewDialog.ShowAsync(shell, title, initialName, source, model.Catalog, load,
            async review =>
            {
                receipt = await review.ApplyAsync(model);
                created = review.Target is ConfigImportTarget.NewLoadout;
                if (review.Target is ConfigImportTarget.Existing existing)
                    targetName = existing.Read.Profile.DisplayName;
            },
            () => CanEdit ? null : model.Studio.IsReadOnly
                ? ConfigProfileException.ReadOnlyWhilePlaying : "Finish the pending loadout change before importing.",
            row => ImportReviewDialog.ReviewCopy(row, model.Model, model.MouseDpi, setupDistance),
            () => model.Error(UsageProblem.Import), destinations);

        if (result.ShowHistory)
        {
            studioTab = 3;
            if (result.HistoryProfileId is not null)
                model.Studio.Focus(result.HistoryProfileId);
            ShowStudio();
            RenderLoadouts();
        }
        if (receipt is null)
            return;

        lastImport = (receipt, created);
        if (catalogueId is not null)
            model.CatalogueEvent(UsageKind.SetupImported, catalogueId);
        if (created)
            model.Record(new(UsageKind.LoadoutMade));
        model.Studio.Focus(receipt.ProfileId);
        studioTab = 0;
        await RefreshStudioAsync();
        string message = created ? $"Imported as a new loadout, {targetName}. Your other loadouts are unchanged."
            : $"Imported into {targetName}. History has the version from before.";
        var undo = Action("Undo", UndoImportAsync);
        undo.Tag = "UndoImport";
        undo.IsEnabled = CanEdit;
        Feedback(message, undo);
        Announce(message);

    }
}
