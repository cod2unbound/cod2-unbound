using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    sealed record ImportUndo(ConfigDialect Dialect, ConfigImportReceipt Receipt, bool Created, string Name);
    ImportUndo? lastImport;
    ConfigImportSession? shownImport;
    ConfigImportTarget.NewLoadout? newImportTarget;
    bool confirmImport, importDetails;

    nint UndoImportPanel(ConfigStudioSession studio, ImportUndo action)
    {
        async Task UndoAsync()
        {
            if (lastImport != action || studio.Dialect != action.Dialect || studio.IsReadOnly) return;
            if (!await AskAsync("Undo this import?", action.Created
                ? $"Move {action.Name} to Trash? Undo only works if it hasn’t changed since import."
                : $"Restore {action.Name} to the version before import? Later changes prevent Undo.", "Undo Import")) return;
            try
            {
                if (!await LeaveAdvancedBindsAsync()) return;
                studio.UndoImport(action.Receipt, action.Created, app.Configs.Profiles);
                lastImport = null;
                Notice("Import undone.");
            }
            catch (ConfigProfileException error) when (error.Failure == ConfigProfileFailure.InUse)
            {
                Notice("Choose another loadout for your next game before undoing this import.");
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException)
            {
                Notice("Couldn’t undo this import. Check the loadout’s History for changes.");
            }
        }
        return Row(Text($"Imported into {action.Name}."), Space(),
            Button("Undo Import", UndoAsync, enabled: !studio.IsReadOnly),
            Button("Dismiss", () => { lastImport = null; return Task.CompletedTask; }, "quiet"));
    }

    nint ConfigReview(ConfigStudioSession studio, ConfigImportSession review, string? installedLabel = null)
    {
        if (shownImport != review)
        {
            shownImport = review;
            newImportTarget = review.Target as ConfigImportTarget.NewLoadout;
            configImportOffset = 0;
            confirmImport = importDetails = false;
        }
        Task Close()
        {
            shownImport = null;
            newImportTarget = null;
            configImportOffset = 0;
            return ReferenceEquals(review, directoryImport?.Session) ? CloseDirectoryReview() :
                ReferenceEquals(review, checkerImport) ? CloseCheckerImportAsync() :
                installedLabel is null ? ConfigCloseReview() : CloseInstalledAsync();
        }

        if (review.Dialect != studio.Dialect)
            return Card(Text("The game version changed. Reopen this config to review it for the current version.", "warning"),
                Button("Cancel", Close));

        var profiles = studio.State.Profiles.ToArray();
        var existing = (review.Target as ConfigImportTarget.Existing)?.Read;
        int targetIndex = existing == null ? 0 : Array.FindIndex(profiles, p => p.Id == existing.Profile.Id) + 1;
        bool edit = !studio.IsReadOnly && studio.State.Draft == null;
        bool stale = existing != null && targetIndex == 0;
        if (existing != null && !stale && edit)
        {
            try { stale = !existing.Version.Matches(studio.ReadImportTarget(existing.Profile.Id).Version); }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException) { stale = true; }
        }
        Task Choose(int index)
        {
            if (!edit) return Task.CompletedTask;
            if (review.Target is ConfigImportTarget.NewLoadout draft) newImportTarget = draft;
            try
            {
                if (index == 0 && newImportTarget != null) review.SetTarget(newImportTarget);
                else if (index > 0) review.SetTarget(new ConfigImportTarget.Existing(studio.ReadImportTarget(profiles[index - 1].Id)));
                confirmImport = false;
                configImportOffset = 0;
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException)
            {
                Notice("Couldn’t read this loadout. The import destination is unchanged.");
            }
            return Task.CompletedTask;
        }

        var rows = review.Rows.Where(row => row.Candidate.Command.Kind is not (ConfigCommandKind.Empty or ConfigCommandKind.Comment)).ToArray();
        int risks = review.SelectedRiskCount;
        int selected = review.SelectedIds.Count;
        string destination = existing?.Profile.DisplayName ?? ((ConfigImportTarget.NewLoadout)review.Target).DisplayName;
        bool all = review.Mode == ConfigImportMode.Everything;
        List<nint> body = [Text(confirmImport ? "Confirm import" : "Review config", "title")];
        if (installedLabel != null) body.Add(Text(installedLabel, "code"));
        if (confirmImport)
        {
            body.Add(Text($"Import {selected} changes into {destination}?", "heading"));
            if (all) body.Add(Text("Import Everything includes every eligible command. Locked and excluded lines will stay out.", "warning"));
            if (risks > 0)
            {
                body.Add(Text("Review the commands that need your approval. Other selected changes are included too.", "warning"));
                rows = rows.Where(row => review.SelectedIds.Contains(row.Id) &&
                    row.Candidate.Classification == ConfigImportClassification.NeedsOk).ToArray();
            }
            else rows = rows.Where(row => review.SelectedIds.Contains(row.Id)).ToArray();
        }
        else
        {
            body.Add(Row(Text("Import into"), Select(["New loadout", ..profiles.Select(p => p.DisplayName)],
                stale ? -1 : targetIndex, Choose), Space(),
                Select(["Review", "Import Everything"], (int)review.Mode, i =>
                {
                    review.SetMode((ConfigImportMode)i);
                    configImportOffset = 0;
                    return Task.CompletedTask;
                })));
            if (review.Target is ConfigImportTarget.NewLoadout target)
                body.Add(Entry(target.DisplayName, "New loadout name", name => review.RenameNewTarget(target.Id, name)));
            else body.Add(Text($"This changes {destination}. History keeps the previous version.", "muted"));
            body.Add(Row(Button("Select Safe", () =>
            {
                review.ReplaceSelection(rows.Where(row => row.CanSelect && row.Candidate.Classification == ConfigImportClassification.Safe).Select(row => row.Id));
                return Task.CompletedTask;
            }), Button("Clear", () => { review.ReplaceSelection([]); return Task.CompletedTask; }, "quiet"),
                Space(), Toggle("Show commands", importDetails, value => { importDetails = value; return Task.CompletedTask; })));
        }

        body.Add(Text($"{selected} selected  ·  {risks} need approval  ·  {review.Rows.Count(row => !row.CanSelect && row.Candidate.Command.Kind is not (ConfigCommandKind.Empty or ConfigCommandKind.Comment))} excluded",
            risks > 0 ? "warning" : "muted"));
        if (review.Review.Bundle.Unresolved.Length > 0)
            body.Add(Text($"{review.Review.Bundle.Unresolved.Length} dependencies couldn’t be read. Review the affected commands.", "warning"));
        if (rows.Length > 8) body.Add(ConfigPages(rows.Length, true));
        else configImportOffset = 0;
        if (rows.Length == 0) body.Add(Text("There are no settings to import.", "muted"));
        foreach (var row in rows.Skip(configImportOffset).Take(8))
            body.Add(ImportRow(review, row, confirmImport, importDetails));

        if (!edit) body.Add(Text(ConfigProfileException.ReadOnlyWhilePlaying, "warning"));
        if (stale) body.Add(Text("The target changed. Go back and choose the destination again to review fresh values.", "warning"));
        List<nint> actions = [Button("Cancel", Close)];
        if (confirmImport) actions.Add(Button("Back", () => { confirmImport = false; configImportOffset = 0; return Task.CompletedTask; }));
        string action = confirmImport ? "Confirm Import" : review.RequiresConfirmation ? "Review Changes…" :
            existing == null ? "Import as New Loadout" : "Import Changes";
        actions.Add(Space());
        actions.Add(Button(action, async () =>
        {
            if (review != shownImport || studio.IsReadOnly || selected == 0 || stale) return;
            if (review.Target is ConfigImportTarget.NewLoadout draft)
            {
                destination = draft.DisplayName.Trim();
                if (LoadoutName.Problem(destination, profiles.Select(p => p.DisplayName), studio.IsReadOnly) is { } problem)
                {
                    Notice(problem);
                    return;
                }
                review.RenameNewTarget(draft.Id, destination);
            }
            if (review.RequiresConfirmation && !confirmImport)
            {
                confirmImport = true;
                configImportOffset = 0;
                return;
            }
            try
            {
                if (!await LeaveAdvancedBindsAsync()) return;
                var receipt = await LinuxConfigImportFiles.ApplyAsync(review, studio);
                lastImport = new(studio.Dialect, receipt, existing == null, destination);
                await Close();
                configTab = configOffset = 0;
                studio.Focus(receipt.ProfileId);
                Notice(existing == null ? "Imported a new loadout. Choose Use for Next Game to play with it." : "Saved the import in History.");
            }
            catch (ConfigImportSessionException error) { Notice(error.Message); }
            catch (ConfigImportException error) { Notice(error.Message); }
            catch (ConfigProfileException error) { Notice(error.Message); }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException)
            {
                Notice("Couldn’t finish importing. Check folder access and try again.");
            }
        }, "primary", edit && selected > 0 && !stale));
        body.Add(Row([.. actions]));
        return Stack([.. body]);
    }

    nint ImportRow(ConfigImportSession review, ConfigImportRow row, bool confirming, bool details)
    {
        if (row.Candidate.Reasons.Contains(ConfigImportRisk.Credential))
            return Text("Private command excluded.", "muted");
        bool risk = row.Candidate.Classification == ConfigImportClassification.NeedsOk;
        var title = Text(row.Title, risk && row.CanSelect ? "warning" : "heading");
        List<nint> card = [row.CanSelect && !confirming ? Row(Toggle("Include", review.SelectedIds.Contains(row.Id), value =>
        {
            review.Select(row.Id, value);
            return Task.CompletedTask;
        }), title) : title];
        if (row.PlatformNote is { } note) card.Add(Text(note, "muted"));
        if (!row.LockedNames.IsEmpty) card.Add(Text("Locked in the destination loadout.", "muted"));
        if (!row.CanSelect) card.Add(Text("Excluded", "muted"));
        else if (risk) card.Add(Text("Needs your OK", "warning"));
        foreach (var reason in row.Candidate.Reasons)
        {
            string noteText = reason == ConfigImportRisk.FileWrite ? "Writes files on this computer" : reason.Summary();
            if (noteText != row.Title) card.Add(Text(noteText, "muted"));
        }
        if (row.CanSelect && (details || confirming || risk))
        {
            if (row.PreviousLine is { } before) card.Add(Text("Before  ·  " + GameSessionLog.Filter(before, [], ""), "code"));
            if (row.SourceLine is { } after) card.Add(Text("Import  ·  " + GameSessionLog.Filter(after, [], ""), "code"));
        }
        else if (row.CanSelect && row.NewValue is { } value)
            card.Add(Text(GameSessionLog.Filter(row.OldValue is { } old ? $"{old} → {value}" : value, [], ""), "code"));
        return Card([.. card]);
    }
}
