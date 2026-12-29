using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal enum LinuxConnectionStep
{
    ConfirmJoin, LookUp, PunkBuster, AddKey, ConfirmVersion, Password, Ready, Blocked, Cancelled, Used
}

internal enum LinuxPasswordChoice { Unchanged, Remember, Forget }

internal sealed record LinuxConnectionContext(GameEdition Normal, IReadOnlySet<GameEdition> Installed, bool HasStoredKey,
    bool AlwaysUseServerVersion = false, GameProcessIdentity? Running = null, GameEdition? RunningEdition = null,
    bool TemporaryLoadout = false, bool HasSavedPassword = false);

internal sealed record LinuxConnectionPlan(LaunchLink Link, GameEdition Edition, UsageJoin Source,
    GameProcessIdentity? Running, GameServer? Observation, bool RememberVersion, LinuxPasswordChoice PasswordChoice,
    string? Warning)
{
    public override string ToString() => $"Connection reviewed for {Edition}";
}

/// <summary>One attempt at one address. Only the presentation host can request a lookup,
/// show a prompt, update a preference or hand the result to the game.</summary>
internal sealed class LinuxConnectionReview
{
    internal const string SwitchVersionWarning = "switch-version";
    private readonly ServerAdmission admission = new();
    private readonly GameEdition? requested;
    private readonly UsageJoin source;
    private LinuxConnectionContext context = null!;
    private LaunchLink? link;
    private bool rememberVersion;
    private LinuxPasswordChoice passwordChoice;

    internal LinuxConnectionStep Step { get; private set; } = LinuxConnectionStep.ConfirmJoin;
    internal string Address { get; }
    internal string Name => Observation is null ? Address : QuakeColors.Plain(Observation.Name);
    internal GameServer? Observation { get; private set; }
    internal GameEdition? Edition { get; private set; }
    internal string? Problem { get; private set; }

    internal LinuxConnectionReview(ServerLink opened) : this(opened.Target, UsageJoin.Link, opened.Edition) { }

    internal LinuxConnectionReview(ServerAddress target, UsageJoin source, GameEdition? requested = null)
    {
        Address = LaunchLink.CanonicalAddress(target.Address);
        link = LaunchLink.Direct(Address, target.Password ?? "");
        this.source = requested is null ? source : UsageJoin.Link;
        this.requested = requested;
    }

    // Opening a link alone must never initiate a join. An unanswered Connect
    // dialog lookup counts as a completed lookup, not as a reason to ask twice.
    internal void Confirm(LinuxConnectionContext context, GameServer? known = null, bool alreadyLookedUp = false)
    {
        Require(LinuxConnectionStep.ConfirmJoin);
        this.context = context;
        Step = LinuxConnectionStep.LookUp;
        if (known is null && !alreadyLookedUp)
            return;
        if (known is not null && (!known.HasReply || known.Fields.IsEmpty) && !alreadyLookedUp)
            return;
        LookUpFinished(known);
    }

    internal void LookUpFinished(GameServer? answer)
    {
        Require(LinuxConnectionStep.LookUp);
        // A late answer from a previous address cannot finish this request.
        if (answer is not null && ServerBrowser.TryAddress(answer.Address) != Address)
            return;
        Observation = answer is { HasReply: true, Fields.IsEmpty: false } ? answer : null;
        admission.LookUpFinished(Address, cancelled: false);
        AskBeforeJoin(tryAnyway: false);
    }

    internal void TryAnyway()
    {
        Require(LinuxConnectionStep.PunkBuster);
        AskBeforeJoin(tryAnyway: true);
    }

    internal void KeyUpdated(bool hasStoredKey)
    {
        Require(LinuxConnectionStep.AddKey);
        context = context with { HasStoredKey = hasStoredKey };
        AskBeforeJoin(tryAnyway: true);
    }

