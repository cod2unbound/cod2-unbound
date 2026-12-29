using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class QuitCases
{
    private static readonly GameProcessIdentity Client = new(27, DateTimeOffset.UnixEpoch);
    private static readonly GameSessionState Idle = new(null, [], null);
    private static GameSessionState Owned(GameProcessIdentity game) =>
        new(game.CreatedAt, [game], null, Activity: new(game, null, null));

    // The real desktop command gate and activation event, without initializing a session.
    private sealed class Fixture
    {
        internal LinuxDesktop Desktop { get; } = new(new LinuxLauncherSession(LinuxFolders.Resolve("/fixture"),
            "/fixture/app", [], new SessionCases.Unavailable(), action => action(), new LinuxGameDiscovery("/fixture", [])));
        internal GameSessionState Game = Idle;
        internal ImmutableDictionary<string, HostedRunState> Servers = ImmutableDictionary<string, HostedRunState>.Empty;
        internal readonly List<string> Steps = [];
        internal bool Unsaved, FailSave, FailQuit;
        internal Action? Saving;
        internal Action? Stopping;

        internal void Host(string id, HostedPhase phase, int since = 0) =>
            Servers = Servers.SetItem(id, new HostedRunState(phase, Since: DateTimeOffset.UnixEpoch.AddSeconds(since))
                { ServerName = id });

        internal Task<bool> Close(Func<LinuxQuitQuestion, LinuxQuitAnswer> answer, CancellationToken token = default)
        {
            var quit = new LinuxQuit(Desktop, _ => Task.FromResult(Game), _ => ValueTask.FromResult(Servers),
                _ =>
                {
                    Steps.Add("flush");
                    Saving?.Invoke();
                    if (FailSave) throw new IOException("Synthetic settings write failure");
                    return Task.FromResult(!Unsaved);
                }, (id, _) =>
                {
                    Check(id == Game.Activity?.Game, "Only the owned game may be stopped");
                    Steps.Add("game");
                    if (!FailQuit) Game = Idle;
                    return Task.FromResult(!FailQuit);
                }, (id, _) =>
                {
                    Steps.Add("stop " + id);
                    Servers = Servers.Remove(id);
                    Stopping?.Invoke();
                    return Task.CompletedTask;
                });
            return quit.RequestAsync(question =>
            {
                Check(Desktop.Busy, "Close question holds command gate");
                Steps.Add(question.Primary);
                return Task.FromResult(answer(question));
            }, token);
        }
    }

    internal static async Task RunAsync()
    {
        const LinuxQuitAnswer yes = LinuxQuitAnswer.Primary, both = LinuxQuitAnswer.Secondary, cancel = LinuxQuitAnswer.Cancel;
        var empty = new Fixture();
        await empty.Desktop.RunAsync(async () =>
        {
            Check(!await empty.Close(_ => yes) && empty.Steps.Count == 0, "Busy command prevents close");
        });
        Check(await empty.Close(_ => cancel) && empty.Steps.SequenceEqual(["flush"]) &&
            !await empty.Desktop.RunAsync(() => Task.CompletedTask), "Idle close commits once");

        var all = new Fixture { Game = Owned(Client) };
        all.Host("Alpha", HostedPhase.Starting);
        all.Host("Bravo", HostedPhase.Running);
        all.Host("Charlie", HostedPhase.Stopping);
        all.Host("Failed", HostedPhase.Failed);
        all.Host("Stopped", HostedPhase.Stopped);
        Check(await all.Close(question =>
        {
            if (question.Secondary == "Close Both") return both;
            Check(question.Title == "3 servers are still running", "All active phases counted");
            all.Host("Alpha", HostedPhase.Running, since: 1);
            return yes;
        }) && all.Steps.SequenceEqual(["Close Launcher Only", "Stop servers and close", "flush", "game",
                "stop Alpha", "stop Bravo", "stop Charlie"]), "All questions and saving precede stops");

        var leave = new Fixture { Game = Owned(Client) };
        leave.Host("Practice", HostedPhase.Running);
        Check(!await leave.Close(q => q.Secondary is null ? cancel : both) && leave.Game.Running && leave.Servers.Count == 1,
            "Cancel hosting leaves the game open");
        Check(await leave.Close(_ => yes) && leave.Game.Running && leave.Servers.IsEmpty, "Close only launcher and hosting");

        var external = new Fixture { Game = new(Client.CreatedAt, [Client], null) };
        Check(!await external.Close(q => q.Secondary is null ? both : yes) && external.Game.Running,
            "An independently opened client cannot be stopped");
        var stale = new Fixture { Game = Owned(Client) };
        int questions = 0;
        Check(!await stale.Close(_ =>
        {
            if (++questions > 1) return cancel;
            stale.Game = Owned(Client with { CreatedAt = Client.CreatedAt.AddSeconds(1) });
            return both;
        }) && questions == 2 && !stale.Steps.Contains("game"), "PID reuse needs fresh consent");

        var replaced = new Fixture();
        replaced.Host("Practice", HostedPhase.Running);
        questions = 0;
        Check(!await replaced.Close(q =>
        {
            Check(q.Title.Contains("Practice", StringComparison.Ordinal), "Single server named");
            if (++questions > 1) return cancel;
            replaced.Host("Practice", HostedPhase.Running, since: 12);
            return yes;
        }) && questions == 2 && replaced.Servers.Count == 1, "Restarted server needs fresh consent");

        var draft = new Fixture { Game = Owned(Client), Unsaved = true };
        Check(!await draft.Close(q => q.Secondary is null ? cancel : both) && draft.Game.Running && draft.Unsaved,
            "Cancel discard retains draft and client");
        Check(await draft.Close(_ => yes) && draft.Game.Running, "Explicitly discard only on accepted close");
        var save = new Fixture { Game = Owned(Client), FailSave = true };
        try { await save.Close(_ => both); throw new InvalidOperationException("Failed save allowed close"); }
        catch (IOException) { }
        Check(!save.Desktop.Busy && save.Game.Running, "Save failure releases gate without stopping");
        save.FailSave = false;
        save.FailQuit = true;
        save.Host("Practice", HostedPhase.Running);
        Check(!await save.Close(q => q.Secondary is null ? yes : both) && save.Servers.Count == 1,
            "A failed client stop leaves hosting intact");

        var activation = new Fixture { Game = Owned(Client) };
        Check(!await activation.Close(_ => { activation.Desktop.Receive(null); return both; }) && activation.Game.Running,
            "Activation interrupts a question");
        activation.Saving = () => activation.Desktop.Receive(null);
        Check(!await activation.Close(_ => both) && activation.Game.Running, "Activation interrupts final save");
        var late = new Fixture();
        late.Host("Alpha", HostedPhase.Starting);
        late.Host("Bravo", HostedPhase.Running);
        late.Stopping = () => late.Desktop.Receive(null);
        Check(!await late.Close(_ => yes) && late.Servers.ContainsKey("Bravo") &&
            await late.Desktop.RunAsync(() => Task.CompletedTask), "Activation between stops keeps launcher usable");

        using var cancelClose = new CancellationTokenSource();
        var interrupted = new Fixture { Game = Owned(Client) };
        try
        {
            await interrupted.Close(_ => { cancelClose.Cancel(); return both; }, cancelClose.Token);
            throw new InvalidOperationException("Expected cancellation");
        }
        catch (OperationCanceledException) when (cancelClose.IsCancellationRequested) { }
        Check(interrupted.Game.Running && !interrupted.Desktop.Busy, "Cancellation releases the gate");
        Console.WriteLine("PASS: Linux launcher close decisions, cancellation and process changes");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException($"Linux close failed for {scenario}");
    }
}
