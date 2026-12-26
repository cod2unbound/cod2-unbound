using System.Collections.Immutable;
using System.Text;
using System.Text.Json;
using CoD2Unbound.Core;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    /// <summary>The match seen from above: the made-up one of tests/launcher/recording_map_fixture.py.</summary>
    private static void RecordingMapCases(JsonElement expected)
    {
        static RecordingAnswer Above(string name) => new(RecordingSample("made-up-map" + name), 0);
        static RecordingAnswer Text(string? text) => new(Encoding.UTF8.GetBytes(text!), 0);
        static string Numbers(params IEnumerable<object> values) => string.Join(' ', values);
        static string At(MapPoint point) => $"{point.X} {point.Y} {point.Z}";
        static string Way(IEnumerable<ImmutableArray<Trailed>> pieces) => string.Join(" / ", pieces.Select(piece => string.Join(", ", piece.Select(place => $"{At(place.At)} {place.Ago}"))));
        static string Lower<T>(T value) where T : struct, Enum => char.ToLowerInvariant(value.ToString()[0]) + value.ToString()[1..];
        static string?[] Texts(JsonElement list) => [.. list.EnumerateArray().Select(value => value.ValueKind == JsonValueKind.Null ? null : value.ToString())];

        var facts = RecordingReading.From(Above(".json")).Facts!;
        var places = RecordingPlaces.Read(Above(".places.json"), facts.Parts)!.Value;
        var plan = MapPlan.From(Above(".plan.json"))!;
        var names = facts.Players.ToDictionary(player => player.Id, player => RecordingText.Runs(player.Name).IsEmpty ? "Player" : RecordingText.Clean(player.Name));
        var parts = expected.GetProperty("parts").EnumerateArray().ToArray();

        Check("where everyone was at a moment matches the Mac", () =>
        {
            Equal(parts.Length, places.Length);
            foreach (var (want, part) in parts.Zip(places))
            {
                var moment = new RecordingMoment(part);
                var words = new RecordingMapWords(moment, names);
                Sequence(want.GetProperty("everyone").EnumerateArray().Select(player => player.GetInt32()), moment.Everyone);
                Equal(want.OptionalString("recorder"), words.Recorder);
                Sequence(want.Strings("foot"), [words.Foot(narrow: false), words.Foot(narrow: true)]);
                PlaceSide[] sides = [PlaceSide.Allies, PlaceSide.Axis, PlaceSide.None];
                foreach (var (share, side) in want.GetProperty("shares").EnumerateArray().Zip(sides))
                {
                    var mine = moment.Share(side);
                    Sequence(Texts(share), [mine.Seen.ToString(), mine.All.ToString(), mine.Percent?.ToString(), RecordingMapWords.ShareWord(mine)]);
                }
                foreach (var row in want.GetProperty("moments").EnumerateArray())
                {
                    long time = row.Int("time");
                    int round = moment.RoundAt(time);
                    Equal((row.Int("round"), row.String("spoken")), (round, RecordingMapWords.SpokenMoment(moment, time, round < 0 ? null : round + 1)));
                    Sequence(row.GetProperty("players").EnumerateArray().SelectMany(player => player.EnumerateArray()).Select(text => text.GetString()!), moment.Players(time).SelectMany(mark =>
                    {
                        bool up = mark.At is { } at && plan.IsUpstairs(at);
                        return new[]
                        {
                            Numbers(mark.Player, Lower(mark.Side), Lower(mark.Presence), mark.At is { } place ? At(place) : "–", mark.Look, mark.Since, up ? "true" : "false"),
                            RecordingMapWords.PresenceWord(mark), RecordingMapWords.SpokenPresence("Ann", mark, up)
                        };
                    }));
                    Sequence(row.Strings("trails"), moment.Everyone.Select(player => Way(moment.Trail(player, time))));
                    Sequence(row.GetProperty("flights").EnumerateArray().Select(flight => (flight[0].GetString()!, flight[1].GetString()!)), moment.Flights(time).Select(flight => (At(flight.At), Way(flight.Way))));
                    Sequence(row.Strings("marks"), moment.Marks(time).Select(mark => $"{Lower(mark.What)} {At(mark.At)}"));
                    Sequence(row.Strings("recent"), new[] { RecordingPlaces.KillLine, RecordingPlaces.Feed }.Select(within => string.Join(' ', moment.Recent(time, within).Select(kill => kill.Time))));
                }
            }
        });
        Check("the heat maps of a recording match the Mac", () =>
        {
            foreach (var (want, part) in parts.Zip(places))
            {
                var words = new RecordingMapWords(new(part), names);
                foreach (var row in want.GetProperty("heats").EnumerateArray())
                {
                    var kind = Enum.Parse<HeatKind>(row.String("kind")!, ignoreCase: true);
                    PlaceSide? side = row.OptionalString("side") is { } text ? Enum.Parse<PlaceSide>(text, ignoreCase: true) : null;
                    int? player = row.NullableInt("player"), round = row.NullableInt("round");
                    var heat = RecordingHeat.Of(part, kind, new(player, side), round is null ? null : part.Rounds[0]);
                    Equal((row.String("cells"), row.Int("count")), (Numbers(heat.Left, heat.Top, heat.Columns, heat.Rows), heat.Count));
                    Equal(row.String("strengths"), Convert.ToBase64String(heat.Strengths));
                    Equal(row.String("points"), string.Join(", ", heat.Points.Select(At)));
                    string? name = player is { } id ? names[id] : null;
                    var (shows, lacks) = words.Heat(kind, name, side, RecordingMapWords.Rounds(part.Rounds.Length, round), heat.Count, heat.Points.Length);
                    Sequence(row.Strings("words"), [shows, lacks]);
                    Equal(row.OptionalString("note"), words.HeatNote(kind, name, side));
                }
            }
        });
        Check("the time line of a recording and the ground under it match the Mac", () =>
        {
            var pieces = RecordingSegment.All(facts, [0, 1], stopsEarly: true);
            Sequence(expected.GetProperty("segments").EnumerateArray().Select(piece => new RecordingSegment(piece.Int("part"), piece.Int("start"), piece.Int("end"), piece.String("label")!,
                piece.NullableInt("round"), piece.GetProperty("cut").GetBoolean())), pieces);
            foreach (var way in expected.GetProperty("ways").EnumerateArray())
                Equal(((long)way.Int("previous"), (long?)way.NullableInt("next")), (RecordingSegment.Previous(pieces, way.Int("time")), RecordingSegment.Next(pieces, way.Int("time"))));
            foreach (var score in expected.GetProperty("scores").EnumerateArray())
                Equal(score.String("score"), RecordingMapWords.ScoreBefore(facts, score.Int("part"), score.Int("round")));
            foreach (var row in expected.GetProperty("grounds").EnumerateArray())
            {
                var ground = MapPlan.GroundOf((byte)row[0].GetInt32());
                Sequence(Texts(row).Skip(1), [ground is { } found ? Lower(found.Kind) : null, ground?.Level.ToString()]);
            }
            var before = new Dictionary<int, bool>();
            Sequence(expected.Strings("names"), Enumerable.Range(0, 41).Select(index =>
            {
                int x = index * 5;
                before = MapNameWish.Place([new(0, 100, 100, 30, 1, 1), new(1, 140, 110, 12, 2, 3), new(2, x, 96, 20, 1, x > 150 ? 0 : 2), new(3, 104, 128, 16, 1, 4)], before);
                return string.Join(", ", before.OrderBy(entry => entry.Key).Select(entry => $"{entry.Key} {(entry.Value ? "above" : "below")}"));
            }));
            byte[] some = [.. Enumerable.Range(0, 52).Select(number => (byte)(number * 5))];
            foreach (var (row, tones) in expected.GetProperty("tones").EnumerateArray().Zip(new[] { MapTones.Dark, MapTones.Light }))
                Sequence(Texts(row), [Numbers([tones.Outside, tones.Wall, .. tones.Ground]),
                    Numbers([tones.Text, tones.Dim, tones.Halo, tones.Site, tones.Allies, tones.Axis, tones.None, tones.Bomb, .. tones.Heat]),
                    Numbers(some.Select(value => (object)MapTones.GroundTone(value, tones == MapTones.Dark))),
                    Numbers(some.SelectMany(value => new object[] { tones.HeatTone(value).Tone, tones.HeatTone(value).Cover }))]);
            Sequence(expected.Strings("words"), [RecordingMapWords.Reading, RecordingMapWords.NoPicture, RecordingMapWords.NoPlaces,
                RecordingMapWords.Rounds(0, null), RecordingMapWords.Rounds(1, null), RecordingMapWords.Rounds(13, 7)]);
        });
        Check("an answer about places or the ground that does not fit is no answer", () =>
        {
            foreach (var bad in expected.GetProperty("badPlaces").EnumerateArray())
                Equal(true, RecordingPlaces.Read(Text(bad.GetString()), facts.Parts) is null);
            foreach (var bad in expected.GetProperty("badPlans").EnumerateArray())
                Equal(true, MapPlan.From(Text(bad.GetString())) is null);
            string whole = Encoding.UTF8.GetString(RecordingSample("made-up-map.places.json"));
            foreach (string list in new[] { "parts", "tracks", "stays", "flights", "kills", "objectives", "killCams" })
                Equal(true, RecordingPlaces.Read(Text(whole.Replace($"\"{list}\":[", $"\"{list}\":[null,")), facts.Parts) is null);
            Equal(true, RecordingPlaces.Read(null, facts.Parts) is null && MapPlan.From(null) is null && MapPlan.From(Above(".plan.json") with { Status = 1 }) is null);
        });
        Check("the clock of the map moves with the pictures and stops by itself", () =>
        {
            var clock = new MapClock(1000, 9000, 2000);
            int moved = 0, told = 0;
            clock.Moved += () => moved++;
            clock.Told += () => told++;
            clock.Step(1);
            Equal((2000L, 0), (clock.Time, moved));
            clock.Play();
            clock.Step(5);
            clock.Step(5.1);
            Equal((true, 2100L, 2000L), (clock.Playing, (long)Math.Round(clock.Exact), clock.Time));
            clock.Step(5.3);
            Equal(true, clock.Time is 2299 or 2300 && told == 3);
            // A minute behind another window is no minute of the match.
            clock.Step(65);
            Equal(2550L, (long)Math.Round(clock.Exact));
            for (int step = 0; step < 9; step++)
                clock.ChangeSpeed(1);
            Equal(8.0, clock.Speed);
            for (int step = 0; step < 9; step++)
                clock.ChangeSpeed(-1);
            Equal(0.5, clock.Speed);
            clock.Seek(99_000);
            Equal(9000L, clock.Time);
            clock.Toggle();
            clock.Toggle();
            Equal((1000L, true), (clock.Time, clock.Playing));
            clock.SetSpeed(8);
            for (int step = 0; step < 10; step++)
                clock.Step(100 + (step * 0.2));
            Equal((9000L, false), (clock.Time, clock.Playing));
        });
        Check("the view of the map stays on the map", () =>
        {
            var bounds = MapBounds.Of(places[0], plan);
            Equal(new MapBounds(plan.Left, plan.Left + (plan.Width * plan.Unit), plan.Top - (plan.Height * plan.Unit), plan.Top), bounds);
            var whole = MapViewport.Whole(bounds, 800, 600);
            Equal(whole, whole.Zoomed(0.5, whole, 800, 600, 10, 10));
            var near = whole.Zoomed(2, whole, 800, 600, 100, 50);
            Equal(whole.Scale * 2, near.Scale);
            // What is under the pointer stays there.
            var (x, y) = near.Place(whole.X + ((100 - 400) / whole.Scale), whole.Y - ((50 - 300) / whole.Scale), 800, 600);
            Equal(true, Math.Abs(x - 100) < 0.001 && Math.Abs(y - 50) < 0.001);
            Equal(whole.Scale * 16, near.Zoomed(1000, whole, 800, 600, 0, 0).Scale);
            Equal((bounds.West, bounds.North), (near.Moved(1e9, 1e9, bounds).X, near.Moved(1e9, 1e9, bounds).Y));
            var player = new MapPoint((int)near.X + 5, (int)near.Y, 0);
            Equal(near, near.Following(player, whole, 800, 600, calm: true));
            Equal(player.X, near.Following(player, whole, 800, 600, calm: false).X);
        });
        Check("the pictures of the map have the colors of the shared cases", () =>
        {
            byte[] pixels = MapPicture.Ground(plan, dark: true, upper: false);
            Equal(plan.Ground.Length * 4, pixels.Length);
            for (int cell = 0; cell < plan.Ground.Length; cell++)
                Equal(MapTones.GroundTone(plan.Ground[cell], dark: true), pixels[cell * 4] | (pixels[(cell * 4) + 1] << 8) | (pixels[(cell * 4) + 2] << 16));
            if (plan.Upstairs is not null)
                Equal(false, pixels.AsSpan().SequenceEqual(MapPicture.Ground(plan, dark: true, upper: true)));
            var heat = RecordingHeat.Of(places[0], HeatKind.Places, default);
            byte[] squares = MapPicture.Heat(heat, dark: false, dotted: false), dots = MapPicture.Heat(heat, dark: false, dotted: true);
            Equal((heat.Strengths.Length * 4, heat.Strengths.Length * 4 * 144), (squares.Length, dots.Length));
            Equal(heat.Strengths.Count(strength => strength > 0), Enumerable.Range(0, heat.Strengths.Length).Count(cell => squares[(cell * 4) + 3] > 0));
            Equal(true, dots.Any(value => value > 0));
        });
        Check("a map is drawn once and kept in the launcher's own folder", () =>
        {
            var root = Directory.CreateTempSubdirectory("cod2-map-plans-");
            try
            {
                string game = Path.Join(root.FullName, "game"), main = Directory.CreateDirectory(Path.Join(game, "main")).FullName, cache = Path.Join(root.FullName, "home", MapPlans.Folder);
                foreach (string name in new[] { "iw_01.iwd", "iw_15.iwd", "localized_english_iw11.iwd", "localized_french_iw11.iwd", "notes.txt", ".hidden.iwd" })
                    File.WriteAllText(Path.Join(main, name), name);
                var drawer = new MadeUpDrawer();
                var plans = new MapPlans(drawer, cache, () => [Path.Join(root.FullName, "sent.iwd")]);
                MapPlan? Plan(string map, string? data = null) => plans.PlanAsync(map, data ?? game, default).GetAwaiter().GetResult();
                Sequence(["iw_15.iwd", "iw_01.iwd", "localized_english_iw11.iwd", "sent.iwd"], plans.Archives(game).Select(path => Path.GetFileName(path)));
                Equal(plan.Width, Plan("MP_Mill")!.Width);
                Equal(plan.Width, Plan("mp_mill")!.Width);
                Sequence(["maps/mp/mp_mill.d3dbsp"], drawer.Asked);
                Equal((1, 6), (Directory.GetFiles(cache).Length, Directory.GetFiles(main).Length));
                File.WriteAllText(Directory.GetFiles(cache)[0], "damaged");
                Equal((true, 2), (Plan("mp_mill") is not null, drawer.Asked.Count));
                File.WriteAllText(Path.Join(main, "iw_01.iwd"), "another one");
                Equal((true, 3), (Plan("mp_mill") is not null, drawer.Asked.Count));
                foreach (string name in new[] { "mp_nothing", "mp_broken", "../mp_mill", "mp mill", "", new string('m', 80) })
                    Equal(true, Plan(name) is null);
                Equal((5, true), (drawer.Asked.Count, Plan("mp_mill", "") is null && Plan("mp_mill", Path.Join(root.FullName, "gone")) is null));
                for (int index = 0; index < 60; index++)
                {
                    string old = Path.Join(cache, $"old-{index}.json");
                    File.WriteAllText(old, "{}");
                    File.SetLastWriteTimeUtc(old, DateTime.UtcNow.AddDays(-1));
                }
                File.WriteAllText(Path.Join(main, "iw_01.iwd"), "a third one");
                Equal((true, MapPlans.MostKept), (Plan("mp_mill") is not null, Directory.GetFiles(cache).Length));
                // More than one start of a program can name.
                for (int index = 0; index < 300; index++)
                    File.WriteAllText(Path.Join(main, $"more_{index}.iwd"), "");
                Equal(true, plans.Archives(game) is { Length: <= MapPlans.MostArchives } some && some.Sum(path => path.Length + 3) < MapPlans.MostLetters);
            }
            finally { root.Delete(recursive: true); }
        });
    }

    private sealed class MadeUpDrawer : IMapDrawer
    {
        internal List<string> Asked { get; } = [];

        public Task<RecordingAnswer?> DrawAsync(string map, IReadOnlyList<string> archives, CancellationToken cancellationToken)
        {
            Asked.Add(map);
            return Task.FromResult<RecordingAnswer?>(map.Contains("nothing") ? new([], 1) : map.Contains("broken") ? new("{\"format\":1"u8.ToArray(), 0) : new(RecordingSample("made-up-map.plan.json"), 0));
        }
    }
}
