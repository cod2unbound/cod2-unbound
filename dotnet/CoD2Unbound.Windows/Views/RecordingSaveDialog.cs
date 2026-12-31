using System.Runtime.InteropServices;
using System.Text;
using CoD2Unbound.Core;
using Microsoft.UI;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.Windows.Storage.Pickers;
using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

/// <summary>Save Statistics… (WebRecordingStats board, Windows): which kind of file, then Windows' own dialog for where.
/// The numbers and the file are the core's.</summary>
internal sealed class RecordingSaveDialog : ContentDialog
{
    private readonly CheckBox chat = new() { Content = "Include recorded chat" };
    private readonly ComboBox kind = new() { Items = { "Table (CSV)", "JSON" }, SelectedIndex = 0, MinWidth = 140 };
    private readonly TextBlock name = MonoCaption("");
    private readonly TextBlock problem = Caption("");
    private readonly RecordingReading reading;
    private readonly RecordingPage page;
    private readonly string recording;
    private readonly WindowId window;
    private bool saving;

    internal RecordingSaveDialog(RecordingReading reading, RecordingPage page, string recording, WindowId window)
    {
        DefaultStyleKey = typeof(ContentDialog);
        (this.reading, this.page, this.recording, this.window) = (reading, page, recording, window);
        this.WithWidth("ProblemReportSheetWidth");
        SheetPresentation.SetSheetTitle(this, "FluentDocument", RecordingExport.SheetTitle, RecordingExport.SheetMessage(page.Title));
        (PrimaryButtonText, CloseButtonText, DefaultButton) = ("Save…", "Cancel", ContentDialogButton.Primary);
        AutomationProperties.SetName(kind, "Kind of file");
        name.TextWrapping = TextWrapping.Wrap;
        problem.Visibility = Visibility.Collapsed;
        kind.SelectionChanged += (_, _) => ShowKind();
        PrimaryButtonClick += async (_, args) =>
        {
            args.Cancel = true;
            await SaveAsync();
        };
        ShowKind();
    }

    private bool Json => kind.SelectedIndex == 1;

    private void ShowKind()
    {
        problem.Visibility = Visibility.Collapsed;
        name.Text = RecordingText.Isolated(RecordingText.Clean(RecordingExport.FileName(recording, Json), 200));
        // A control has one parent; the rows are made again around it.
        (kind.Parent as Panel)?.Children.Remove(kind);
        (name.Parent as Panel)?.Children.Remove(name);
        (problem.Parent as Panel)?.Children.Remove(problem);
        (chat.Parent as Panel)?.Children.Remove(chat);
        chat.Visibility = Json ? Visibility.Visible : Visibility.Collapsed;
        var note = Caption(RecordingExport.Note);
        note.Margin = new(4, 0, 4, 0);
        this.FitSheetBody(new StackPanel
        {
            Spacing = 12,
            Children =
            {
                new Border
                {
                    Style = StyleFor("SheetFormGroup"), Padding = new(0),
                    Child = new StackPanel
                    {
                        Children =
                        {
                            SettingRow("Kind of file", Json ? RecordingExport.JsonDetail : RecordingExport.TableDetail, kind, grouped: true),
                            SettingRow("Name", null, grouped: true, below: name)
                        }
                    }
                },
                chat, note, problem
            }
        });
    }

    private async Task SaveAsync()
    {
        if (saving)
            return;
        saving = true;
        problem.Visibility = Visibility.Collapsed;
        try
        {
            bool json = Json, includeChat = chat.IsChecked == true;
            string extension = json ? ".json" : ".csv";
            var picker = new FileSavePicker(window)
            {
                SuggestedStartLocation = PickerLocationId.DocumentsLibrary, SuggestedFileName = RecordingExport.FileName(recording, json), DefaultFileExtension = extension
            };
            picker.FileTypeChoices.Add(json ? "JSON" : "Table (CSV)", [extension]);
            if (await picker.PickSaveFileAsync() is not { } file)
                return;
            await Task.Run(() => File.WriteAllBytes(file.Path, new UTF8Encoding(false).GetBytes(json ? RecordingExport.Json(reading, page, recording, includeChat) : RecordingExport.Table(page))));
            Hide();
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or COMException)
        {
            StartupTrace.Mark($"recording statistics failed kind={error.GetType().Name} code=0x{error.HResult:X8}");
            problem.Text = "The statistics couldn’t be saved there. Choose another folder, then try again.";
            problem.Visibility = Visibility.Visible;
            Announce(this, problem.Text, "RecordingStatistics", AutomationNotificationKind.ActionAborted);
        }
        finally { saving = false; }
    }
}
