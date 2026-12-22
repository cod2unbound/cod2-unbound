using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using Microsoft.UI;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.Windows.Storage.Pickers;
using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

/// Save Problem Report… (WinReport board): one dialog in four states, with Windows' save dialog between the first two.
/// What goes in, the blanking and the file are the core's.
internal sealed class ProblemReportSaveDialog : ContentDialog
{
    private enum State { Ready, Saving, Saved, Failed }

    private readonly Func<Task<ProblemReportInput>> read;
    private readonly WindowId window;
    private readonly string release;
    private readonly CancellationTokenSource closed = new();
    private State state;
    private Task work = Task.CompletedTask;
    private string? target;
    private ProgressBar? bar;
    private TextBlock? stepText;
    private int step;

    internal ProblemReportSaveDialog(string release, WindowId window, Func<Task<ProblemReportInput>> read)
    {
        DefaultStyleKey = typeof(ContentDialog);
        (this.release, this.window, this.read) = (release, window, read);
        this.WithWidth("ProblemReportSheetWidth");
        PrimaryButtonClick += (_, args) =>
        {
            args.Cancel = true;
            if (state == State.Saved)
                Show(target!);
            else if (work.IsCompleted)
                work = ChooseAsync();
        };
        // Closing it, also with Escape, stops the save; the unfinished file is removed.
        Closing += (_, _) => closed.Cancel();
        ShowReady();
#if UPDATE_FIXTURES
        Opened += (_, _) => Preview(Environment.GetEnvironmentVariable("COD2_UNBOUND_TEST_REPORT_VIEW"));
#endif
    }

    /// Ends once a save that was cancelled by closing has cleaned up after itself.
    internal Task SettledAsync() => work;

    private async Task ChooseAsync()
    {
        string name = target is null ? ProblemReportWords.FileName(ProblemReportWords.Stamp(DateTimeOffset.Now)) : Path.GetFileName(target);
        var picker = new FileSavePicker(window)
        {
            SuggestedStartLocation = PickerLocationId.Desktop, SuggestedFileName = name, DefaultFileExtension = ".zip"
        };
        // Try Again starts where the last try was meant to go.
        if (Path.GetDirectoryName(target) is { } folder && Directory.Exists(folder))
            picker.SuggestedFolder = folder;
        picker.FileTypeChoices.Add("ZIP file", [".zip"]);
        // The button stays enabled: disabling it would move the keyboard to Cancel, where Enter closes the dialog.
        try
        {
            if (await picker.PickSaveFileAsync() is { } file && !closed.IsCancellationRequested)
                await SaveAsync(target = file.Path);
        }
        catch (COMException error)
        {
            StartupTrace.Mark($"problem report save dialog failed code=0x{error.HResult:X8}");
            ShowFailed(ProblemReportWords.CannotWrite("Desktop"));
        }
    }

    private async Task SaveAsync(string path)
    {
        step = 0;
        var progress = new Progress<int>(reached =>
        {
            step = Math.Max(step, reached);
            ShowStep();
        });
        try
        {
            var token = closed.Token;
            var save = GatherAndSaveAsync();
            // The progress shows only when saving takes more than a second.
            if (await Task.WhenAny(save, Task.Delay(1000)) != save && !token.IsCancellationRequested)
                ShowSaving();
            int bytes = await save;
            if (!closed.IsCancellationRequested)
                ShowSaved(path, bytes);

            async Task<int> GatherAndSaveAsync()
            {
                var input = await read();
                return await Task.Run(() => ProblemReportBuilder.Save(input, path, DateTimeOffset.Now, ((IProgress<int>)progress).Report, cancellationToken: token));
            }
        }
        catch (OperationCanceledException) { }
        catch (Exception error)
        {
            StartupTrace.Mark($"problem report failed kind={error.GetType().Name} code=0x{error.HResult:X8}");
            if (!closed.IsCancellationRequested)
                ShowFailed((error as ProblemReportException ?? ProblemReportBuilder.Failure(error, path, 0)).Message);
        }
    }

    private void ShowReady()
    {
        Enter(State.Ready, "SystemBug", ProblemReportWords.Title, ProblemReportWords.Message);
        Buttons(ProblemReportWords.Save, "Cancel", ContentDialogButton.Primary);
        var staysIn = Caption(ProblemReportWords.StaysIn);
        staysIn.Margin = new Thickness(6, 2, 6, 0);
        this.FitSheetBody(new StackPanel
        {
            Spacing = 6,
            Children =
            {
                Heading(ProblemReportWords.InTitle), Rows(ProblemReportWords.InRows(ProblemReportPlatform.Windows, release, "")),
                Heading(ProblemReportWords.OutTitle), Rows(ProblemReportWords.OutRows(ProblemReportPlatform.Windows)), staysIn
            }
        });
    }

