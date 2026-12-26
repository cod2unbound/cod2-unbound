using System.Collections.Immutable;
using CoD2Unbound.Core;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Documents;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using Windows.System;

using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

/// <summary>Demos: what the rows say about each recording, and the page of the one that is open.</summary>
public sealed partial class LibraryPage
{
    private MediaFile? openRecording;
    private CancellationTokenSource? reading;
    // The row whose Watch started the game: the button is off while the game runs, so the keyboard loses its place.
    private string? watchedRow;

    private void PrepareRecording()
    {
        Recording.HighContrast = () => shell.IsHighContrast;
        Recording.Watch = time => openRecording is { } file ? shell.RunAsync(() => WatchAsync(file.Name, time)) : Task.CompletedTask;
        Recording.Back = LeaveRecording;
        Recording.ReadPlaces = stop => openRecording is { } file
            ? session.RecordingReader.ReadPlacesAsync(files.Existing(MediaKind.Demo, file.Name), stop) : Task.FromResult<RecordingAnswer?>(null);
        Recording.ReadPlan = session.ReadMapPlanAsync;
        Recording.ShowMenu = anchor =>
        {
            if (OpenRow() is { } row)
                ShowFileMenu(row, anchor);
        };
    }

    private MediaRow? OpenRow() => openRecording is { } file
        ? new(MediaKind.Demo, file, MediaFacts.From(file, TimeZoneInfo.Local), !session.Game.State.Running, session.RecordingRows.Of(file)) : null;

    private void OpenRecording(MediaFile file)
    {
        openRecording = file;
        Notice.IsOpen = RecycleNotice.IsOpen = false;
        recycled = null;
        Render();
        _ = ReadRecordingAsync(file);
    }

    /// <summary>Back to the list, on the row the page belonged to.</summary>
    private void LeaveRecording()
    {
        if (openRecording is not { } file)
            return;
        CloseRecording();
        Render();
        SelectMedia(file.Name);
    }

    private void CloseRecording()
    {
        openRecording = null;
        StopReading();
    }

    /// <summary>Leaving the page ends the program that reads for it.</summary>
    private void StopReading()
    {
        reading?.Cancel();
        reading = null;
        Recording.StopReading();
    }

    /// <summary>After the game the page is as it was, with the keyboard on what was used to watch.</summary>
    private void ReturnFromWatching()
    {
        string? row = watchedRow;
        watchedRow = null;
        if (ShowingMatches || CurrentKind != MediaKind.Demo)
            return;
        if (openRecording is not null)
            Recording.ReturnFromWatching();
        else if (row is not null && filesInView.Any(item => item.Name == row))
            SelectMedia(row);
    }

    private void ShowRecordingPage(bool shown)
    {
        Recording.Visibility = IsVisible(shown);
        SectionHeader.Visibility = IsVisible(!shown);
        if (!shown)
            return;
        Search.Visibility = Visibility.Collapsed;
        MatchTable.Visibility = ScreenshotGallery.Visibility = FileTable.Visibility = Empty.Visibility = Visibility.Collapsed;
    }

    /// <summary>The open recording after the list was read again: still there, renamed, changed or gone.</summary>
    private void FollowRecording(ImmutableArray<MediaFile> all, bool canPlay)
    {
        if (openRecording is not { } open)
            return;
        Recording.AllowWatching(canPlay);
        if (all.Contains(open))
            return;
        if (all.FirstOrDefault(file => file.Name == open.Name) is { } changed)
        {
            openRecording = changed;
            _ = ReadRecordingAsync(changed);
        }
        else if (all.FirstOrDefault(file => file.Bytes == open.Bytes && file.Modified == open.Modified) is { } renamed)
        {
            openRecording = renamed;
            // What is being read belongs to the old name.
            if (Recording.Shown == RecordingState.Loading)
                _ = ReadRecordingAsync(renamed);
            else
                Recording.Rename(renamed);
        }
        else
        {
            CloseRecording();
            ShowRecordingPage(false);
            Search.Visibility = Visibility.Visible;
        }
    }

