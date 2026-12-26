using System.Collections.Immutable;
using System.Text;
using System.Text.Json;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void UpdateNoticeCases()
    {
        using var fixture = Fixtures("hosting");
        var reference = fixture.RootElement.GetProperty("updateInstalled");

        foreach (var row in reference.GetProperty("notices").EnumerateArray())
            Check("The notice after an update matches the Swift reference words", () =>
            {
                var notice = new UpdateInstalledNotice(row.String("version")!, row.String("previous")!)
                    .WithStopped(row.GetProperty("stopped").EnumerateArray().Select(name => name.GetString()!));
                Equal(row.String("title"), notice.Title);
                Equal(row.String("title"), notice.SettingsTitle);
                Equal(row.String("stillStopped"), notice.StillStopped);
                Equal(row.String("homeText"), notice.HomeText);
                Equal(row.String("startServersTitle"), notice.StartServersTitle);
                Equal(row.String("previousLine"), notice.PreviousLine);
                foreach (var line in row.GetProperty("settingsDetails").EnumerateArray())
                    Equal(line.String("detail"), notice.SettingsDetail(line.String("checked")!));
            });

        foreach (var row in reference.GetProperty("failures").EnumerateArray())
            Check("A failed stop matches the Swift reference pair and reason", () =>
            {
                var failure = new UpdateStopFailure(row.String("version")!,
                    [.. row.GetProperty("servers").EnumerateArray().Select(name => name.GetString()!)]);
                Equal(row.String("title"), failure.Title);
                Equal(row.String("title"), failure.HomeText);
                Equal(row.String("detail"), failure.Detail);
                Equal(row.String("reason"), failure.Reason);
            });

        foreach (var row in reference.GetProperty("records").EnumerateArray())
            Check("A record left by the version before reads as on the Mac", () =>
            {
                var record = UpdateInstalledRecord.Parse(Encoding.UTF8.GetBytes(row.String("json")!));
                var expected = row.GetProperty("record");
                Equal(expected.ValueKind != JsonValueKind.Null, record is not null);
                if (record is not null)
                {
                    Equal(expected.String("from"), record.From);
                    Equal(expected.String("to"), record.To);
                    Sequence(expected.GetProperty("stoppedServers").EnumerateArray().Select(id => id.GetString()), record.StoppedServers);
                }
                bool applies = record?.AppliesTo(row.String("version")!, row.String("release")!) ?? false;
                Equal(row.GetProperty("applies").GetBoolean(), applies);
                Equal(applies, UpdateInstalledNotice.From(record, row.String("version")!, row.String("release")!) is not null);
            });

        Check("The update buttons and the record's file name match the Swift reference", () =>
        {
            var buttons = reference.GetProperty("buttons");
            Equal(buttons.String("whatsNew"), UpdateWords.WhatsNew);
            Equal(buttons.String("dismiss"), UpdateWords.Dismiss);
            Equal(buttons.String("details"), UpdateWords.Details);
            Equal(buttons.String("checkNow"), UpdateWords.CheckNow);
            Equal(buttons.String("tryAgain"), UpdateWords.TryAgain);
            Equal(buttons.String("withdrawn"), UpdateWords.Withdrawn("0.5.3"));
            Equal(reference.String("fileName"), UpdateInstalledRecord.FileName);
            var notice = new UpdateInstalledNotice("0.5.2", "0.5.1");
            Equal(UpdateWords.WhatsNew, notice.WhatsNewTitle);
            Equal(UpdateWords.Dismiss, notice.DismissTitle);
            Equal(UpdateWords.CheckNow, notice.CheckNowTitle);
            var failure = new UpdateStopFailure("0.5.1", ["Sunday Rifles · Scrim"]);
            Equal(UpdateWords.Details, failure.DetailsTitle);
            Equal(UpdateWords.TryAgain, failure.TryAgainTitle);
        });

        Check("An installed record round-trips and names the version it installed", () =>
        {
            var record = new UpdateInstalledRecord("0.5.1", "0.5.2", ["scrim", "practice"]);
            var read = UpdateInstalledRecord.Parse(record.Serialize())!;
            Equal("0.5.1", read.From);
            Equal("0.5.2", read.To);
            Sequence(["scrim", "practice"], read.StoppedServers);
            var notice = UpdateInstalledNotice.From(read, "0.5.2", "0.5.2")!;
            Equal("0.5.2", notice.Version);
            Equal("0.5.1", notice.PreviousVersion);
            Equal(true, notice.StoppedServerNames.IsEmpty);
            Equal(null, UpdateInstalledNotice.From(null, "0.5.2", "0.5.2"));
            Equal(null, UpdateInstalledRecord.Parse(new byte[64 * 1024 + 1]));
            Equal("Updated to CoD2 Unbound 0.5.2", notice.WithStopped(["Juniper Practice"]).WithStopped([]).HomeText);
        });

        Check("Settings › Updates shows the notice until a check finds a newer release", () =>
        {
            Equal(true, UpdateInstalledNotice.ShownIn(new(Notes: [])));
            Equal(true, UpdateInstalledNotice.ShownIn(new(Phase: UpdatePhase.Installed, WasChecked: true, Notes: [])));
            Equal(true, UpdateInstalledNotice.ShownIn(new(WasChecked: true, Notes: [], CheckedAt: DateTimeOffset.UnixEpoch)));
            Equal(false, UpdateInstalledNotice.ShownIn(new(Phase: UpdatePhase.Checking, Notes: [])));
            var flow = new HostedUpdateTest();
            Equal(false, UpdateInstalledNotice.ShownIn(flow.Updates.State));
            Equal(false, UpdateInstalledNotice.ShownIn(new(WasChecked: true, AvailableVersion: "0.5.3", Issue: UpdateIssue.Refused,
                FailedStage: UpdateFailureStage.Check, Notes: [])));
            Equal(false, UpdateInstalledNotice.ShownIn(new(Issue: UpdateIssue.CheckUnavailable, FailedStage: UpdateFailureStage.Check, Notes: [])));
        });

        Check("A confirmed server whose stop fails names it as the reason nothing was installed", () =>
        {
            var flow = new HostedUpdateTest { Servers = [HostedUpdateTest.First],
                BeforeServerExit = () => throw new IOException("Fixture stop failed.") };
            var result = flow.InstallAsync(flow.Action()).GetAwaiter().GetResult();
            Equal(UpdateFailureStage.Install, result.FailedStage);
            Equal(UpdateIssue.Unexpected, result.Issue);
            Sequence(["one"], result.NotStopped.Select(server => server.Id));
            var failure = flow.Updates.StopFailure!;
            Equal("Couldn’t install the update", failure.Title);
            Equal("You still have 0.5.0, unchanged.", failure.Detail);
            Equal("“Juniper Rifles” didn’t stop in time, so nothing was installed. Try again, or stop it in Servers › Hosting first.", failure.Reason);
            Equal(0, flow.Installer.Downloads);

            // Try Again, once the server stops: the failure goes with the next attempt.
            flow.BeforeServerExit = () => Task.CompletedTask;
            Equal(UpdatePhase.Installing, flow.InstallAsync(flow.Action()).GetAwaiter().GetResult().Phase);
            Equal(true, flow.Updates.State.NotStopped.IsEmpty);
            Equal(null, flow.Updates.StopFailure);
        });

        Check("Confirmed servers still running after their stop hold the install and are named", () =>
        {
            var flow = new HostedUpdateTest { IgnoreStop = true };
            var result = flow.InstallAsync(flow.Action()).GetAwaiter().GetResult();
            Equal(UpdateBlock.ServersRunning, result.Hold);
            Equal(UpdatePhase.Offered, result.Phase);
            Sequence(["one", "two"], result.NotStopped.Select(server => server.Id));
            Equal("Your 2 servers didn’t stop in time, so nothing was installed. Try again, or stop them in Servers › Hosting first.",
                flow.Updates.StopFailure?.Reason);
            Equal(0, flow.Installer.Downloads);
        });

        Check("A server started after the confirmation keeps the long refusal, not a failed stop", () =>
        {
            var flow = new HostedUpdateTest { Servers = [HostedUpdateTest.First] };
            flow.BeforeServerExit = () =>
            {
                flow.OtherServerRunning = true;
                return Task.CompletedTask;
            };
            var result = flow.InstallAsync(flow.Action()).GetAwaiter().GetResult();
            Equal(UpdateBlock.ServersRunning, result.Hold);
            Equal(true, result.NotStopped.IsEmpty);
            Equal(null, flow.Updates.StopFailure);
        });
    }
}
