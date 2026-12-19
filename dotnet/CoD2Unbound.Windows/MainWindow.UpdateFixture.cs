#if UPDATE_FIXTURES
using CoD2Unbound.Core;
using CoD2Unbound.Windows.Views;

namespace CoD2Unbound.Windows;

/// Fixture builds only: the picture pass's update states (UpdateFixture names them). Runs once the first page is
/// ready: one check of the release fixture, then Settings › Updates (or Home) in the named state.
public sealed partial class MainWindow
{
    private async Task OpenUpdateFixtureAsync()
    {
        if (!UpdateFixture.Driven)
            return;
        var steps = UpdateFixture.Steps;
        for (int wait = 0; busy && wait < 200; wait++)
            await Task.Delay(100);
        if (!UpdateFixture.Active)
        {
            // The real server: wait until the Hosting fixture has started it and its status has answered.
            for (int wait = 0; wait < 120 && session.Hosting.UpdateServers is not [{ Players: not null }, ..]; wait++)
            {
                await Task.Delay(500);
                if (session.Hosting.HasActiveServers)
                    await session.Hosting.PollAsync();
            }
            StartupTrace.Mark($"update fixture real servers={string.Join(", ", session.Hosting.UpdateServers.Select(server => server.Summary))}");
        }
        await RunUpdateAsync(install: false);
        StartupTrace.Mark($"update fixture offered phase={session.Updates.State.Phase} version={session.Updates.State.AvailableVersion}");
        if (!steps.Contains("home"))
            await NavigateAsync(LauncherPlace.UpdateSettings);
        await Task.Delay(800);
        if (steps.Contains("ask"))
        {
            // The click itself: the question opens and stays open for the picture.
            _ = steps.Contains("home") ? RunAsync(InstallOfferedUpdateAsync) : ShowProblemAsync(() => RunUpdateAsync(install: true));
            return;
        }
        if (steps.Contains("stopping") || steps.Contains("failed") || steps.Contains("cancelled") || steps.Contains("confirm"))
        {
            // As if the question had been answered Stop Server and Install.
            var install = RunUpdateAsync(install: true, CurrentInstallAction());
            for (int wait = 0; session.Updates.State.Phase != UpdatePhase.StoppingServers && wait < 50; wait++)
                await Task.Delay(100);
            if (steps.Contains("cancelled"))
                await RunUpdateAsync(install: false);
            if (!steps.Contains("stopping"))
                await install;
            await Task.Delay(800);
        }
        StartupTrace.Mark($"update fixture view phase={session.Updates.State.Phase} issue={session.Updates.State.Issue}");
    }
}
#endif
