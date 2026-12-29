using CoD2Unbound.Core;
using CoD2Unbound.Windows.Platform;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

/// Report a Problem: a form that becomes a public issue on GitHub without an account, with the words of the browser's
/// page and the Mac's sheet. The rules and the sending are the core's.
internal sealed class PlayerReportDialog : ContentDialog
{
    private enum Stage { Form, Preview, Sent }

    private readonly PlayerReportSender sender;
    private readonly CancellationTokenSource closed = new();
    private readonly Dictionary<ReportWords, (TextBox Box, TextBlock Note, StackPanel Problem)> texts = [];
    private readonly StackPanel form = new() { Spacing = 14, Padding = new Thickness(0, 0, 14, 0) };
    private readonly ScrollViewer formView;
    private readonly ProgressBar progress = new() { IsIndeterminate = true };
    private readonly InfoBar notice = new() { IsClosable = false, Severity = InfoBarSeverity.Error };
    private Stage stage;
    private bool sending;
    private Task work = Task.CompletedTask;
    private PlayerReport? shown;
    private Uri? issue;

    internal PlayerReportDialog(PlayerReport draft, IReadOnlyDictionary<ReportFact, string> facts, PlayerReportSender sender, string? lastProblem = null)
    {
        DefaultStyleKey = typeof(ContentDialog);
        DefaultButton = ContentDialogButton.Primary;
        this.WithWidth("ProblemReportSheetWidth");
        (this.sender, Typed) = (sender, draft);

        if (lastProblem is not null)
            form.Children.Add(new TextBlock { Text = lastProblem, IsTextSelectionEnabled = true, TextWrapping = TextWrapping.Wrap });
        AddText(ReportWords.What, 84);
        AddText(ReportWords.Before, 64);
        AddText(ReportWords.Expected, 64);
        var choices = new StackPanel();
        choices.Children.Add(SettingRow("Where", null, Choice("Where", Enum.GetValues<ReportPlace>().Select(place => (place, PlayerReport.Title(place))), draft.Place,
            place => Typed = Typed with { Place = place }), grouped: true));
        choices.Children.Add(new Border { Style = StyleFor("CardDivider"), Height = 1 });
        choices.Children.Add(SettingRow("How often", null, Choice("How often", Enum.GetValues<ReportOften>().Select(often => (often, often.ToString())), draft.Often,
            often => Typed = Typed with { Often = often }), grouped: true));
        form.Children.Add(new Border { Style = StyleFor("GroupCard"), Child = choices });

        var details = new StackPanel();
        details.Children.Add(Heading("Sent with it. Clear what you want to leave out."));
        foreach (var (fact, text) in facts.OrderBy(row => row.Key))
        {
            var box = new CheckBox
            {
                Content = new TextBlock { Text = fact switch { ReportFact.App => $"CoD2 Unbound {text}", ReportFact.Window => $"Picture {text}", _ => text }, TextWrapping = TextWrapping.Wrap },
                IsChecked = draft.Facts.ContainsKey(fact)
            };
            AutomationProperties.SetName(box, ((TextBlock)box.Content).Text);
            AutomationProperties.SetAutomationId(box, $"PlayerReport{fact}");
            box.Checked += (_, _) => Typed = Typed with { Facts = Typed.Facts.SetItem(fact, text) };
            box.Unchecked += (_, _) => Typed = Typed with { Facts = Typed.Facts.Remove(fact) };
            details.Children.Add(box);
        }
        form.Children.Add(details);
        form.Children.Add(Reported());
        AutomationProperties.SetName(progress, "Sending your report");
        form.Children.Add(notice);
        form.Children.Add(Caption(PlayerReport.PrivacyNote));
        formView = Scroll(form);

        Opened += async (_, _) =>
        {
            Fit(formView);
            texts[ReportWords.What].Box.Focus(FocusState.Programmatic);
            // Nothing written yet: the way that works is shown at once. Otherwise what was written stays.
            try
            {
                if (await sender.OpenAsync(closed.Token) == PlayerReportRefusal.Off && !closed.IsCancellationRequested && !sending && Typed.IsEmpty)
                {
                    UseGitHub = true;
                    Hide();
                }
            }
            catch (OperationCanceledException) { }
        };
        Closing += (_, args) =>
        {
            // What is on its way can't be called back; the answer comes within seconds.
            if (sending || (stage == Stage.Preview && args.Result == ContentDialogResult.None))
            {
                args.Cancel = true;
                if (!sending)
                    ShowForm();
                return;
            }
            closed.Cancel();
        };
        PrimaryButtonClick += (_, args) =>
        {
            if (stage == Stage.Sent)
                return;
            args.Cancel = true;
            if (!sending && (stage == Stage.Preview ? shown : Checked()) is { } report)
                work = SendAsync(report);
        };
        SecondaryButtonClick += (_, args) =>
        {
            args.Cancel = true;
            if (sending)
                return;
            if (stage == Stage.Sent)
            {
                ProblemReportDialog.CopyText(issue!.AbsoluteUri);
                SecondaryButtonText = "Copied";
                Announce("Copied");
            }
            else if (Checked() is { } report)
                ShowPreview(report);
        };
        ShowForm();
    }

