using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    // Local file activations already have their own reviews in Configs and Library.
    // A link opens a question without querying a server or downloading a setup.
    nint ReviewPanel()
    {
        if (launcher.Desktop.Review is LinuxActivation.Setup setup)
            return DirectoryPanel(setup);
        var request = (LinuxActivation.Connect)launcher.Desktop.Review!;
        bool allowed = ServerAllowed(request.Link.Target.Address);
        bool polling = serverPolling is not null || launcher.Servers.Refreshing;
        var body = new List<nint>
        {
            Text("Connect to Address", "heading"),
            Text(request.Link.Target.Address, "code"),
            Text($"Requested version · {ServerEdition(request.Link.Edition)}", "muted"),
            Text("Review checks this server and shows the connection details. You can cancel before joining.")
        };
        if (request.Link.Target.Password is not null)
            body.Add(Text("This link includes a password.", "warning"));
        if (!allowed) body.Add(Text("This address is unavailable in offline mode.", "warning"));
        if (polling)
            body.Add(Row(Text("Wait for the server list to finish refreshing or stop it first."),
                Button("Stop refreshing", () => { ServerStopRefresh(); return Task.CompletedTask; })));
        body.Add(Row(Button("Cancel", () => { CloseReview(); return Task.CompletedTask; }), Space(),
            Button("Review", async () =>
            {
                if (!ReferenceEquals(request, launcher.Desktop.Review)) return;
                await JoinAsync(request.Link);
                CloseReview();
            }, "primary", allowed && !polling)));
        return Stack(Text("Servers", "title"), Card([.. body]));
    }
}
