using System.Globalization;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    string? hostingMap;

    nint HostingForm(LinuxHostingProfiles profiles, bool active)
    {
        nint Choice(string[] names, int index, Func<int, HostedServer> change) =>
            Select(names, index, i => ChangeHosted(change(i)));

        var content = HostingPresentation;
        var local = launcher.Hosting.LoopbackOnly;
        var competitive = hosted.Rules == HostedRules.Zpam;
        int[] slots = [.. new[] { 2, 4, 6, 8, 10, 12, 14, 16, 20, 24, 32, 48, 64, hosted.Players }.Distinct().Order()];
        var access = Card(
            Row(Icon("server"), Text("Server", "heading")),
            Row(Text("Server name"), Entry(hosted.Name, "Server name", value => EditHosted(hosted with { Name = value }))),
            Row(Text("Game version"), Space(), Choices(["Original 1.3", "CoD2x"],
                hosted.Engine == GameEdition.Original ? 0 : 1, i => ChangeHosted(hosted with
                {
                    Engine = i == 0 ? GameEdition.Original : GameEdition.Cod2x
                }))),
            Row(Text("Who can join"), Space(), local ? Text("This computer", "muted") :
                Choice(["My Network", "The Internet"], (int)hosted.Reach, i => hosted with { Reach = (HostedReach)i })),
            Row(Text("Players"), Space(), Choice([.. slots.Select(n => n.ToString(CultureInfo.InvariantCulture))],
                Array.IndexOf(slots, hosted.Players), i => hosted with { Players = slots[i] })),
            Text(local ? "Only this computer can join." : hosted.Reach == HostedReach.Listed
                ? "The server asks to appear in the public list. Let the server’s UDP port through your router and firewall."
                : "People on the same network can join. The server stays off the public list.", "muted"),
            Row(Text("UDP port"), Entry(hostingPort, "28960", value => { hostingPort = value; EditHosted(hosted); })),
            Row(Text("Password to join"), Entry(hosted.JoinPassword, "Open to all",
                    value => EditHosted(hosted with { JoinPassword = value }), secret: true)),
            Row(Text("Admin password"), Entry(hosted.AdminPassword, "Server controls",
                    value => EditHosted(hosted with { AdminPassword = value }), secret: true),
                Button("Generate", () => ChangeHosted(hosted with { AdminPassword = HostedServer.RandomPassword() }), "quiet")),
            Text("Used for server controls. A new server gets a random admin password if this is empty.", "muted"));
        var form = new List<nint>
        {
            Row(Icon("gamepad-2"), Text("Match", "heading")),
            Row(Text("Rules"), Space(), Choices(["Public", "Competitive · zPAM"], competitive ? 1 : 0,
                i => ChangeHosted(hosted with { Rules = i == 0 ? HostedRules.Public : HostedRules.Zpam }))),
            Row(Button($"Custom Files · {content.Summary}", () =>
                {
                    hostingFilesOpen = !hostingFilesOpen;
                    return Task.CompletedTask;
                }, hostingFilesOpen ? "selected" : "quiet", icon: "folder-open"))
        };
        bool ready = !hostingContentFailed && content.MissingMod is null;
        if (competitive)
        {
            var modes = HostingCatalog.MatchModes;
            form.Add(Row(Text("Match mode"),
                Choice([.. modes.Select(m => m.Title)], Array.FindIndex(modes.ToArray(), m => m.Id == hosted.MatchMode),
                    i => hosted with { MatchMode = modes[i].Id })));
            bool installed = launcher.Hosting.Files.HasPackage(hosted.ZpamLine);
            form.Add(HostingZpam(installed));
            ready &= installed;
        }
        else
        {
            var mods = content.Mods;
            if (!mods.IsEmpty || hosted.Mod.Length != 0)
            {
                form.Add(Row(Text("Mod"),
                    Choice(["None", .. mods.Select(mod => ServerShort(mod.DisplayName, 36))],
                        hosted.Mod.Length == 0 ? 0 : content.ActiveMod is { } mod ? mods.IndexOf(mod) + 1 : -1,
                        i => HostingPresentation.SelectMod(i == 0 ? "" : mods[i - 1].Name))));
                form.Add(Text(content.ModDetail, content.MissingMod is null ? "muted" : "warning"));
            }
            var types = content.GameTypes;
            form.Add(Row(Text("Game type"), Space(),
                Choice([.. types.Select(m => ServerShort(m.Title, 36))],
                    Array.FindIndex(types.ToArray(), m => m.Id == hosted.GameType), i => hosted with { GameType = types[i].Id })));
            form.Add(Toggle("Friendly fire", hosted.FriendlyFire, value => ChangeHosted(hosted with { FriendlyFire = value })));
        }
        if (content.ShowsPlayerDownloads)
        {
            form.Add(Toggle("Allow player downloads", hosted.AllowDownload, value => ChangeHosted(hosted with { AllowDownload = value })));
            form.Add(Text(content.DownloadsLine, "muted"));
            if (hosted.AllowDownload && content.ShowsDownloadAddress)
            {
                form.Add(Row(Text("Web address"), Entry(hosted.DownloadAddress, HostingDownloads.Example,
                    value => EditHosted(hosted with { DownloadAddress = value }))));
                form.Add(Text(content.DownloadAddress.Problem ?? content.DownloadAddressDetail,
                    content.DownloadAddress.Problem is null ? "muted" : "warning"));
            }
            if (content.OutOfRoom) form.Add(Text(HostingCustom.RoomMessage, "warning"));
        }
        if (!hostingRotation && !hosted.Maps.IsEmpty)
        {
            form.Add(Separator());
            form.Add(Text("Maps, in order", "name"));
            form.Add(Row([.. hosted.Maps.Take(4).Select(map =>
            {
                var picture = Scene(map, 62);
                gtk_widget_set_tooltip_text(picture, content.MapTitle(map));
                return picture;
            })]));
            form.Add(Text(string.Join("  ·  ", hosted.Maps.Take(4).Select(content.MapTitle)), "muted"));
        }
        var actions = new List<nint>
        {
            Grow(SingleLine(hostingDraft ? "New server" : QuakeColors.Plain(hosted.Name), "heading")),
            Button($"Map Rotation ({hosted.Maps.Length})", () =>
            {
                hostingRotation = !hostingRotation;
                return Task.CompletedTask;
            }, hostingRotation ? "selected" : "quiet", icon: "map"),
            Button("Save Server", () => SaveHostedAsync(profiles, false))
        };
        if (!active)
            actions.Add(Button("Start Server", () => SaveHostedAsync(profiles, true), "primary", ready));
        var match = Card([.. form]);
        Gtk.gtk_widget_set_hexpand(access, true);
        Gtk.gtk_widget_set_hexpand(match, true);
        var panels = Widget(Adaptive(access, match, 950, 12), "host-panels");
        var controls = Row([.. actions]);
        return active ? Stack(controls, panels) : Stack(controls, panels,
            Text("Starting a server saves its settings. The first map in the rotation plays first.", "muted"));
    }

    nint HostingRotation()
    {
        var content = HostingPresentation;
        var rotation = hosted.Maps;
        var files = content.CustomMaps.ToDictionary(item => item.Map, item => item.File, StringComparer.OrdinalIgnoreCase);
        var available = HostingCatalog.Maps.Concat(files.Keys).ToHashSet(StringComparer.OrdinalIgnoreCase);
        string MapChoice(string map)
        {
            string? origin = files.GetValueOrDefault(map) ?? MapCatalog.Region(map);
            return ServerShort(content.MapTitle(map), 24) + (origin is null ? "" : " · " + ServerShort(origin, 22));
        }
        var choices = available.Except(rotation, StringComparer.OrdinalIgnoreCase).ToArray();
        int selected = Math.Max(0, Array.IndexOf(choices, hostingMap));
        var settings = new List<nint> { Text("Maps, in order", "heading") };
        if (choices.Length != 0)
        {
            settings.Add(Row(Select([.. choices.Select(MapChoice)], selected,
                i => { hostingMap = choices[i]; return Task.CompletedTask; }),
                Button("Add Map", () => ChangeHosted(hosted with { Maps = rotation.Add(choices[selected]) }))));
            if (files.TryGetValue(choices[selected], out var source))
                settings.Add(Text($"From this server’s custom files · {source}", "muted"));
        }
        for (int i = 0; i < rotation.Length; i++)
        {
            int at = i;
            string map = rotation[at];
            bool known = available.Contains(map) || available.Contains(HostingCatalog.StockMap(map.ToLowerInvariant()));
            string origin = files.TryGetValue(map, out var file) ? $" · Custom · {file}" : known ? "" : " · unavailable";
            Task Move(int to) => ChangeHosted(hosted with { Maps = rotation.RemoveAt(at).Insert(to, map) });
            settings.Add(Row(Scene(map), Text($"{at + 1}.  {content.MapTitle(map)}{origin}",
                    known ? "body" : "warning"), Space(),
                Button("Move Up", () => Move(at - 1), "quiet", at > 0),
                Button("Move Down", () => Move(at + 1), "quiet", at + 1 < rotation.Length),
                Button("Remove", () => ChangeHosted(hosted with { Maps = rotation.RemoveAt(at) }),
                    "quiet", rotation.Length > 1 || !known)));
        }
        return Card([.. settings]);
    }
}