    /// What was typed, kept for the next time when the dialog is closed without sending.
    internal PlayerReport Typed { get; private set; }
    internal bool Sent => stage == Stage.Sent;
    /// The form takes no reports and nothing was typed: the caller shows GitHub's way next.
    internal bool UseGitHub { get; private set; }
    /// Save Problem Report… was chosen: the caller shows that dialog next.
    internal bool SaveReport { get; private set; }
    /// Ends once the answer to a report that was sent is shown.
    internal Task SettledAsync() => work;
    /// Something would be lost if the launcher closed now.
    internal bool HasUnsent => sending || (!Sent && (Typed.What.Length > 0 || Typed.Before.Length > 0 || Typed.Expected.Length > 0));

    private void AddText(ReportWords words, double height)
    {
        var box = new TextBox { AcceptsReturn = true, TextWrapping = TextWrapping.Wrap, MinHeight = height, MaxHeight = 160, Text = Typed[words] };
        ScrollViewer.SetVerticalScrollBarVisibility(box, ScrollBarVisibility.Auto);
        AutomationProperties.SetName(box, PlayerReport.Title(words));
        AutomationProperties.SetAutomationId(box, $"PlayerReport{words}");
        var note = Caption(PlayerReport.Note(words, Typed[words]));
        var problem = IconLabel(SystemIcon("SystemWarning", 14), "");
        problem.Visibility = Visibility.Collapsed;
        problem.Loaded += (_, _) => Paint();
        problem.ActualThemeChanged += (_, _) => Paint();
        box.TextChanged += (_, _) =>
        {
            Typed = Typed.With(words, box.Text);
            note.Text = PlayerReport.Note(words, box.Text);
            problem.Visibility = Visibility.Collapsed;
        };
        var heading = Columns(12, new GridLength(1, GridUnitType.Star), GridLength.Auto);
        Put(heading, 0, Heading(PlayerReport.Title(words)));
        Put(heading, 1, note);
        texts[words] = (box, note, problem);
        form.Children.Add(new StackPanel { Spacing = 6, Children = { heading, box, problem } });

        void Paint()
        {
            var brush = ThemeBrush("negative", ActualTheme, new global::Windows.UI.ViewManagement.AccessibilitySettings().HighContrast);
            foreach (var part in problem.Children)
                if (part is TextBlock said)
                    (said.Foreground, said.FontWeight) = (brush, Microsoft.UI.Text.FontWeights.SemiBold);
                else if (part is FontIcon sign)
                    sign.Foreground = brush;
        }
    }

    private static TextBlock Heading(string text) => new() { Text = text, TextWrapping = TextWrapping.Wrap, Style = StyleFor("BodyStrongTextBlockStyle") };

    private static ComboBox Choice<T>(string name, IEnumerable<(T Value, string Title)> options, T? selected, Action<T?> choose) where T : struct, Enum
    {
        var box = new ComboBox { MinWidth = 180 };
        box.Items.Add(new ComboBoxItem { Content = "Not sure" });
        box.SelectedIndex = 0;
        foreach (var (value, title) in options)
        {
            var item = new ComboBoxItem { Content = title, Tag = value };
            box.Items.Add(item);
            if (Equals(selected, value))
                box.SelectedItem = item;
        }
        AutomationProperties.SetName(box, name);
        box.SelectionChanged += (_, _) => choose((box.SelectedItem as ComboBoxItem)?.Tag is T value ? value : null);
        return box;
    }

