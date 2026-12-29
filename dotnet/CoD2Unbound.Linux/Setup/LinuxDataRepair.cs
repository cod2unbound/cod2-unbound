using CoD2Unbound.Core;
using System.Collections.Immutable;
using System.Text;

namespace CoD2Unbound.Linux;

internal sealed partial class LinuxLauncherSession
{
    private LinuxDataRepair? repair;
    internal LinuxDataRepair Repair => repair ??= new(this);

    // Used from the desktop command gate. The completed setup remains active during a
    // review. No launch, server connection, key lookup or setup reset happens here.
    internal sealed class LinuxDataRepair(LinuxLauncherSession app)
    {
        private SetupSession? reviewed;
        private string? original;
        private bool retry;

        internal SetupDataChoice? Proposed { get; private set; }
        private bool Current => app.Ready && app.Setup == reviewed && app.Setup.DataPath == original;
        internal bool CanApply => Current && Proposed?.State == SetupDataState.Found && !app.Game.State.Running;
        internal bool CanRetry => Current && retry && !app.Game.State.Running;

        internal void Cancel()
        {
            reviewed = null;
            original = null;
            Proposed = null;
            retry = false;
        }

        // Consume once from a separate Try Again action. The caller still owns the
        // specific action and any required confirmations.
        internal bool TakeRetry()
        {
            bool allowed = CanRetry;
            Cancel();
            return allowed;
        }

        private void RequireSetup()
        {
            if (!app.Ready) throw new InvalidOperationException("Finish setup before changing the game folder.");
        }

        internal async Task<LaunchRecovery> DiagnoseAsync(GameEdition edition, CancellationToken token = default)
        {
            RequireSetup();
            Cancel();
            string path = app.Setup.DataPath;
            var known = app.Check.Result;
            bool installed = app.Preferences.Editions.Contains(edition);
            return await Task.Run(() =>
            {
                var choice = Inspect(path);
                if (choice.State is SetupDataState.UnfinishedSteam or SetupDataState.InOwnFolder)
                    return new LaunchRecovery(LaunchRecoveryKind.Folder, choice.Problem!, path);
                if (choice.Look is { } look && GameFilesWords.Problem(look) is { } problem)
                    return new LaunchRecovery(LaunchRecoveryKind.Files, problem, path);
                if (choice.State == SetupDataState.Found && known is { Damaged.IsEmpty: false } &&
                    known.Folder == path && known.StandsFor(path, choice.Look!.Files) &&
                    GameFilesWords.Problem(new([], known.Damaged, known.Files)) is { } damage)
                    return new LaunchRecovery(LaunchRecoveryKind.Files, damage, path);
                return LaunchRecovery.Classify(path, choice.State == SetupDataState.Found, installed,
                    "The game couldn’t start. Check your game settings.", GameArchives.Gone(app.files, path));
            }, token);
        }

        internal async Task<ImmutableArray<GameInstallation>> DiscoverAsync(CancellationToken token = default)
        {
            RequireSetup();
            var candidates = await app.discovery.DiscoverAsync(token);
            string preferred = app.Setup.DataPath;
            return await Task.Run(() =>
            {
                var copies = LinuxGameDiscovery.Complete(app.files, preferred,
                    candidates.Where(copy => !app.OwnFolder(copy.DataPath)));
                return copies.Where(copy =>
                {
                    token.ThrowIfCancellationRequested();
                    return Inspect(copy.DataPath).State == SetupDataState.Found;
                }).ToImmutableArray();
            }, token);
        }

        internal Task<SetupDataChoice> CheckAgainAsync(CancellationToken token = default) =>
            ProposeAsync(Current && Proposed is { } proposal ? proposal.Path : app.Setup.DataPath, token);

        internal async Task<SetupDataChoice> ProposeAsync(string path, CancellationToken token = default)
        {
            RequireSetup();
            Cancel();
            reviewed = app.Setup;
            original = reviewed.DataPath;
            var choice = await Task.Run(() => Inspect(path), token);
            token.ThrowIfCancellationRequested();
            if (!Current) throw SelectionChanged();
            return Proposed = choice;
        }

