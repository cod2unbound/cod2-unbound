using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    bool advancedOpen, advancedDeleting, advancedRejected;
    LinuxBindingEditor? advancedEditor;
    LinuxBindingReview? advancedReview;
    ConfigStudioSession? advancedStudio;
    ConfigProfileRead? advancedSource;
    string? advancedFolder;

    void ResetAdvancedBinds()
    {
        advancedEditor = null;
        advancedReview = null;
        advancedStudio = null;
        advancedSource = null;
        advancedFolder = null;
        advancedDeleting = advancedRejected = false;
    }

    async Task<bool> LeaveAdvancedBindsAsync()
    {
        if (advancedEditor is { } editor && !await editor.CanLeaveAsync(() => AskAsync(
            "Discard changes to this bind?", "The draft has not been saved to the loadout.", "Discard"))) return false;
        ResetAdvancedBinds();
        return true;
    }

    Task AdvancedRun(Action action)
    {
        try { action(); }
        catch (ConfigChainException error)
        {
            Notice(error.Failure == ConfigChainFailure.Locked ? "Unlock the key or action before changing it." : error.Message);
        }
        catch (ConfigBindingException) { Notice("Unlock this key or its current action before changing it."); }
        catch (ConfigEditException error) { Notice(error.Message); }
        catch (ConfigProfileException error) { Notice(error.Message); }
        catch (InvalidDataException error) { Notice(error.Message); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            Notice("Couldn’t read or save this bind. Check folder access and refresh the loadout.");
        }
        return Task.CompletedTask;
    }

    Task OpenAdvancedAsync(ConfigStudioSession studio, ConfigProfileRead current, string? id = null, EngineKey? key = null)
        => AdvancedRun(() =>
        {
            if (bindingDefaults is not { } defaults || defaults.Dialect != studio.Dialect ||
                defaults.Folder != app.Setup.DataPath || studio.State.Current is not { } shown ||
                shown.Profile.Id != current.Profile.Id || !shown.Version.Matches(current.Version))
                throw new ConfigProfileException(ConfigProfileFailure.Conflict);
            var editor = new LinuxBindingEditor(studio, configCatalog.Value, defaults.Keys, id);
            if (id is null) editor.Draft.Key = key;
            ResetAdvancedBinds();
            advancedOpen = true;
            advancedEditor = editor;
            advancedStudio = studio;
            advancedSource = current;
            advancedFolder = defaults.Folder;
        });

    nint AdvancedBindsPage(ConfigStudioSession studio, ConfigProfileRead current)
    {
        if (advancedEditor is { } editor)
        {
            if (advancedStudio != studio || advancedFolder != app.Setup.DataPath || advancedSource is not { } source ||
                source.Document.Dialect != studio.Dialect || source.Profile.Id != current.Profile.Id ||
                !source.Version.Matches(current.Version))
            {
                return Card(Text("The loadout changed. Reopen the bind to review the current version.", "warning"),
                    Button("Reload Binds", async () =>
                    {
                        if (await LeaveAdvancedBindsAsync()) await ReadBindingsAsync(studio.Dialect);
                    }));
            }
            if (studio.IsReadOnly) return Card(Text(ConfigProfileException.ReadOnlyWhilePlaying, "warning"),
                Button("Back to Binds", async () => { if (await LeaveAdvancedBindsAsync()) advancedOpen = false; }));
            if (advancedDeleting)
            {
                var old = LinuxBindingEditor.Entries(current).Single(item => item.Id == editor.Draft.Id);
                return Card(Text("Delete this advanced bind?", "heading"),
                    Text($"{LinuxBindings.Label(old.Key)} will stop running {old.Title}. Any unsaved changes will be discarded."),
                    Row(Button("Keep Bind", () => { advancedDeleting = false; return Task.CompletedTask; }),
                        Space(), Button("Confirm Delete", () => AdvancedRun(() =>
                        {
                            editor.Delete(true);
                            ResetAdvancedBinds();
                        }), "danger")));
            }
            return advancedReview is { } review ? AdvancedPreview(editor, review) : AdvancedDraft(editor);
        }

        List<nint> body = [Row(Text("Advanced binds", "heading"), Space(),
            Button("Back to Binds", () => { advancedOpen = false; configOffset = 0; return Task.CompletedTask; }, "quiet"))];
        try
        {
            var entries = LinuxBindingEditor.Entries(current);
            body.Add(Row(Text("Run multiple actions with one key.", "muted"), Space(),
                Button("New Bind", () => OpenAdvancedAsync(studio, current), "primary", !studio.IsReadOnly)));
            if (entries.IsEmpty) body.Add(Text("No advanced binds in this loadout.", "muted"));
            if (entries.Length > 8) body.Add(ConfigPages(entries.Length));
            else configOffset = 0;
            foreach (var item in entries.Skip(configOffset).Take(8))
                body.Add(Row(Text(LinuxBindings.Label(item.Key), "code"), Text(item.Title), Space(),
                    Text(item.Kind.ToString(), "muted"), BindingLock(studio, current, item.Key),
                    Button("Edit Bind", () => OpenAdvancedAsync(studio, current, item.Id),
                        enabled: !studio.IsReadOnly)));
        }
        catch (ConfigChainException error) { body.Add(Text(error.Message, "warning")); }
        return Card([.. body]);
    }

    nint AdvancedPreview(LinuxBindingEditor editor, LinuxBindingReview review)
    {
        List<nint> body = [Text("Review advanced bind", "heading")];
        if (!review.Blocked)
        {
            body.Add(Text($"{LinuxBindings.Label(editor.Draft.Key!.Value)}  ·  {review.Description}"));
            body.Add(Text(review.Lines, "code"));
            if (!review.HasChanges) body.Add(Text("This bind is already saved.", "muted"));
        }
        foreach (var warning in review.Warnings) body.Add(Text(warning, "warning"));
        if (review.NeedsApproval) body.Add(Text("Save Bind confirms these changes.", "warning"));
        body.Add(Row(Button("Back to Editor", () => { advancedReview = null; return Task.CompletedTask; }),
            Space(), Button("Save Bind", () => AdvancedRun(() =>
            {
                editor.Save(review, approved: review.NeedsApproval);
                bindingKey = editor.Draft.Key!.Value;
                ResetAdvancedBinds();
            }), "primary", review.HasChanges && !review.Blocked)));
        return Card([.. body]);
    }

    nint AdvancedDraft(LinuxBindingEditor editor)
    {
        var bind = editor.Draft;
        Task Change(Action edit)
        {
            edit();
            editor.MarkEdited();
            return Task.CompletedTask;
        }
        nint Field(string value, string hint, Action<string> assign) => Entry(value, hint, text =>
        {
            editor.MarkEdited();
            if (GameSessionLog.Filter(text, [], "") != text || PlayerReport.Clean(text) != text.Trim())
            {
                advancedRejected = true;
                assign("");
            }
            else assign(text);
        });

        List<nint> body = [Row(Text(editor.IsSaved ? "Edit advanced bind" : "New advanced bind", "heading"), Space(),
            Button("Cancel", async () => { await LeaveAdvancedBindsAsync(); }, "quiet")),
            Row(Field(bind.Name, "Bind name", value => bind.Name = value),
                Button(bind.Key is { } key ? LinuxBindings.Label(key) : "Choose Key…", () =>
                {
                    var capture = BindingCapture("Choose a key for this bind", bind.Key);
                    if (capture.Clear || capture.Key.HasValue) return Change(() => bind.Key = capture.Key);
                    return Task.CompletedTask;
                }),
                Select(["Several", "Toggle", "Cycle"], (int)bind.Kind, index => Change(() => bind.Kind = (ChainEditorKind)index))),
            Text(bind.Kind switch
            {
                ChainEditorKind.Several => "One press runs all actions in order.",
                ChainEditorKind.Toggle => "Each press selects the next value, then returns to the first.",
                _ => "Each press runs one step, then moves to the next."
            }, "muted")];

        void Steps<T>(List<T> rows, Func<int, nint> field, T blank)
        {
            for (int i = 0; i < rows.Count; i++)
            {
                int index = i;
                Task Move(int to) => Change(() => (rows[index], rows[to]) = (rows[to], rows[index]));
                body.Add(Row(Text((index + 1).ToString(), "muted"), field(index), Space(),
                    Button("Up", () => Move(index - 1), "quiet", index > 0),
                    Button("Down", () => Move(index + 1), "quiet", index + 1 < rows.Count),
                    Button("Remove", () => Change(() => rows.RemoveAt(index)), "quiet")));
            }
            body.Add(Button(bind.Kind == ChainEditorKind.Toggle ? "Add Value" : "Add Step",
                () => Change(() => rows.Add(blank))));
        }

        if (bind.Kind == ChainEditorKind.Toggle)
        {
            var options = editor.Settings;
            int selected = Array.FindIndex(options.ToArray(), spec => spec.Name.Equals(bind.Setting, StringComparison.OrdinalIgnoreCase));
            body.Add(Row(Text("Setting"), Select([.. options.Select(spec => spec.Title)], selected,
                index => Change(() => editor.ChooseSetting(options[index].Name)))));
            Steps(bind.Values, index => Field(bind.Values[index], "Value", value => bind.Values[index] = value), "");
        }
        else
        {
            var steps = bind.Kind == ChainEditorKind.Several ? bind.Several : bind.Cycle;
            Steps(steps, index =>
            {
                var step = steps[index];
                var type = Select(["Set name", "Say to everyone", "Say to team", "Game action", "Console command"],
                    (int)step.Kind, kind => Change(() => steps[index] = new((ChainStepKind)kind, "")));
                int selected = Array.FindIndex(editor.Actions.ToArray(), action => action.Name.Equals(step.Text, StringComparison.OrdinalIgnoreCase));
                nint value = step.Kind == ChainStepKind.Action && (selected >= 0 || step.Text.Length == 0)
                    ? Select([.. editor.Actions.Select(action => action.Title)], selected,
                        item => Change(() => steps[index] = step with { Text = editor.Actions[item].Name }))
                    : Field(step.Text, "Step text", text => steps[index] = step with { Text = text });
                return Stack(type, value);
            }, new ChainEditorStep(ChainStepKind.Action, ""));
        }
        body.Add(Row(editor.IsSaved ? Button("Delete Bind…", () =>
        {
            advancedDeleting = true;
            return Task.CompletedTask;
        }, "danger") : Text("Nothing is saved until you confirm.", "muted"), Space(),
            Button("Preview Bind", () => AdvancedRun(() =>
            {
                if (advancedRejected)
                {
                    advancedRejected = false;
                    Notice("Private text was cleared. Check the steps before previewing.");
                    return;
                }
                advancedReview = editor.Review();
            }), "primary")));
        return Card([.. body]);
    }
}