    /// Has this been reported? GitHub is asked when the button is pressed, never before.
    private Border Reported()
    {
        var said = Caption("Asks GitHub for open issues with the same words, only when you press this.");
        AutomationProperties.SetLiveSetting(said, AutomationLiveSetting.Polite);
        var found = new StackPanel();
        var look = new Button { Content = "Look on GitHub" };
        look.Click += async (_, _) =>
        {
            found.Children.Clear();
            if (string.IsNullOrWhiteSpace(Typed.What))
            {
                said.Text = "Write what happened first.";
                return;
            }
            look.IsEnabled = false;
            said.Text = "Asking GitHub…";
            try
            {
                var issues = await sender.SimilarIssuesAsync(Typed, closed.Token);
                said.Text = issues is { } list ? PlayerReportWords.Found(list.Length) : "GitHub didn’t answer. You can send your report anyway.";
                foreach (var similar in issues ?? [])
                {
                    var link = new HyperlinkButton { Content = new TextBlock { Text = similar.Title, TextWrapping = TextWrapping.Wrap }, NavigateUri = similar.Address, Margin = new Thickness(4, 0, 4, 4) };
                    AutomationProperties.SetName(link, $"Open “{similar.Title}” on GitHub");
                    found.Children.Add(link);
                }
            }
            catch (OperationCanceledException) { }
            look.IsEnabled = true;
        };
        return new Border { Style = StyleFor("GroupCard"), Child = new StackPanel { Children = { SettingRow("Has this been reported?", null, look, grouped: true, below: said), found } } };
    }

    private static ScrollViewer Scroll(UIElement content) => new()
    {
        Content = content, VerticalScrollBarVisibility = ScrollBarVisibility.Auto, HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled,
        FocusVisualMargin = new Thickness(-8, -4, -4, -4) // beside the words and the check boxes, not through them
    };

    /// The form is taller than a low window: it scrolls there, with the buttons in view.
    private void Fit(ScrollViewer view)
    {
        view.MaxHeight = Math.Clamp((XamlRoot?.Size.Height ?? 720) - 270, 160, 560);
        this.FitSheetBody(view);
    }

    /// The cleaned report, or null with what is wrong shown beside its text.
    private PlayerReport? Checked()
    {
        var (report, problems) = Typed.Cleaned();
        foreach (var (words, (_, _, problem)) in texts)
        {
            string text = problems.GetValueOrDefault(words, "");
            problem.Children.OfType<TextBlock>().First().Text = text;
            problem.Visibility = IsVisible(text.Length > 0);
        }
        if (problems.IsEmpty)
            return report;
        texts[problems.Keys.Min()].Box.Focus(FocusState.Programmatic);
        Announce(problems[problems.Keys.Min()]);
        return null;
    }

    private void ShowForm()
    {
        stage = Stage.Form;
        SheetPresentation.SetSheetTitle(this, "SystemBug", "Report a problem",
            "It becomes a public issue on GitHub, where the project works on it. You need no account, and it doesn’t say who you are.");
        PrimaryButtonText = "Send Report";
        SecondaryButtonText = "See What’s Public";
        CloseButtonText = "Cancel";
        Fit(formView);
    }

    private void ShowPreview(PlayerReport report)
    {
        (stage, shown) = (Stage.Preview, report);
        SheetPresentation.SetSheetTitle(this, "FluentEye", "What becomes public", "This is the whole issue. Everybody can read it, and it can’t be taken back from here.");
        PrimaryButtonText = "Send Report";
        SecondaryButtonText = "";
        CloseButtonText = "Back";
        var publicIssue = report.Issue();
        var body = new StackPanel { Spacing = 12, Children = { Selectable(publicIssue.Title, "CardTitle"), Selectable(publicIssue.Intro, "SecondaryText") } };
        foreach (var (title, text) in publicIssue.Parts)
            body.Children.Add(new StackPanel
            {
                Spacing = 6,
                Children = { Heading(title), new Border { Style = StyleFor("FieldCard"), Padding = new Thickness(12, 10, 12, 10), Child = Selectable(text, "MonoCaption") } }
            });
        var view = Scroll(new Border { Style = StyleFor("GroupCard"), Padding = new Thickness(16), Margin = new Thickness(0, 0, 14, 0), Child = body });
        Fit(view);
        // The button that was pressed is gone. Here the arrow keys scroll; on Back the main button would lose its colour.
        view.IsTabStop = true;
        view.UpdateLayout();
        view.Focus(FocusState.Programmatic);

        static TextBlock Selectable(string text, string style) =>
            new() { Text = text, Style = StyleFor(style), TextWrapping = TextWrapping.Wrap, IsTextSelectionEnabled = true };
    }

