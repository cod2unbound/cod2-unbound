using System.Collections.Immutable;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class ConnectionReviewCases
{
    private const string Address = "127.0.0.1:28960";
    private static readonly LinuxConnectionContext Context = new(GameEdition.Original,
        ImmutableHashSet.Create(GameEdition.Original, GameEdition.Cod2x), HasStoredKey: true);
    private static readonly GameServer Stock = new(Address,
        ImmutableDictionary<string, string>.Empty.Add("protocol", "118").Add("sv_hostname", "^2Fixture"), 35, []);
    private static readonly GameServer Extended = Stock with { Fields = Stock.Fields.SetItem("protocol", "120") };

    internal static void Run()
    {
        var link = ServerLink.Parse("cod2://127.0.0.1")!;
        var review = new LinuxConnectionReview(link);
        Check(review.Step == LinuxConnectionStep.ConfirmJoin, "An external link waits for consent");
        Refused(() => review.Take());
        review.Confirm(Context);
        review.LookUpFinished(Stock with { Address = "127.0.0.1:28961" });
        Check(review.Step == LinuxConnectionStep.LookUp && review.Observation is null, "Ignore a stale reply");
        review.LookUpFinished(Extended);
        Check(review.Step == LinuxConnectionStep.ConfirmVersion && review.Edition == GameEdition.Cod2x,
            "The observed edition takes precedence over the link");
        review.Cancel();
        Refused(() => review.ConfirmVersion(true));
        Refused(() => review.Take());

        var restricted = Extended with
        {
            Fields = Extended.Fields.Add("sv_punkbuster", "12962305").Add("pswrd", "1")
                .Add("clients", "8").Add("sv_maxclients", "8")
        };
        review = Start(restricted, Context with { HasStoredKey = false, HasSavedPassword = true });
        Check(review.Step == LinuxConnectionStep.PunkBuster && review.Name == "Fixture", "PunkBuster precedes setup");
        Refused(() => review.KeyUpdated(true));
        review.TryAnyway();
        review.KeyUpdated(false);
        Check(review.Step == LinuxConnectionStep.AddKey, "Declining setup never proceeds");
        review.KeyUpdated(true);
        Check(review.Step == LinuxConnectionStep.ConfirmVersion, "Confirm version before password");
        review.ConfirmVersion(remember: true);
        foreach (string invalid in new[] { "", "bad;input", new string('x', 128) })
        {
            review.SubmitPassword(invalid, remember: true);
            Check(review.Step == LinuxConnectionStep.Password && review.Problem is not null, "Password validation");
            Refused(() => review.Take());
        }
        review.SubmitPassword("fixture only", remember: false);
        Check(review.Step == LinuxConnectionStep.Ready && review.Problem is null, "Password accepted");
        var result = review.Take();
        Check(result is { Edition: GameEdition.Cod2x, RememberVersion: true, PasswordChoice: LinuxPasswordChoice.Forget,
            Link.Address: Address, Link.Password: "fixture only", Warning: not null } &&
            !result.ToString().Contains("fixture", StringComparison.Ordinal), "Full server warning and one-use choices");
        Refused(() => review.Take());

        review = new LinuxConnectionReview(ServerLink.Parse("cod2x://connect+127.0.0.1+password+fixture")!);
        review.Confirm(Context with { AlwaysUseServerVersion = true }, restricted);
        review.TryAnyway();
        Check(review.Step == LinuxConnectionStep.Password, "Link password needs confirmation");
        review.SubmitPassword("changed", remember: true);
        Check(review.Take() is { Link.Password: "changed", PasswordChoice: LinuxPasswordChoice.Remember,
            Source: UsageJoin.Link, RememberVersion: false }, "Use the answer from this prompt");
        review = new LinuxConnectionReview(new ServerAddress(Address, "typed"), UsageJoin.TypedAddress);
        review.Confirm(Context, Stock with { Fields = Stock.Fields.Add("pswrd", "1") });
        Check(review.Take() is { Link.Password: "typed", PasswordChoice: LinuxPasswordChoice.Unchanged },
            "Typed password needs no second prompt");

        review = Start(null, Context with { HasSavedPassword = true });
        Check(review.Step == LinuxConnectionStep.Password, "Unanswered server with a saved password");
        review = Start(null, Context);
        Check(review.Take().Edition == GameEdition.Original, "An unanswered server can still be tried");
        review = new LinuxConnectionReview(ServerLink.Parse("cod2x://127.0.0.1")!);
        review.Confirm(Context, alreadyLookedUp: true);
        Check(review.Step == LinuxConnectionStep.ConfirmVersion, "Honor the requested edition without an answer");
        review.ConfirmVersion(remember: false);
        Check(review.Take() is { Edition: GameEdition.Cod2x, RememberVersion: false }, "One match only");
        Check(Start(Stock, Context with { Normal = GameEdition.Cod2x }).Take().Edition == GameEdition.Cod2x,
            "CoD2x also joins Original servers");
        Check(Start(Extended, Context with { Installed = ImmutableHashSet.Create(GameEdition.Original) }) is
            { Step: LinuxConnectionStep.Blocked, Problem: not null }, "Missing required edition");
        var running = Context with { Running = new GameProcessIdentity(1, DateTimeOffset.UnixEpoch),
            RunningEdition = GameEdition.Original };
        Check(Start(Stock, running).Take().Running == running.Running, "An existing client receives the handoff");
        Check(Start(Extended, running).Step == LinuxConnectionStep.Blocked &&
            Start(Stock, running with { HasStoredKey = false }).Step == LinuxConnectionStep.Blocked &&
            Start(Stock, running with { TemporaryLoadout = true }).Step == LinuxConnectionStep.Blocked &&
            Start(Stock, running with { RunningEdition = null }).Step == LinuxConnectionStep.Blocked,
            "Existing game restrictions");
        CheckHostedJoin(running);
        Console.WriteLine("PASS: Linux connection review, explicit consent, edition selection, hosted joins and server prompts");
    }

    private static void CheckHostedJoin(LinuxConnectionContext running)
    {
        var board = new LinuxHostedDashboard();
        var host = new HostedServer("one", "Practice", GameEdition.Original, HostedReach.Network, 2, "", "",
            HostedRules.Public, "sd", false, "", ["mp_toujane"], 28960);
        var started = new HostedRunState(HostedPhase.Starting);
        var state = new HostedRunState(HostedPhase.Running, new HostedStatus("mp_toujane", "sd", 2, [], null),
            DateTimeOffset.UnixEpoch);
        LinuxHostedView Poll(HostedRunState next)
        {
            Check(board.Observe(board.BeginPoll(), ImmutableDictionary<string, HostedRunState>.Empty.Add(host.Id, next)),
                "Complete the host poll");
            return board.View(host);
        }
        board.Started(host, started);
        var shown = Poll(state);
        var latest = Poll(state);
        LinuxConnectionReview Review(LinuxConnectionContext context)
        {
            var review = new LinuxConnectionReview(new ServerAddress(shown.Address, null), UsageJoin.List, shown.Engine);
            review.Confirm(context, Stock, alreadyLookedUp: true);
            return review;
        }
        Check(Review(Context).ConfirmsHost(shown, latest), "Original joins the same Original host");
        foreach (var context in new[] { Context with { Normal = GameEdition.Cod2x },
            running with { RunningEdition = GameEdition.Cod2x } })
        {
            var review = Review(context);
            Check(review.ConfirmsHost(shown, latest), "CoD2x joins a local Original host");
            var plan = review.Take();
            Check(plan.Edition == GameEdition.Cod2x && plan.Running == context.Running,
                "Preserve the selected or running CoD2x client");
        }
        var pending = Review(Context);
        Check(!pending.ConfirmsHost(shown, shown) &&
            !pending.ConfirmsHost(shown, latest with { Engine = GameEdition.Cod2x }) &&
            !pending.ConfirmsHost(shown, latest with { Address = "127.0.0.1:28961" }) &&
            !pending.ConfirmsHost(shown, Poll(state with { Status = null })),
            "Reject a missing poll, changed edition or address, or lost status");
        board.Started(host, started);
        var replacement = Poll(state);
        Check(replacement.CanJoin && !pending.ConfirmsHost(shown, replacement),
            "A restarted host with the same profile and address needs a fresh review");
    }

    private static LinuxConnectionReview Start(GameServer? server, LinuxConnectionContext context)
    {
        var review = new LinuxConnectionReview(new ServerAddress(Address, null), UsageJoin.List);
        review.Confirm(context, server, alreadyLookedUp: true);
        return review;
    }

    private static void Refused(Action action)
    {
        try { action(); }
        catch (InvalidOperationException) { return; }
        throw new InvalidOperationException("The connection review allowed an out-of-order action.");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success)
            throw new InvalidOperationException($"Linux connection review failed: {scenario}");
    }
}
