using System.Text;
using System.Text.Json;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void CampaignCases(JsonElement cases)
    {
        Check("Single-player takes the active display timing and falls back to the launcher", () =>
        {
            var settings = new GameSettings { Fps = 120, Advanced = "com_maxfps 90" };
            CampaignTiming Read(string cap, string sync) => CampaignTiming.ReadAsync(settings,
                () => ValueTask.FromResult<ConfigProfile?>(new ConfigProfile("Main", "Main", true)
                    { RequestedFrameLimit = cap, RequestedSwapInterval = sync })).AsTask().GetAwaiter().GetResult();
            Equal(new CampaignTiming(0, true), Read("0", "1"));
            Equal(new CampaignTiming(72, false), Read("72", "0"));
            Equal(new CampaignTiming(90, false), Read("1001", "-1"));
            Equal(new CampaignTiming(90, false), CampaignTiming.ReadAsync(settings,
                () => throw new IOException()).AsTask().GetAwaiter().GetResult());
        });
        Check("Single-player is private and opt-in", () =>
        {
            Equal(false, CampaignAccess.Enabled(null));
            Equal(true, CampaignAccess.PlayProblem(0) is null);
            Equal("Your checkpoint changed. Open single-player again to review it.", CampaignAccess.PlayProblem(27));
            Equal("Single-player is already running.", CampaignAccess.PlayProblem(28));
            Equal(true, CampaignAccess.Unavailable.SaveProblem is null);
            foreach (var state in new[] { "damaged", "version", "content" })
                Equal(true, CampaignAccess.Read(Encoding.UTF8.GetBytes($$"""{"version":1,"state":"{{state}}"}""")).SaveProblem is not null);
            Equal(false, CampaignAccess.Enabled("true"));
            Equal(true, CampaignAccess.Enabled("1"));
            Equal("unavailable", CampaignAccess.Read("{"u8.ToArray()).State);
            Equal("unavailable", CampaignAccess.Read(new byte[65537]).State);
        });
        Check("A folder request needs an empty path or a missing reply from the controller", () =>
        {
            var temp = Directory.CreateTempSubdirectory("campaign-access-");
            try
            {
                string root = temp.FullName;
                string State(string data) => new CampaignProcess(root, data, root)
                    .ReadAsync().GetAwaiter().GetResult().State;
                Equal("missing", State(""));
                // No controller is installed here. The launcher cannot tell
                // whether the selected folder is missing or inaccessible.
                Equal("unavailable", State(Path.Join(root, "game")));
                Directory.CreateDirectory(Path.Join(root, "game", "main"));
                Equal("unavailable", State(Path.Join(root, "game")));
            }
            finally { temp.Delete(recursive: true); }
        });
        int index = 0;
        foreach (var row in cases.EnumerateArray())
        {
            Check($"Campaign choice matches Mac {++index}", () =>
            {
                var access = CampaignAccess.Read(Encoding.UTF8.GetBytes(row.GetProperty("input").GetRawText()));
                Equal(row.GetProperty("state").GetString(), access.State);
                if (access.Progress is not { } progress) return;
                Equal(27, progress.Missions.Length);
                Equal(false, progress.RequiresWarning(CampaignChoice.Resume));
                Equal(row.GetProperty("warning").GetBoolean(), progress.RequiresWarning(CampaignChoice.New(0)));
                Equal(row.GetProperty("warning").GetBoolean(), progress.RequiresWarning(CampaignChoice.Select(0, 3)));
                Equal(true, progress.Arguments(CampaignChoice.Select(-1, 0)) is null);
                Equal(true, progress.Arguments(CampaignChoice.Select(26, 0)) is null);
                Equal(true, progress.Arguments(CampaignChoice.New(4)) is null);
                foreach (var (name, action) in new[] { ("resume", CampaignChoice.Resume), ("new", CampaignChoice.New(0)),
                    ("select", CampaignChoice.Select(0, 3)) })
                {
                    if (row.TryGetProperty(name, out var args))
                        Sequence(args.EnumerateArray().Select(value => value.GetString()!), progress.Arguments(action)!);
                    else
                        Equal(true, progress.Arguments(action) is null);
                }
                var menu = new CampaignMenu(progress);
                Equal(row.GetProperty("homeTitle").GetString(), menu.Title);
                Equal(row.GetProperty("newGameLabel").GetString(), CampaignMenu.NewGameLabel);
                Equal(row.GetProperty("missionSelectLabel").GetString(), CampaignMenu.MissionSelectLabel);
                Equal(CampaignPage.Home, menu.Page);
                menu.Select();
                menu.Pick(1);
                Equal(0, menu.Mission);
                menu.ChooseDifficulty();
                menu.Pick(3);
                Equal(3, menu.Difficulty);
                Equal(!progress.Checkpoint, menu.Start());
                if (progress.Checkpoint)
                {
                    Equal(CampaignPage.Warning, menu.Page);
                    menu.Back();
                    Equal(CampaignPage.Difficulty, menu.Page);
                    Equal(false, menu.Start());
                    Equal(true, menu.Start());
                }
                Sequence(progress.Arguments(CampaignChoice.Select(0, 3))!, progress.Arguments(menu.Choice)!);
                menu.NewGame();
                Equal(CampaignChoice.New(3), menu.Choice);
                menu.Back();
                Equal(CampaignPage.Home, menu.Page);
            });
        }
    }
}
