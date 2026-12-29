using CoD2Unbound.Core;
using CoD2Unbound.Windows.Platform;
using CoD2Unbound.Windows.Views;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows;

public sealed partial class MainWindow
{
    // What was typed stays while the launcher runs, so that a dialog closed by mistake loses nothing.
    private PlayerReport? reportDraft;

    private void ShowHelpMenu()
    {
        var help = new MenuFlyout();
        var openHelp = new MenuFlyoutItem { Text = "Open Help" };
        openHelp.Click += async (_, _) => await ShowProblemAsync(() => OpenAsync(HelpUrl));
        var report = new MenuFlyoutItem { Text = "Report a Problem…" };
        report.Click += OnReportProblem;
        help.Items.Add(openHelp);
        help.Items.Add(report);
        var save = new MenuFlyoutItem { Text = ProblemReportWords.Action };
        save.Click += async (_, _) => await RunAsync(() => SaveProblemReportAsync());
        help.Items.Add(save);
        help.ShowAt(Root, new Microsoft.UI.Xaml.Controls.Primitives.FlyoutShowOptions
        {
            Position = new global::Windows.Foundation.Point(Root.ActualWidth / 2, 72)
        });
    }

    private async void OnReportProblem(object sender, RoutedEventArgs args) => await RunAsync(() => ShowProblemReportAsync());

    internal async Task ShowProblemReportAsync(XamlRoot? ownerRoot = null)
    {
        ownerRoot ??= DialogRoot;
        var settings = settingsWindow;
        bool fromSettings = ReferenceEquals(settings?.DialogRoot, ownerRoot);
        var report = await session.ReadProblemReportAsync();

        if (fromSettings)
        {
            if (settings is null || !ReferenceEquals(settingsWindow, settings))
                return;
            settings.Show(null);
        }
        StartupTrace.Mark($"problem report owner={(fromSettings ? "settings" : "main")}");
        using var sender = PlayerReportDialog.CreateSender();
        var form = new PlayerReportDialog(reportDraft ?? new() { Facts = report.Facts }, report.Facts, sender, session.LastProblem) { XamlRoot = ownerRoot, RequestedTheme = DialogTheme };
        await ShowShellSheetAsync(form);
        await form.SettledAsync();
        reportDraft = form.Sent || form.Typed.IsEmpty ? null : form.Typed;
        bool save = form.SaveReport;
        if (form.UseGitHub)
        {
            var dialog = new ProblemReportDialog(report) { XamlRoot = ownerRoot, RequestedTheme = DialogTheme };
            var result = await ShowShellSheetAsync(dialog);
            save = dialog.SaveReport;
            if (result == ContentDialogResult.Primary)
                await OpenAsync(report.IssueUrl);
        }
        if (save)
            await SaveProblemReportAsync(ownerRoot);
    }

    /// Save Problem Report…, over Settings when it was asked for there.
    internal async Task SaveProblemReportAsync(XamlRoot? ownerRoot = null)
    {
        ownerRoot ??= DialogRoot;
        var owner = settingsWindow is { } settings && ReferenceEquals(settings.DialogRoot, ownerRoot) ? settings.AppWindow.Id : AppWindow.Id;
        string release = session.Version + (session.Build.Length == 0 ? "" : $" ({session.Build})");
        var dialog = new ProblemReportSaveDialog($"CoD2 Unbound {release}", owner, session.ReadProblemReportInputAsync)
        {
            XamlRoot = ownerRoot, RequestedTheme = DialogTheme
        };
        await ShowShellSheetAsync(dialog);
        await dialog.SettledAsync();
    }
}
