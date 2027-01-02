using System.Collections.Immutable;
using CoD2Unbound.Core;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    WindowsProfileCandidate? installedProfile;
    ImmutableArray<WindowsProfileCandidate> setupProfiles = [];
    int setupProfileIndex;
    SetupSession? setupWizard;
    string setupFolder="", nameDraft="", displayDraft="";
    SetupConfigDraft? draft;
    ImmutableHashSet<string>? setupPrevious, setupConfirmation;
    bool setupConfirming => setupConfirmation is not null;
    int setupPageOffset;
    ConfigDialect SetupDialect => app.Settings.Engine == GameEdition.Cod2x ? ConfigDialect.Cod2x : ConfigDialect.Stock;

    void ClearSetupDraft()
    {
        draft=null;
        setupPrevious=setupConfirmation=null;
        setupPageOffset=0;
    }

    void ResetSetupEditor()
    {
        LeaveDiscs();
        ClearSetupDraft();
        installedProfile=null;
        setupProfiles=[];
        setupProfileIndex=0;
        setupWizard=null;
        setupFolder=nameDraft=displayDraft="";
    }

    async Task PrepareSetupAsync(SetupSession setup)
    {
        if(setupWizard==setup && setupFolder==setup.Data.Path)return;
        ResetSetupEditor();
        var saved=await ConfigProfileStore.ReadPlayerNameAsync(app.Folders.Data,SetupDialect,preserveColors:true);
        nameDraft=string.IsNullOrWhiteSpace(saved) || saved==SetupPlayer.Unknown ? "" : saved;
        displayDraft=LinuxSettingsSession.Modes.Contains(app.Settings.Fullscreen)?app.Settings.Fullscreen:"borderless";
        installedProfile=await LinuxInstalledProfiles.SuggestAsync(setup.Data.Path);
        setupWizard=setup;
        setupFolder=setup.Data.Path;
    }

    async Task LoadSetupConfigAsync(ConfigImportInput source)
    {
        if(source is not (ConfigImportInput.File or ConfigImportInput.Paste or ConfigImportInput.Folder))throw new ArgumentException(nameof(source));
        var review=await LinuxConfigImportFiles.ReviewAsync(source,SetupDialect,"Main");
        if(setupWizard!=app.Setup || setupFolder!=app.Setup.Data.Path || app.Setup.Step!=SetupStep.Personalize)return;
        var incoming=SetupConfigDraft.Create(review,app.Configs.Store(app.Settings.Engine));
        if(incoming is null){Notice("No settings in this file can be imported.");return;}
        if(draft is not null)nameDraft=draft.RestoreName(nameDraft);
        ClearSetupDraft();
        draft=incoming;
        setupProfiles=[];
    }

    async Task ChooseSetupProfileAsync()
    {
        if(await dialogs.PickFolderAsync("Choose a game, players or profile folder") is not {} folder)return;
        var profiles=await FindInstalledProfilesAsync(folder);
        if(setupWizard!=app.Setup || setupFolder!=app.Setup.Data.Path || app.Setup.Step!=SetupStep.Personalize)return;
        setupProfiles=profiles.Profiles;
        setupProfileIndex=0;
        if(setupProfiles.IsEmpty)Notice("No multiplayer profiles found. Choose a different folder or a config file.");
    }

    Task ReviewSetupProfileAsync(WindowsProfileCandidate profile)
    {
        if(ProfileImportSource(profile) is {} source)return LoadSetupConfigAsync(source);
        Notice("Choose a local profile folder.");
        return Task.CompletedTask;
    }

    nint SetupName()
    {
        var label=Text("", "body");
        var issue=Text("", "warning");
        var colors=lightAppearance?PlayerLight:PlayerDark;
        void Preview(string value)
        {
            nameDraft=value;
            string? problem=SetupPlayer.NameProblem(value);
            gtk_label_set_text(issue,problem??"");
            string shown=string.IsNullOrWhiteSpace(value)?SetupPlayer.Unknown:value;
            var runs=QuakeColors.Runs(shown);
            gtk_label_set_markup(label,string.Concat(runs.Select(run=>
                $"<span foreground='{colors[run.Code]}' weight='bold'>{System.Security.SecurityElement.Escape(run.Text)}</span>")));
        }
        Preview(nameDraft);
        return Stack(Entry(nameDraft,SetupPlayer.Unknown,Preview),label,issue);
    }

    static string SetupRowDetail(ConfigImportRow row)
    {
        if(row.Candidate.Reasons.Contains(ConfigImportRisk.Credential))return "Private command excluded.";
        List<string> detail=[];
        if(row.PlatformNote is {} platform)detail.Add(platform);
        if(!row.LockedNames.IsEmpty)detail.Add("Locked in Main");
        if(row.CanSelect && row.NewValue is {} value)
            detail.Add(row.OldValue is {} old?$"{old} → {value}":$"New value · {value}");
        foreach(var reason in row.Candidate.Reasons)
        {
            string note=reason==ConfigImportRisk.FileWrite?"Writes files on this computer":reason.Summary();
            if(note!=row.Title)detail.Add(note);
        }
        if(!row.CanSelect)detail.Insert(0,"Excluded");
        else if(row.Candidate.Classification==ConfigImportClassification.NeedsOk)detail.Insert(0,"Requires confirmation");
        return string.Join(" · ",detail);
    }

    nint SetupImport(SetupConfigDraft selection)
    {
        var review=selection.Review;
        bool accepted=selection.Accepted && setupPrevious is null;
        List<nint> choices=[Text(accepted?"Config ready":setupConfirming?"Confirm these changes to Main":"Review your config","heading")];
        if(accepted)
        {
            choices.Add(Text($"{review.SelectedIds.Count} selected for Main. Changes are saved when you finish setup.","muted"));
            choices.Add(Button("Review Again",()=>{
                setupPrevious=review.SelectedIds;
                setupPageOffset=0;
                return Task.CompletedTask;
            }));
        }
        else
        {
            var rows=review.Rows.Where(row=>row.Candidate.Command.Kind is not (ConfigCommandKind.Empty or ConfigCommandKind.Comment)
                && (!setupConfirming || review.SelectedIds.Contains(row.Id) &&
                    row.Candidate.Classification==ConfigImportClassification.NeedsOk)).ToArray();
            choices.Add(Text($"{review.SelectedIds.Count} selected · {review.SelectedRiskCount} require confirmation",setupConfirming?"warning":"muted"));
            const int pageSize=8;
            if(rows.Length>pageSize)
                choices.Add(Row(Button("Previous",()=>{setupPageOffset-=pageSize;return Task.CompletedTask;},"quiet",setupPageOffset>0),
                    Space(),Text($"{setupPageOffset+1}–{Math.Min(rows.Length,setupPageOffset+pageSize)} of {rows.Length}"),
                    Space(),Button("Next",()=>{setupPageOffset+=pageSize;return Task.CompletedTask;},"quiet",setupPageOffset+pageSize<rows.Length)));
            foreach(var row in rows.Skip(setupPageOffset).Take(pageSize))
            {
                if(row.Candidate.Reasons.Contains(ConfigImportRisk.Credential))
                {
                    choices.Add(Text("Private command excluded.","muted"));
                    continue;
                }
                nint title=Text(row.Title,"heading");
                if(!setupConfirming && row.CanSelect)
                    choices.Add(Row(Toggle("Include",review.SelectedIds.Contains(row.Id),v=>{
                        review.Select(row.Id,v);
                        return Task.CompletedTask;
                    }),title));
                else choices.Add(title);
                string detail=SetupRowDetail(row);
                if(detail.Length!=0)choices.Add(Text(detail,row.CanSelect && row.Candidate.Classification==ConfigImportClassification.NeedsOk?"warning":"muted"));
            }
            if(setupConfirming)
                choices.Add(Button("Keep Reviewing",()=>{
                    setupConfirmation=null;
                    setupPageOffset=0;
                    return Task.CompletedTask;
                },"quiet"));
            else if(setupPrevious is {} previous)
                choices.Add(Button("Cancel Review",()=>{
                    review.ReplaceSelection(previous);
                    setupPrevious=null;
                    return Task.CompletedTask;
                },"quiet"));

            choices.Add(Button(setupConfirming?"Confirm Import":"Use Selected Settings",()=>{
                if(review.RequiresConfirmation && setupConfirmation?.SetEquals(review.SelectedIds)!=true)
                {
                    setupConfirmation=review.SelectedIds;
                    setupPageOffset=0;
                }
                else
                {
                    nameDraft=selection.Accept(nameDraft);
                    setupPrevious=setupConfirmation=null;
                }
                return Task.CompletedTask;
            },"primary",!review.SelectedIds.IsEmpty && (!setupConfirming || setupPageOffset+pageSize>=rows.Length)));
        }
        choices.Add(Button("Remove Config",()=>{
            nameDraft=selection.RestoreName(nameDraft);
            ClearSetupDraft();
            return Task.CompletedTask;
        },"quiet"));
        return Card([..choices]);
    }

    string steamWatchMessage = "";

    void StopSteamWatch()
    {
        app.StopSteamWatch();
        steamWatchMessage = "";
    }

    async Task WaitForSteamAsync(LinuxSteamWatch watch)
    {
        bool failed = false;
        try { await watch.Completion; }
        catch (OperationCanceledException) when (watch != app.SteamWatch) { return; }
        catch (Exception) { failed = true; }

        // A folder picker or another user action may still own the queue.
        while (!closed && app.SteamWatch == watch && (working || queued)) await Task.Delay(60);
        if (closed || app.SteamWatch != watch) return;
        Queue(() =>
        {
            if (app.SteamWatch != watch) return Task.CompletedTask;
            if (!watch.IsCurrent(app.Setup)) StopSteamWatch();
            else if (!app.ApplySteamWatch(watch))
                steamWatchMessage = failed ? "Couldn’t check your Steam libraries. Try again or choose a folder." :
                    "That installation is no longer ready. Check Steam and try again.";
            else if (app.Setup.Data.State == SetupDataState.Found)
                steamWatchMessage = "Steam installation found. Check the selected folder and choose Continue.";
            return Task.CompletedTask;
        });
    }

    nint SteamWatchPanel()
    {
        if (new LinuxGameFiles().IsRegularFile(AppContext.BaseDirectory, "flatpak"))
            return Card(Text("Steam library", "heading"),
                Text("Finish installing Call of Duty 2 in Steam. Reopen this app or choose the completed game folder to give Flatpak access.", "muted"));
        bool watching = app.SteamWatch is not null;
        return Card(Row(Text("Steam library", "heading"), Space(),
                Button("Install in Steam…", () =>
                {
                    if (launcher.Hosting.LoopbackOnly || gtk_show_uri_on_window(win, "steam://install/2630", 0, 0) == 0)
                        Notice("Open Steam to install Call of Duty 2, then choose its game folder.");
                    else if (app.SteamWatch is null)
                        _ = WaitForSteamAsync(app.StartSteamWatch());
                    return Task.CompletedTask;
                }, "quiet", !launcher.Hosting.LoopbackOnly && app.Setup.Data.State != SetupDataState.Found),
                Button(watching ? "Stop Watching" : "Watch Steam Library", () =>
                {
                    StopSteamWatch();
                    if (!watching) _ = WaitForSteamAsync(app.StartSteamWatch());
                    return Task.CompletedTask;
                }, "quiet")),
            Text(watching ? "Checking for a new installation every few seconds. Stopping this check won’t interrupt Steam." :
                steamWatchMessage.Length != 0 ? steamWatchMessage :
                "Install in Steam opens the Steam installation dialog. Watch Steam Library checks local folders without opening Steam or downloading anything.", "muted"));
    }

    nint SetupPage(nint banner)
    {
        var setup=app.Setup;
        var step=setup.Step;
        var data=setup.Data;
        if(step!=SetupStep.Data && discPlan!=null)LeaveDiscs();
        if(step!=SetupStep.Data || app.SteamWatch is {} watch && !watch.IsCurrent(setup))StopSteamWatch();
        if(setupWizard is not null && (setupWizard!=setup || setupFolder!=data.Path))ResetSetupEditor();
        bool found=data.State==SetupDataState.Found;
        bool enteringKey=step==SetupStep.Key && (!setup.HasStoredKey || setup.ReplacingKey);
        nint keyInput=0;
        setupFocus=0;
        var (category,title,summary,action)=step switch
        {
            SetupStep.Welcome=>("REPORTING FOR DUTY","Welcome to CoD2 Unbound","Play Call of Duty 2 multiplayer on Linux with your own copy of the game.","Get Started"),
            SetupStep.Data when discPlan!=null=>("GAME DATA","Install from discs",discs.CanEject
                ? "You can eject this disc now. Setup keeps a temporary copy until you install or cancel."
                : "Choose your DVD or add your CDs one at a time. You can also use folders copied from the discs.", "Continue"),
            SetupStep.Data=>("GAME DATA",found?"Game data found":"Find your game data","Choose an installed copy to use it where it is, or copy the game from your discs.", "Continue"),
            SetupStep.Key=>("MULTIPLAYER",setup.ReplacingKey?"Replace your CD key":"Your CD key",
                enteringKey?"Enter the 20 characters that came with your game. Your key is saved when you finish setup.":
                    "Continue with this key or enter a different one.",enteringKey?"Use This Key":"Continue"),
            SetupStep.Personalize=>("YOUR PLAYER","Make it yours","Choose your name, display mode and config. Skip this step to leave them unchanged.","Continue"),
            SetupStep.CrashReports=>("PRIVACY","Send crash reports?","You can change your choice in Settings.","Send Crash Reports"),
            SetupStep.UsageData=>("PRIVACY","Send usage data?","You can change your choice in Settings.","Send Usage Data"),
            _=>("READY","You’re ready to play","Your choices are ready to save.","Open CoD2 Unbound")
        };
        nint Center(string text,string style)
        {
            var label=Text(text,style);
            gtk_label_set_max_width_chars(label,62);
            gtk_label_set_xalign(label,.5f);
            gtk_label_set_justify(label,2);
            return label;
        }
        nint Item(string icon, string label, string detail, string? state = null)
        {
            var caption = Grow(Box(true, 3, Text(label, "name"), Text(detail, "muted")));
            var mark = Widget(Icon(icon, 19), "gold");
            return state is null ? Row(mark, caption) :
                Row(mark, caption, Widget(Icon("circle-check"), "success"), Text(state, "success"));
        }
        List<nint> body=[];
        if (step == SetupStep.Welcome)
        {
            var mark = BrandMark(94);
            gtk_widget_set_halign(mark, 3);
            body.Add(mark);
        }
        setupDescription=Center(summary,"body");
        body.AddRange([Center(category,"eyebrow"),Center(title,"title"),setupDescription,banner]);
        if(step==SetupStep.Data && discPlan is {} plan)body.Add(DiscCard(setup,plan));
        else if(step==SetupStep.Data)
        {
            var choices=app.Copies.Select(c=>c.DataPath).ToList();
            int selected=choices.IndexOf(data.Path);
            if(selected<0 && data.Path.Length>0)
            {
                choices.Insert(0,data.Path);
                selected=0;
            }
            if(choices.Count>1)
                body.Add(Select([..choices],selected,
                    i=>{StopSteamWatch();setup.ChooseData(choices[i],true);return Task.CompletedTask;}));
            body.Add(SetupFolderCard(setup, Card(
                Row(Text(data.Path.Length==0?"No folder selected":data.Path,"code"),Space(),
                    Text(found?"✓  Game data found":"Check this folder",found?"success":"warning")),
                Text(found?SetupSession.FoundSummary:data.Problem??"Choose your game folder.","muted"),Separator(),
                Text(found?"Configs, demos and screenshots get their own folder. The files are checked in the background. You can go on.":
                    "Select the folder containing main, including all 16 game archives.","body"),
                SetupFolderPicker(setup,found))));
            body.Add(SteamWatchPanel());
        }
        if(step==SetupStep.Welcome)
            body.Add(Card(Item("folder-open", "Your Call of Duty 2 folder",
                    "Choose a Steam, disc or existing installation. The files stay where they are."),
                Separator(), Item("key-round", "Your CD key",
                    "Enter it for online play or add it later from your player card."),
                Separator(), Item("user-round", "Your player",
                    "Choose a name, a display mode and any settings you want to bring over.")));
        if(step==SetupStep.Personalize)
        {
            string[] modes=["borderless","exclusive","windowed"];
            if(!setupConfirming)
                body.Add(Card(Text("Player name","heading"),SetupName(),Separator(),
                    Row(Text("Display mode"),Space(),Choices(["Borderless","Full screen","Windowed"],Array.IndexOf(modes,displayDraft),
                        i=>{displayDraft=modes[i];return Task.CompletedTask;})),
                    Separator(),Row(Text("Bring your settings","heading"),Space(),
                        Button("Choose Profile…",ChooseSetupProfileAsync),Button("Choose Config…",async ()=>{
                        if(await dialogs.OpenFileAsync("Choose a config",[".cfg"]) is {} path)
                            await LoadSetupConfigAsync(new ConfigImportInput.File(new Uri(path)));
                    }))));
            if(!setupProfiles.IsEmpty && !setupConfirming)
            {
                string[] names=[..setupProfiles.Select(p=>PlayerReport.Clean(GameSessionLog.Filter(p.Name,[],""))+
                    (p.IsBackup?" · backup":""))];
                body.Add(Card(Text("Choose a profile to review","heading"),
                    Select(names,setupProfileIndex,i=>{setupProfileIndex=i;return Task.CompletedTask;}),
                    Row(Button("Review Profile",()=>ReviewSetupProfileAsync(setupProfiles[setupProfileIndex])),
                        Button("Cancel",()=>{setupProfiles=[];return Task.CompletedTask;},"quiet"))));
            }
            else if(draft is {} selection)body.Add(SetupImport(selection));
            else if(installedProfile is {} profile)
                body.Add(Card(Text("Existing game profile","heading"),
                    Row(Text(profile.Name),Space(),Button("Review Profile",()=>ReviewSetupProfileAsync(profile))),
                    Text("Review the settings before importing. The original profile stays in its folder.","muted")));
        }
        if(step==SetupStep.Ready)
            body.Add(Card(Item("folder-open", "Game data", setup.DataPath, "Found"),
                Separator(), Item("key-round", "CD key",
                    app.HasKeyDraft ? (app.DraftReplacesKey ? "Replace the saved CD key" : "Save your CD key") :
                    setup.HasStoredKey ? "Keep the saved CD key" : "CD key skipped. Add it later from your player card."),
                Separator(), Item("user-round", "Player", setup.Personalization?.Name ?? "Player name unchanged"),
                Separator(), Item("monitor", "Display", setup.Personalization?.Display switch
                {
                    "windowed" => "Windowed", "exclusive" => "Full screen",
                    "borderless" => "Borderless", _ => "Display unchanged"
                })));
        bool reviewPending=step==SetupStep.Personalize && (!setupProfiles.IsEmpty || draft is { Accepted:false } || setupPrevious is not null || setupConfirming);
        async Task Advance()
        {
            switch(step)
            {
                case SetupStep.Welcome: await setup.ContinueAsync(); break;
                case SetupStep.Data: if(discPlan==null && !await app.AcceptFolderAsync())Notice("Check the selected folder.");break;
                case SetupStep.Key:
                    await PrepareSetupAsync(setup);
                    if(!await app.ReviewKeyAsync(keyInput==0?"":EnteredKey(keyInput)))
                        Notice("Check the CD key before continuing.");
                    if(keyInput!=0)gtk_entry_set_text(keyInput,"");
                    break;
                case SetupStep.Personalize:
                    if(reviewPending || !setup.ReviewPersonalization(new(nameDraft.Length==0?null:nameDraft,displayDraft),draft))
                        Notice(SetupPlayer.NameProblem(nameDraft)??"Finish reviewing the selected config.");
                    break;
                case SetupStep.CrashReports: case SetupStep.UsageData:setup.ReviewPrivacy(true);break;
                case SetupStep.Ready:
                    try
                    {
                        if(await app.FinishAsync())ResetSetupEditor();
                        else Notice("Check your game folder before continuing.");
                    }
                    catch(Exception error) when(app.HasKeyDraft && error is IOException or UnauthorizedAccessException or NotSupportedException)
                    {
                        Notice("Setup couldn’t finish saving. Check your private storage and try again. You can also go Back to review your CD key.");
                    }
                    break;
            }
        }
        nint primary=Button(action,Advance,"primary",(step!=SetupStep.Data||found && discPlan==null) && !reviewPending);
        List<nint> controls=[];
        if(step==SetupStep.Key)
        {
            if(enteringKey)
            {
                body.Add(Card(KeyForm(primary,out keyInput)));
                inputs.Add(keyInput);
                setupFocus=keyInput;
                if(setup.ReplacingKey)
                    controls.Add(Button("Keep Current Key",()=>{setup.KeepStoredKey();return Task.CompletedTask;},"quiet"));
                else controls.Add(Button("Skip for Now",async ()=>{
                    await PrepareSetupAsync(setup);
                    gtk_entry_set_text(keyInput,"");
                    setup.SkipKey();
                },"quiet"));
            }
            else
            {
                List<nint> actions=[Button("Replace…",()=>{setup.ReplaceKey();return Task.CompletedTask;})];
                if(app.HasKeyDraft)actions.Add(Button(app.DraftReplacesKey?"Keep Saved Key":"Discard Key",async ()=>{
                    if(!await AskAsync("Discard the key you entered?","This key won’t be saved.","Discard"))return;
                    app.DiscardKeyDraft();
                    if(setupWizard==setup)setupWizard=app.Setup;
                },"quiet"));
                body.Add(Card(Text(app.HasKeyDraft?"Key ready to save":"CD key saved on this computer","heading"),
                    Text(CdKey.OnlineLater,"muted"),Row([..actions]),Text(KeyPrivacy,"muted")));
            }
        }
        if(step!=SetupStep.Welcome)controls.Add(Button("Back",()=>{
            StopSteamWatch();
            if(discPlan!=null){LeaveDiscs();return Task.CompletedTask;}
            if(step==SetupStep.Key)setup.KeepStoredKey();
            setup.Back();
            return Task.CompletedTask;
        }));
        if(setup.CanCancel && discPlan==null)controls.Add(Button("Cancel",()=>{StopSteamWatch();if(app.CancelReview())ResetSetupEditor();return Task.CompletedTask;},"quiet"));
        var progress = gtk_progress_bar_new();
        gtk_progress_bar_set_fraction(progress, (double)setup.StepNumber / setup.Steps.Count);
        gtk_widget_set_valign(progress, 3);
        gtk_widget_set_size_request(progress, 104, -1);
        RecordingAccessible(progress, "Setup progress");
        controls.Add(progress);
        controls.Add(Text($"Step {setup.StepNumber} of {setup.Steps.Count}","muted"));
        controls.Add(Space());
        if(step is SetupStep.CrashReports or SetupStep.UsageData)
            controls.Add(Button("Don’t Send",()=>{setup.ReviewPrivacy(false);return Task.CompletedTask;}));
        if(step==SetupStep.Personalize)
            controls.Add(Button("Skip",async ()=>{
                ResetSetupEditor();
                await PrepareSetupAsync(setup);
                setup.ReviewPersonalization(null);
            },"quiet"));
        if(step==SetupStep.Ready && !setup.CanCancel && launcher.Desktop.Review is null)
            controls.Add(Button("Find a Server",async ()=>{
                await Advance();
                if(app.Ready && launcher.Desktop.Review is null)await HomeServers(ServerScope.All);
            },"quiet"));
        controls.Add(primary);
        var form=Box(true,12,[..body]);
        gtk_widget_set_halign(form,3);
        gtk_widget_set_size_request(form,660,-1);
        gtk_widget_set_margin_top(form,step == SetupStep.Welcome ? 88 : 46);
        var footer=Widget(Row([..controls]),"footer");
        gtk_widget_set_halign(footer,3);
        gtk_widget_set_size_request(footer,760,-1);
        gtk_widget_set_margin_bottom(footer,22);
        gtk_widget_set_can_default(primary,true);
        setupDefault=primary;
        return Stack(Scroll(form),footer);
    }
    nint setupDefault, setupFocus;
}
