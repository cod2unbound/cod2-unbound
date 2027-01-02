using System.Collections.Immutable;
using System.Globalization;
using System.Text;
using System.Text.Json;

namespace CoD2Unbound.Core;

// The campaign takes two display values. It never executes a multiplayer config.
public readonly record struct CampaignTiming(int FrameLimit, bool Sync)
{
    public static async ValueTask<CampaignTiming> ReadAsync(GameSettings settings, Func<ValueTask<ConfigProfile?>> read)
    {
        ConfigProfile? profile;
        try { profile = await read().ConfigureAwait(false); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { profile = null; }
        List<(string Name, string Value)> values;
        try { values = settings.Dvars(); }
        catch (LaunchPlanException) { values = []; }

        static int? Number(string? text, int limit) =>
            int.TryParse(text, NumberStyles.AllowLeadingSign, CultureInfo.InvariantCulture, out int n) &&
            n >= 0 && n <= limit ? n : null;
        string? Value(string name) => values.FindLast(p => p.Name.Equals(name, StringComparison.OrdinalIgnoreCase)).Value;
        int cap = Number(profile?.RequestedFrameLimit, 1000) ?? Number(Value("com_maxfps"), 1000) ??
            (int)Math.Clamp(settings.Fps, 0, 1000);
        int sync = Number(profile?.RequestedSwapInterval, 1) ?? Number(Value("r_swapInterval"), 1) ?? (settings.Vsync ? 1 : 0);
        return new(cap, sync == 1);
    }
}

public sealed record CampaignMission(string Title, string Chapter, bool Unlocked, int Rank);
public enum CampaignAction { Resume, New, Select }
public readonly record struct CampaignChoice(CampaignAction Action, int Mission, int Difficulty)
{
    public static CampaignChoice Resume => new(CampaignAction.Resume, -1, -1);
    public static CampaignChoice New(int skill) => new(CampaignAction.New, -1, skill);
    public static CampaignChoice Select(int index, int skill) => new(CampaignAction.Select, index, skill);
}

public sealed record CampaignProgress(ImmutableArray<CampaignMission> Missions, int? Resume,
    int Skill, long Saved, bool Checkpoint, long? Revision)
{
    public static ImmutableArray<string> Difficulties { get; } = ["Recruit", "Regular", "Hardened", "Veteran"];
    public static ImmutableArray<string> Descriptions { get; } = ["For your first campaign.", "For a steady challenge.",
        "For experienced players.", "The toughest fights."];

    public bool RequiresWarning(CampaignChoice choice) => choice.Action != CampaignAction.Resume && Checkpoint;

    public string[]? Arguments(CampaignChoice choice)
    {
        if (choice.Action == CampaignAction.Resume)
            return Resume is null ? null : ["--campaign", "continue"];
        if (choice.Difficulty is < 0 or > 3) return null;
        string skill = choice.Difficulty.ToString(CultureInfo.InvariantCulture);
        string[] confirmation = [];
        if (RequiresWarning(choice))
        {
            if (Revision is not long stamp) return null;
            confirmation = ["--replace", stamp.ToString(CultureInfo.InvariantCulture)];
        }
        return choice.Action switch
        {
            CampaignAction.New => ["--campaign", "new", "--skill", skill, .. confirmation],
            CampaignAction.Select when choice.Mission >= 0 && choice.Mission < Missions.Length &&
                Missions[choice.Mission].Unlocked => ["--campaign", "select", "--mission",
                    choice.Mission.ToString(CultureInfo.InvariantCulture), "--skill", skill, .. confirmation],
            _ => null
        };
    }
}

public sealed record CampaignAccess(string State, CampaignProgress? Progress = null)
{
    public const string Switch = "COD2_UNBOUND_CAMPAIGN";
    public static bool Enabled(string? setting) => setting == "1";
    public static CampaignAccess Unavailable { get; } = new("unavailable");

    public string? SaveProblem => State switch
    {
        "damaged" => "We couldn’t read your last checkpoint.",
        "version" => "Your last checkpoint uses a different save format.",
        "content" => "Your last checkpoint was made with different game files.",
        _ => null
    };

    public static string? PlayProblem(int exitCode) => exitCode switch
    {
        0 => null,
        27 => "Your checkpoint changed. Open single-player again to review it.",
        28 => "Single-player is already running.",
        _ => "Single-player stopped. Check your game files and try again."
    };

    public static CampaignAccess Read(ReadOnlyMemory<byte> data)
    {
        if (data.Length > 65536) return Unavailable;
        try
        {
            using var json = JsonDocument.Parse(data);
            var root = json.RootElement;
            if (root.GetProperty("version").GetInt32() != 1) return Unavailable;
            string? state = root.GetProperty("state").GetString();
            if (state is "missing" or "damaged" or "version" or "content") return new(state);
            if (state != "ready") return Unavailable;
            var rows = root.GetProperty("missions");
            if (rows.GetArrayLength() != 27) return Unavailable;
            var missions = ImmutableArray.CreateBuilder<CampaignMission>(27);
            foreach (var row in rows.EnumerateArray())
            {
                var title = row.GetProperty("title").GetString();
                var chapter = row.GetProperty("chapter").GetString();
                int rank = row.GetProperty("rank").GetInt32();
                if (string.IsNullOrEmpty(title) || string.IsNullOrEmpty(chapter) || rank is < 0 or > 4 ||
                    Encoding.UTF8.GetByteCount(title) > 512 || Encoding.UTF8.GetByteCount(chapter) > 512)
                    return Unavailable;
                missions.Add(new(title, chapter, row.GetProperty("unlocked").GetBoolean(), rank));
            }
            int? resume = root.TryGetProperty("resume", out var value) && value.ValueKind != JsonValueKind.Null
                ? value.GetInt32() : null;
            int skill = root.GetProperty("skill").GetInt32();
            long saved = root.GetProperty("saved").GetInt64();
            bool checkpoint = root.GetProperty("checkpoint").GetBoolean();
            long? revision = root.TryGetProperty("revision", out var stamp) && stamp.ValueKind != JsonValueKind.Null
                ? stamp.GetInt64() : null;
            if (!missions[0].Unlocked || skill is < 0 or > 3 || saved is < 0 or > 253402300799 ||
                resume is < 0 or > 27 || (checkpoint && resume is null) || checkpoint != revision.HasValue ||
                revision is long time && (time < 0 || time / 1_000_000_000 != saved)) return Unavailable;
            return new("ready", new(missions.MoveToImmutable(), resume, skill, saved, checkpoint, revision));
        }
        catch (Exception error) when (error is JsonException or KeyNotFoundException or InvalidOperationException or FormatException)
        { return Unavailable; }
    }
}

public enum CampaignPage { Home, Missions, Difficulty, Warning }

/// Both desktops use the installed order. Only the button number goes back to the controller.
public sealed class CampaignMenu(CampaignProgress progress)
{
    public const string NewGameLabel = "New Game";
    public const string MissionSelectLabel = "Mission Select";
    public CampaignPage Page { get; private set; }
    public int? Mission { get; private set; }
    public int Difficulty { get; private set; } = progress.Skill;
    public CampaignChoice Choice => Mission is int index ? CampaignChoice.Select(index, Difficulty) : CampaignChoice.New(Difficulty);
    public bool Returning => progress.Resume.HasValue;
    public bool CanSelect => Returning || progress.Missions.Skip(1).Any(m => m.Unlocked);
    public string Title => Page switch
    {
        CampaignPage.Missions => "Choose a mission",
        CampaignPage.Difficulty => "Choose a difficulty",
        CampaignPage.Warning => Mission is null ? "Start a new game?" : "Start this mission again?",
        _ => Returning ? "Continue your campaign" : NewGameLabel
    };
    public string Message => Page switch
    {
        CampaignPage.Missions => "Finish missions to unlock the next chapter.",
        CampaignPage.Difficulty => "Your choice applies to this campaign.",
        CampaignPage.Warning => "Starting over replaces your last checkpoint. The missions you’ve unlocked stay available.",
        _ => Returning ? "Resume your campaign on this computer." :
            "Start with the Soviet campaign. The game saves your progress at checkpoints."
    };
    public string Summary
    {
        get
        {
            var skills = CampaignProgress.Difficulties;
            if (Page == CampaignPage.Warning)
                return progress.Missions[Mission ?? 0].Title + "\n" + (Difficulty == progress.Skill ? skills[Difficulty]
                    : $"Change from {skills[progress.Skill]} to {skills[Difficulty]}");
            if (progress.Resume is not int index)
                return progress.Missions[0].Title + "\n" + progress.Missions[0].Chapter + " · First mission";
            var title = index == progress.Missions.Length ? "Credits\n"
                : progress.Missions[index].Title + "\n" + progress.Missions[index].Chapter + " · ";
            return title + skills[progress.Skill] + " · " +
                DateTimeOffset.FromUnixTimeSeconds(progress.Saved).ToLocalTime().ToString("g", CultureInfo.CurrentCulture);
        }
    }
    public void NewGame() { Mission = null; Page = CampaignPage.Difficulty; }
    public void Select()
    {
        Mission = progress.Resume is int index && index < progress.Missions.Length && progress.Missions[index].Unlocked ? index : 0;
        Page = CampaignPage.Missions;
    }
    public void Pick(int index)
    {
        if (Page == CampaignPage.Missions && index >= 0 && index < progress.Missions.Length && progress.Missions[index].Unlocked)
            Mission = index;
        if (Page == CampaignPage.Difficulty && index is >= 0 and < 4) Difficulty = index;
    }
    public void ChooseDifficulty() => Page = CampaignPage.Difficulty;
    public bool Start()
    {
        if (Page == CampaignPage.Warning) return true;
        if (Page != CampaignPage.Difficulty) return false;
        if (!progress.RequiresWarning(Choice)) return true;
        Page = CampaignPage.Warning;
        return false;
    }
    public void Back() => Page = Page switch
    {
        CampaignPage.Warning => CampaignPage.Difficulty,
        CampaignPage.Difficulty when Mission.HasValue => CampaignPage.Missions,
        _ => CampaignPage.Home
    };
}