    private async Task ReadRecordingAsync(MediaFile file)
    {
        StopReading();
        using var stop = new CancellationTokenSource();
        reading = stop;
        var header = session.RecordingRows.Of(file);
        Recording.AllowWatching(!session.Game.State.Running);
        Recording.Show(file, header, new(RecordingState.Loading), previews);
        // Nothing on the page takes the focus before its first layout.
        UpdateLayout();
        Recording.FocusContent();
        RecordingAnswer? answer = null;
        try { answer = await session.RecordingReader.ReadAsync(files.Existing(MediaKind.Demo, file.Name), header: false, stop.Token); }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
        var result = stop.IsCancellationRequested ? null : await Task.Run(() => RecordingReading.From(answer));
        if (stop.IsCancellationRequested || result is null)
            return;
        reading = null;
        bool focused = HasFocus();
        Recording.Show(file, session.RecordingRows.Of(file) ?? header, result, previews);
        // The lists take the keyboard unless the player has gone on to something else.
        if (focused)
        {
            UpdateLayout();
            Recording.FocusContent();
        }
    }

    /// <summary>The keyboard is in the recording's page, or nowhere.</summary>
    private bool HasFocus()
    {
        if (XamlRoot is not { } root || FocusManager.GetFocusedElement(root) is not DependencyObject focus)
            return true;
        for (var element = focus; element is not null; element = VisualTreeHelper.GetParent(element))
            if (ReferenceEquals(element, Recording))
                return true;
        return false;
    }

    private async Task OnRecordingKeyAsync(KeyRoutedEventArgs args)
    {
        if (OpenRow() is not { } row)
            return;
        bool control = KeyPressed(VirtualKey.Control), shift = KeyPressed(VirtualKey.Shift), alt = KeyPressed(VirtualKey.Menu);
        if ((args.Key, control, shift, alt) is (VirtualKey.Escape, false, false, false) or (VirtualKey.Left, false, false, true))
        {
            args.Handled = true;
            // From one player to all of them first.
            if (!Recording.ClosePlayer())
                LeaveRecording();
            return;
        }
        Func<Task>? action = (args.Key, control, shift, alt) switch
        {
            (VirtualKey.F2, false, false, false) => () => RenameAsync(row),
            (VirtualKey.Delete, false, false, false) => () => RecycleAsync(row),
            (VirtualKey.C, true, false, false) => () => CopyMediaAsync(row),
            _ => null
        };
        if (action is null)
            return;
        args.Handled = true;
        await shell.RunAsync(action);
    }

    private async Task SaveStatisticsAsync(MediaRow row)
    {
        if (Recording.Statistics is not { } open)
            return;
        await new RecordingSaveDialog(open.Reading, open.Page, row.Name, shell.AppWindow.Id) { XamlRoot = XamlRoot, RequestedTheme = shell.DialogTheme }.ShowSheetAsync();
    }

    // The rows

    // The columns are as wide as their words; the headings follow the rows.
    private void OnDemoColumnSized(object sender, SizeChangedEventArgs args)
    {
        if (sender is FrameworkElement { Tag: string column } cell)
            DemoHeadings.ColumnDefinitions[int.Parse(column, System.Globalization.CultureInfo.InvariantCulture)].Width = new(Math.Max(cell.ActualWidth, cell.MinWidth));
    }

    private void OnRecordingRowsChanged()
    {
        foreach (var row in filesInView)
            if (row.Learn(session.RecordingRows.Of(row.File)) &&
                Files.ContainerFromItem(row) is ListViewItem { ContentTemplateRoot: Grid grid })
            {
                AutomationProperties.SetName(grid, row.DemoName);
                if (grid.FindName("DemoFacts") is TextBlock facts)
                    ShowDemoFacts(facts);
                if (grid.FindName("DemoArt") is Image art)
                    ShowDemoArt(art);
            }
    }

    private void OnDemoFactsLoaded(object sender, RoutedEventArgs args) => ShowDemoFacts((TextBlock)sender);
    private void OnDemoFactsChanged(FrameworkElement sender, DataContextChangedEventArgs args) => ShowDemoFacts((TextBlock)sender);
    private void OnDemoFactsThemeChanged(FrameworkElement sender, object args) => ShowDemoFacts((TextBlock)sender);

    /// <summary>“Toujane · Search &amp; Destroy · server”, the server in the game's colours, or what the file's name tells.</summary>
    private void ShowDemoFacts(TextBlock text)
    {
        text.Inlines.Clear();
        if (text.DataContext is not MediaRow row)
            return;
        if (row.Header is not { } header || shell.IsHighContrast)
        {
            text.Text = row.DemoDetail;
            return;
        }
        text.Inlines.Add(new Run { Text = RecordingText.Place(header.Map, header.Mode) });
        if (RecordingText.Runs(header.Server).IsEmpty)
            return;
        text.Inlines.Add(new Run { Text = " · \u2068" });
        RecordingView.AddRecordingName(text, header.Server, text.ActualTheme, contrast: false, strong: true);
        text.Inlines.Add(new Run { Text = "\u2069" });
    }
}