    private void AskBeforeJoin(bool tryAnyway)
    {
        switch (ServerAdmission.Asks(Observation, context.HasStoredKey, tryAnyway))
        {
            case JoinQuestion.PunkBuster:
                Step = LinuxConnectionStep.PunkBuster;
                return;
            case JoinQuestion.CdKey:
                if (context.Running is not null)
                    Block("Joining a server needs your CD key. Close the game, then join again to add it.");
                else
                    Step = LinuxConnectionStep.AddKey;
                return;
        }
        EvaluateEdition();
    }

    private void EvaluateEdition()
    {
        var runningEdition = context.Running is null ? null : context.RunningEdition;
        var decision = admission.Evaluate(link!, Observation, runningEdition ?? context.Normal,
            context.Installed, context.AlwaysUseServerVersion, requested);
        Edition = decision.Edition;
        if (decision.Problem is { } problem)
            Block(problem);
        else if (context.Running is not null && runningEdition != Edition)
            Block("Close the game before switching versions.");
        else if (context.Running is not null && context.TemporaryLoadout)
            Block("Close the game to remove the temporary server settings before joining another server.");
        else if (decision.Action == ServerAdmissionAction.ConfirmVersion)
            Step = LinuxConnectionStep.ConfirmVersion;
        else if (decision.Action == ServerAdmissionAction.Launch)
            Step = Observation?.PasswordRequired != false && (link!.Password.Length == 0 || source == UsageJoin.Link)
                && (Observation is not null || context.HasSavedPassword)
                ? LinuxConnectionStep.Password : LinuxConnectionStep.Ready;
        else
            Step = LinuxConnectionStep.LookUp;
    }

    // ServerAdmission chooses the client. A CoD2x client can join an Original host,
    // so compare the refreshed host with the one the player chose.
    internal bool ConfirmsHost(LinuxHostedView shown, LinuxHostedView latest) =>
        Step == LinuxConnectionStep.Ready && shown.CanJoin && latest.CanJoin &&
        latest.Observation > shown.Observation && ReferenceEquals(latest.Run, shown.Run) &&
        latest.Id == shown.Id && latest.Engine == shown.Engine &&
        latest.Address == shown.Address && shown.Address == Address;

    internal void ConfirmVersion(bool remember)
    {
        Require(LinuxConnectionStep.ConfirmVersion);
        rememberVersion = remember;
        admission.AcceptVersion(Address, Edition!.Value);
        EvaluateEdition();
    }

    internal void SubmitPassword(string password, bool remember)
    {
        Require(LinuxConnectionStep.Password);
        Problem = password.Length switch
        {
            0 => "Enter the server password.",
            > 127 => "The server password can contain up to 127 characters.",
            _ => ServerAddress.PasswordProblem(password)
        };
        if (Problem is not null)
            return;
        link = LaunchLink.Direct(Address, password);
        passwordChoice = remember ? LinuxPasswordChoice.Remember :
            context.HasSavedPassword ? LinuxPasswordChoice.Forget : LinuxPasswordChoice.Unchanged;
        Step = LinuxConnectionStep.Ready;
    }

    internal LinuxConnectionPlan Take()
    {
        Require(LinuxConnectionStep.Ready);
        string? warning = Observation is not null && ServerFacts.From(Observation).Occupancy == ServerOccupancy.Full
            ? "This server is full. The game will still try to connect." : null;
        var plan = new LinuxConnectionPlan(link!, Edition!.Value, source, context.Running, Observation,
            rememberVersion, passwordChoice, warning);
        link = null;
        Step = LinuxConnectionStep.Used;
        return plan;
    }

    internal void Cancel()
    {
        if (Step == LinuxConnectionStep.Used)
            return;
        link = null;
        Step = LinuxConnectionStep.Cancelled;
    }

    private void Block(string message)
    {
        link = null;
        Problem = message;
        Step = LinuxConnectionStep.Blocked;
    }

    private void Require(LinuxConnectionStep expected)
    {
        if (Step != expected)
            throw new InvalidOperationException("This connection question is no longer active.");
    }
}