    private async Task SendAsync(PlayerReport report)
    {
        sending = true;
        notice.IsOpen = false;
        if (stage == Stage.Preview)
            ShowForm();
        // The bar stands where the answer will.
        form.Children.Insert(form.Children.IndexOf(notice), progress);
        // With every control off, the keyboard would go to the window behind the sheet.
        formView.IsTabStop = true;
        formView.UpdateLayout();
        formView.Focus(FocusState.Programmatic);
        SetEnabled(false);
        PrimaryButtonText = "Sending…";
        IsPrimaryButtonEnabled = false;
        SecondaryButtonText = CloseButtonText = "";
        formView.UpdateLayout();
        formView.ChangeView(null, formView.ScrollableHeight, null);
        Announce("Sending…");

        (Uri? Issue, PlayerReportRefusal Why) answer;
        try { answer = await sender.SendAsync(report, closed.Token); }
        catch (OperationCanceledException) { return; }

        sending = false;
        form.Children.Remove(progress);
        SetEnabled(true);
        IsPrimaryButtonEnabled = true;
        if (answer.Issue is { } address)
        {
            ShowSent(address);
            return;
        }
        ShowForm();
        if (PlayerReportWords.CanRetry(answer.Why))
            PrimaryButtonText = "Try Again";
        ShowRefusal(report, answer.Why);
    }

    private void SetEnabled(bool enabled)
    {
        foreach (var child in form.Children.OfType<FrameworkElement>())
            foreach (var control in Controls(child))
                control.IsEnabled = enabled;

        static IEnumerable<Control> Controls(UIElement element) => element switch
        {
            Control control => [control],
            Panel panel => panel.Children.SelectMany(Controls),
            Border { Child: { } child } => Controls(child),
            _ => []
        };
    }

    private void ShowRefusal(PlayerReport report, PlayerReportRefusal why)
    {
        var (address, whole) = report.GitHubForm();
        notice.Title = PlayerReportWords.Title(why);
        notice.Message = PlayerReportWords.Text(why) + (whole ? "" : " Your text is too long to be filled in on GitHub. Copy it first.");
        var open = new Button { Content = "Open GitHub" };
        open.Click += async (_, _) => await OpenAsync(address);
        notice.ActionButton = open;
        notice.Content = null;
        if (!whole)
        {
            var copy = new Button { Content = "Copy Text", Margin = new Thickness(0, 0, 0, 12) };
            copy.Click += (_, _) =>
            {
                ProblemReportDialog.CopyText(report.Written());
                copy.Content = "Copied";
            };
            notice.Content = copy;
        }
        notice.IsOpen = true;
        formView.UpdateLayout();
        formView.ChangeView(null, formView.ScrollableHeight, null);
        Announce(notice.Title);
    }

    private void ShowSent(Uri address)
    {
        (stage, issue) = (Stage.Sent, address);
        SheetPresentation.SetSheetTitle(this, "FluentCheckCircle", "Thank you. Your report is on GitHub",
            "Keep the link: answers and questions appear there, and CoD2 Unbound can’t tell you about them.", SheetPresentation.Tone.Positive);
        PrimaryButtonText = "Done";
        SecondaryButtonText = "Copy Link";
        CloseButtonText = "";
        var text = MonoCaption(address.AbsoluteUri);
        text.TextWrapping = TextWrapping.Wrap;
        text.IsTextSelectionEnabled = true;
        AutomationProperties.SetName(text, $"Your report: {address.AbsoluteUri}");
        var save = new Button { Content = ProblemReportWords.Action };
        save.Click += (_, _) =>
        {
            SaveReport = true;
            Hide();
        };
        var link = new HyperlinkButton { Content = "Open on GitHub", NavigateUri = address, Padding = new Thickness(0, 4, 0, 4) };
        link.Loaded += (_, _) => link.Focus(FocusState.Programmatic);
        this.FitSheetBody(new StackPanel
        {
            Spacing = 12,
            Children =
            {
                new Border { Style = StyleFor("FieldCard"), Child = text }, link,
                new Border { Style = StyleFor("GroupCard"), Child = SettingRow("Keep the logs too",
                    "Somebody may ask in the issue for a saved problem report: one file with the logs, names and passwords blanked.", save, grouped: true) }
            }
        });
        Announce("Your report is on GitHub.");
    }

    private void Announce(string message) => PagePresentation.Announce(this, message, "PlayerReport", AutomationNotificationKind.ActionCompleted);

    internal static PlayerReportSender CreateSender()
    {
#if UPDATE_FIXTURES
        // A fixture build must never post to the live service.
        var fixture = Uri.TryCreate(Environment.GetEnvironmentVariable("COD2_REPORT_URL"), UriKind.Absolute, out var given) && given.Host == "127.0.0.1"
            ? given : new Uri("http://127.0.0.1:9");
        return new(fixture, new Uri(fixture, "/search"));
#else
        return new();
#endif
    }
}
