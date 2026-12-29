using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    HostedPublicList? hostingPublicList;
    object? hostingListingRun;

    void ForgetHostedRun(string id)
    {
        hostingPublicList?.Forget(id);
        if (!hostingRuns.Remove(id, out var run)) return;
        if (hostingListingRun == run.Identity) hostingListingRun = null;
        if (hostingAddresses?.Run == run.Identity) hostingAddresses = null;
    }

    bool HostingListingOpen(LinuxHostedView shown) =>
        !closed && !quitting && !launcher.Hosting.LoopbackOnly && hostingListingRun == shown.Run &&
        !PlayerOpen && !jumpOpen && !showHelp && launcher.Desktop.Review is null &&
        launcher.Desktop.Page == LinuxPage.Servers && launcher.Servers.Scope == ServerScope.Hosting &&
        HostingDashboardVisible && dashboard.View(hosted) is { State.Phase: HostedPhase.Running } current &&
        current.Run == shown.Run && current.State.Since == shown.State.Since;

    async Task FollowHostingListAsync(HostedPublicList list, HostedServer server, LinuxHostedView view, int[] otherPorts)
    {
        // The dashboard redraws on each local status poll. Core limits the public
        // checks to one at a time, at most once per interval unless requested.
        await Task.Yield();
        bool Open() => HostingListingOpen(view);
        try
        {
            await list.FollowAsync(server, view.State, otherPorts, Open, () =>
            {
                if (Open()) Invalidate();
            });
        }
        catch (Exception)
        {
            if (!Open()) return;
            hostingListingRun = null;
            list.Forget(view.Id);
            Notice("Couldn’t check the public list. This doesn’t tell us whether the server is reachable.");
            Invalidate();
        }
    }

    void HostingListing(List<nint> info, LinuxHostingProfiles profiles, LinuxHostedView view,
        HostedServer server, string? local)
    {
        if (launcher.Hosting.LoopbackOnly || view.State is not { Phase: HostedPhase.Running, Since: not null })
            return;
        if (server.Reach != HostedReach.Listed)
        {
            info.Add(Text(HostedLookup.NetworkTitle, "heading"));
            info.Add(Text(HostedLookup.NetworkDetail, "muted"));
            return;
        }

        info.Add(Text("Over the internet", "heading"));
        if (hostingListingRun != view.Run || hostingPublicList is not { } list)
        {
            info.Add(Text("Check the public list for this server’s internet address and join code. While this dashboard is open, the launcher checks again every three minutes.", "muted"));
            info.Add(Row(Button("Check Public List", () =>
            {
                hostingListingRun = view.Run;
                return Task.CompletedTask;
            })));
            return;
        }

        var lookup = list.For(view.Id) ?? new HostedLookup();
        if (lookup.Address is { } address)
            info.Add(HostingAddress(address, server.Engine));
        string time = lookup.At?.LocalDateTime.ToString("t") ?? "";
        var status = new List<nint>
        {
            Text(lookup.Title(time), lookup.State switch
            {
                HostedLookupState.Seen => "success",
                HostedLookupState.NotSeen => "warning",
                _ => "muted"
            }),
            Space()
        };
        if (lookup.At is not null)
            status.Add(Button("Look Again", () =>
            {
                list.Again(view.Id);
                return Task.CompletedTask;
            }));
        status.Add(Button("Stop Checking", () =>
        {
            hostingListingRun = null;
            list.Forget(view.Id);
            return Task.CompletedTask;
        }, "quiet"));
        info.Add(Row([.. status]));
        info.Add(Text(lookup.Detail(server.Port), "muted"));
        if (lookup.State == HostedLookupState.NotSeen)
        {
            var steps = HostedLookup.Steps(server.Port, local?.Split(':')[0]);
            info.Add(Text($"1. {steps[0]}"));
            info.Add(Text($"2. Check that the firewall on this computer allows incoming traffic on UDP port {server.Port}."));
            info.Add(Text($"3. {steps[2]}"));
        }
        int[] ports = [.. profiles.Servers.Where(other => other.Id != view.Id).Select(other => other.Port)];
        _ = FollowHostingListAsync(list, server, view, ports);
    }

    nint HostingAddress(string address, GameEdition edition)
    {
        var row = new List<nint>();
        if (JoinCode.For(address) is { } code)
        {
            row.Add(Text(code, "code"));
            row.Add(Button("Copy Code", () =>
            {
                nint clipboard = gtk_clipboard_get(gdk_atom_intern("CLIPBOARD", 0));
                if (clipboard == 0) Notice("Couldn’t copy the join code.");
                else
                {
                    gtk_clipboard_set_text(clipboard, code, -1);
                    Notice("Join code copied. Anyone with this code can read the address.");
                }
                return Task.CompletedTask;
            }));
        }
        row.Add(Text(address, "code"));
        row.Add(Space());
        row.Add(Button("Copy Address", () => ServerCopyAsync(address)));
        row.Add(Button("Copy Join Link", () => CopyHostedLink(address, edition)));
        return Row([.. row]);
    }
}