        private SetupDataChoice Inspect(string path)
        {
            var empty = new GameArchiveSurvey(0, GameArchives.Required);
            if (!Path.IsPathFullyQualified(path) || path.StartsWith("//", StringComparison.Ordinal) ||
                path.Any(c => char.IsControl(c) || c is '"' or '+' or ';' or '\\') ||
                path.Split('/').Any(part => part is "." or ".."))
                return new(path, SetupDataState.Missing, empty, "Choose a local Call of Duty 2 folder with a valid game path.");
            path = LinuxGameDiscovery.ResolveSelection(path);
            if (app.OwnFolder(path))
                return new(path, SetupDataState.InOwnFolder, empty, SetupSession.OwnFolderChosen(path));
            var choice = SetupDiscovery.Inspect(app.files, path, LinuxGameDiscovery.SteamDownloadUnfinished);
            if (choice.State == SetupDataState.Damaged && choice.Survey.Found == 0)
                return choice with { State = SetupDataState.Missing, Problem = "Connect the game drive or choose a folder containing the game’s main directory." };
            if (choice.State is not (SetupDataState.Found or SetupDataState.Damaged)) return choice;
            var look = app.files.Look(path);
            if (look is null)
                return choice with { State = SetupDataState.Damaged, Problem = "The game files couldn’t be read. Check access to this folder." };
            var gone = GameArchives.Gone(app.files, path);
            if (!gone.IsEmpty) look = look with { Missing = gone };
            if (GameFilesWords.Problem(look) is { } problem)
                return choice with { State = SetupDataState.Damaged, Problem = problem, Look = look };
            return choice with { Look = look };
        }

        internal async Task<SetupDataChoice> ApplyAsync(CancellationToken token = default,
            IProgress<GameFilesProgress>? progress = null)
        {
            if (!CanApply || Proposed is not { } proposal) throw SelectionChanged();
            string path = proposal.Path;
            var control = new GameFilesControl();
            using var cancel = token.Register(control.Cancel);
            GameFilesResult result;
            try
            {
                result = await Task.Run(() => GameFilesCheck.Full(app.files, path, control, TimeProvider.System,
                    status => progress?.Report(status)), token);
            }
            catch (GameFilesUnreadableException error)
            {
                if (!Current) throw SelectionChanged();
                return Proposed = proposal with { State = SetupDataState.Damaged, Problem = GameFilesWords.Stopped(error.Stopped) };
            }
            token.ThrowIfCancellationRequested();
            if (!Current || Proposed != proposal) throw SelectionChanged();
            if (!result.Damaged.IsEmpty)
            {
                var look = new GameFilesLook([], result.Damaged, result.Files);
                return Proposed = proposal with { State = SetupDataState.Damaged, Look = look, Problem = GameFilesWords.Problem(look) };
            }

            // Serialize publication with launches and setup review. Revalidate both
            // the prior choice and the files just verified before the atomic write.
            await using var lease = await LinuxGameSession.OpenLeaseAsync(app.Home, ".launcher-start.lock", token);
            var prior = await app.Folders.Config.ReadAsync(SetupSession.DataPathFile, token);
            if (prior is null || LinuxGameDiscovery.ResolveSelection(Encoding.UTF8.GetString(prior.Value.AsSpan())
                .TrimEnd('\r', '\n')) != original) throw SelectionChanged();
            var final = await Task.Run(() => Inspect(path), token);
            if (!CanApply || Proposed != proposal || app.Running()) throw SelectionChanged();
            if (final.State != SetupDataState.Found) return Proposed = final;
            if (final.Path != path || !result.StandsFor(path, final.Look!.Files))
                return Proposed = final with { State = SetupDataState.Damaged, Problem = "The game files changed. Check again." };
            if (path != original)
                await app.Folders.Config.WriteAsync(SetupSession.DataPathFile, [.. Encoding.UTF8.GetBytes(path + "\n")], token);

            app.Setup.AdoptSavedData(path);
            // Core normally treats two paths differing only in case as the same
            // folder. A Linux re-selection must also cancel the old check.
            await app.Check.RefreshAsync("");
            app.Check.Accept(path);
            Proposed = null;
            original = path;
            retry = app.Setup.Data.State == SetupDataState.Found;
            return retry ? final : app.Setup.Data;
        }

        private static InvalidOperationException SelectionChanged() =>
            new("Close the game and check the folder again before saving this selection.");
    }
}