    private void ShowSaving()
    {
        Enter(State.Saving, "SystemBug", ProblemReportWords.SavingTitle, ProblemReportWords.SavingMessage);
        Buttons("", "Cancel", ContentDialogButton.Close);
        bar = new ProgressBar { Maximum = ProblemReportWords.Steps.Length };
        AutomationProperties.SetName(bar, "Saving the problem report");
        stepText = Caption("");
        ShowStep();
        this.FitSheetBody(new StackPanel { Spacing = 8, Children = { bar, stepText } });
        Landed("CloseButton", ProblemReportWords.SavingTitle);
    }

    private void ShowStep()
    {
        if (state != State.Saving || bar is null || stepText is null)
            return;
        bar.Value = step + 1;
        stepText.Text = ProblemReportWords.Step(step);
    }

    private void ShowSaved(string path, long bytes)
    {
        string folder = Path.GetDirectoryName(path)!;
        bool desktop = folder.Equals(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), StringComparison.OrdinalIgnoreCase);
        Enter(State.Saved, "FluentCheckCircle", ProblemReportWords.SavedTitle,
            ProblemReportWords.Saved(desktop ? null : ProblemReportBuilder.FolderName(folder), MediaFacts.SizeLabel(bytes)), SheetPresentation.Tone.Positive);
        Buttons(ProblemReportWords.Show(ProblemReportPlatform.Windows), ProblemReportWords.Done, ContentDialogButton.Close);
        var name = MonoCaption(Path.GetFileName(path));
        name.TextWrapping = TextWrapping.Wrap;
        name.IsTextSelectionEnabled = true;
        this.FitSheetBody(new Border { Style = StyleFor("FieldCard"), Child = name });
        Landed("CloseButton", ProblemReportWords.SavedTitle);
    }

    private void ShowFailed(string reason)
    {
        Enter(State.Failed, "SystemWarning", ProblemReportWords.FailedTitle, reason, SheetPresentation.Tone.Negative);
        Buttons(ProblemReportWords.TryAgain, "Cancel", ContentDialogButton.Primary);
        Content = null;
        Landed("PrimaryButton", $"{ProblemReportWords.FailedTitle}. {reason}");
    }

    private void Enter(State next, string glyph, string title, string message, SheetPresentation.Tone tone = SheetPresentation.Tone.Accent)
    {
        state = next;
        SheetPresentation.SetSheetTitle(this, glyph, title, message, tone);
        StartupTrace.Mark($"problem report state={next}");
    }

    private void Buttons(string primary, string close, ContentDialogButton standard) =>
        (PrimaryButtonText, CloseButtonText, DefaultButton) = (primary, close, standard);

    /// Says the new state aloud and puts the keyboard on its main button, which the last state may not have had.
    private void Landed(string button, string message)
    {
        Announce(this, message, "ProblemReport", AutomationNotificationKind.ActionCompleted);
        DispatcherQueue.TryEnqueue(() => (GetTemplateChild(button) as Button)?.Focus(FocusState.Programmatic));
    }

    private static TextBlock Heading(string text)
    {
        var heading = new TextBlock { Text = text, Style = StyleFor("CaptionTextBlockStyle"), Margin = new Thickness(4, 4, 0, 0) };
        heading.FontWeight = Microsoft.UI.Text.FontWeights.SemiBold;
        AutomationProperties.SetHeadingLevel(heading, AutomationHeadingLevel.Level2);
        return heading;
    }

    private static Border Rows(IEnumerable<ProblemReportRow> rows)
    {
        var list = new StackPanel();
        foreach (var (title, detail) in rows)
            PrivacyPresentation.AddFact(list, title, detail);
        return PrivacyPresentation.GroupCard(list);
    }

    private static void Show(string path)
    {
        try
        {
            using var explorer = File.Exists(path) ? Process.Start("explorer.exe", $"/select,\"{path}\"") :
                Process.Start("explorer.exe", $"\"{Path.GetDirectoryName(path)}\"");
        }
        catch (Win32Exception error) { StartupTrace.Mark($"problem report folder failed code={error.NativeErrorCode}"); }
    }

#if UPDATE_FIXTURES
    /// Fixture builds only: the states a picture can't wait for or bring about, with made-up facts.
    private void Preview(string? view)
    {
        if (!Platform.WindowsLauncherSession.HasFixtureHome)
            return;
        switch (view)
        {
            case "saving":
                step = 2;
                ShowSaving();
                break;
            case "space":
                ShowFailed(ProblemReportWords.NoSpace(ProblemReportPlatform.Windows, "drive C:", 1_800_000));
                break;
            case "check":
                ShowFailed(ProblemReportWords.CheckFailed);
                break;
        }
    }
#endif
}
