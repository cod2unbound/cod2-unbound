#if UPDATE_FIXTURES
using CoD2Unbound.Core;
using Microsoft.UI.Xaml.Automation.Peers;

namespace CoD2Unbound.Windows.Views;

/// <summary>Fixture builds only. COD2_UNBOUND_TEST_SETUP_STATE walks a fresh Setup to one board state with
/// the session's own transitions, over fixture folders under COD2_UNBOUND_TEST_SETUP_ROOT, so each state can
/// be pictured beside its board. Public builds compile none of this.</summary>
public sealed partial class SetupPage
{
    private static bool previewed;
    private string? previewKey, previewName;
    private bool previewColours;

    /// <summary>Re-applied after every render: the page renders again when its theme settles after loading.</summary>
    partial void AfterRender()
    {
        if (previewKey is not null && keyEditor is not null && keyEditor.Value != CdKey.Display(previewKey))
            keyEditor.Value = previewKey;
        if (previewName is not null && nameEditor is not null && nameEditor.NameText != previewName)
        {
            nameEditor.NameText = previewName;
            if (previewColours)
                nameEditor.OpenColours();
        }
    }
    private const string SampleKey = "000000000000000086D3";

    private async Task PreviewAsync()
    {
        if (previewed || Environment.GetEnvironmentVariable("COD2_UNBOUND_TEST_SETUP_STATE") is not { Length: > 0 } state ||
            Environment.GetEnvironmentVariable("COD2_UNBOUND_TEST_SETUP_ROOT") is not { Length: > 0 } root || state == "none")
            return;
        previewed = true;
        string steam = Path.Join(root, @"Steam\steamapps\common\Call of Duty 2");
        string disc = Path.Join(root, @"Games\Call of Duty 2");
        var steamCopy = new GameInstallation(steam, [], GameInstallSource.Steam);
        var discCopy = new GameInstallation(disc, [], GameInstallSource.Disc);
        await shell.RunAsync(async () =>
        {
            if (state == "welcome")
                return;
            await Setup.ContinueAsync();
            switch (state)
            {
                case "data-missing" or "data-dragging" or "data-waiting" or "data-nosteam" or "data-steam-room":
                    session.PreviewSetupCopies([]);
                    Setup.ChooseData("");
                    if (state == "data-waiting")
                        steamWatch = new CancellationTokenSource();
                    steamUnavailable = state == "data-nosteam";
                    steamRoomNeeded = state == "data-steam-room" ? new SteamDownloadProgress(SteamLanguage.English).RoomNeeded : null;
                    await RefreshAsync();
                    if (state == "data-dragging")
                        ShowDropTarget(true);
                    return;
                case "data-wrong" or "data-unfinished":
                    session.PreviewSetupCopies([]);
                    Setup.ChooseData(state == "data-wrong" ? Path.Join(root, @"Downloads\cod2-backup")
                        : Path.Join(root, @"SteamLibrary\steamapps\common\Call of Duty 2"), picked: true);
                    await RefreshAsync();
                    return;
                // The folders are made by the capture script: one without files, one with archives cut short, one without iw_15.
                case "data-missing-files" or "data-incomplete" or "data-older":
                    session.PreviewSetupCopies([]);
                    Setup.ChooseData(Path.Join(root, state, "Call of Duty 2"), picked: true);
                    await RefreshAsync();
                    return;
                case "data-copies":
                    session.PreviewSetupCopies([steamCopy, discCopy]);
                    Setup.ChooseData(steam);
                    await RefreshAsync();
                    return;
            }
            bool withDisc = state is "key-disc" or "key-nodisc";
            session.PreviewSetupCopies(withDisc ? [steamCopy, discCopy] : [steamCopy]);
            Setup.ChooseData(steam);
            if (state == "data-found")
            {
                await RefreshAsync();
                return;
            }
            await Setup.ContinueAsync();
            if (state.StartsWith("key", StringComparison.Ordinal))
            {
                if (state == "key-stored")
                {
                    await Setup.ContinueAsync(SampleKey);
                    Setup.Back();
                }
                discKeyMissing = state == "key-nodisc";
                previewKey = state switch
                {
                    "key-typing" => "0000 0000 0000 0",
                    "key-mismatch" => "000000000000000086D4",
                    "key-verified" => SampleKey,
                    _ => null
                };
                await RefreshAsync();
                return;
            }
            if (state.EndsWith("skipped", StringComparison.Ordinal))
                Setup.SkipKey();
            else
                await Setup.ContinueAsync(SampleKey);
            if (state.StartsWith("yours", StringComparison.Ordinal))
            {
                if (state is "yours-loaded" or "yours-refused")
                {
                    await RefreshAsync();
                    if (suggestedProfile is not { } profile)
                        throw new IOException("The setup picture fixture needs a player profile in the chosen game folder.");
                    await LoadProfileAsync(profile, showReview: false);
                    if (state == "yours-loaded" && configDraft is { } draft && nameEditor is { } editor)
                    {
                        var name = draft.Review.Rows.Single(row => row.Title == "Set name");
                        draft.Review.Select(name.Id, true);
                        editor.NameText = setupNameDraft = draft.Accept(editor.NameText);
                    }
                }
                else
                {
                    previewName = "^3Sgt. ^7Morrow";
                    previewColours = state == "yours-colours";
                }
                await RefreshAsync();
                return;
            }
            Setup.ReviewPersonalization(new("^3Sgt. ^7Morrow", "borderless"));
            if (state.StartsWith("crash", StringComparison.Ordinal) && Setup.Step == SetupStep.CrashReports)
            {
                await RefreshAsync();
                return;
            }
            if (Setup.Step == SetupStep.CrashReports)
                Setup.ReviewPrivacy(true);
            if (state.StartsWith("usage", StringComparison.Ordinal) && Setup.Step == SetupStep.UsageData)
            {
                await RefreshAsync();
                return;
            }
            if (Setup.Step == SetupStep.UsageData)
                Setup.ReviewPrivacy(false);
            await RefreshAsync();
        });
        if (state is "crash-preview" or "usage-preview" && previewLink is not null)
            DispatcherQueue.TryEnqueue(Microsoft.UI.Dispatching.DispatcherQueuePriority.Low, () =>
                (FrameworkElementAutomationPeer.FromElement(previewLink) as ButtonAutomationPeer
                    ?? new ButtonAutomationPeer(previewLink)).Invoke());
    }
}
#endif
