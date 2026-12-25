using System.Collections.Immutable;
using System.Globalization;
using CoD2Unbound.Core;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using static CoD2Unbound.Windows.Views.PagePresentation;

namespace CoD2Unbound.Windows.Views;

internal sealed class ReleaseNotesDialog : ContentDialog
{
    internal ReleaseNotesDialog(MainWindow shell, string version, string current, ReleaseOffer? offer,
        ImmutableArray<ReleaseNoteItem> notes, Uri link, UpdateBlock? hold, bool canInstall)
    {
        DefaultStyleKey = typeof(ContentDialog);
        XamlRoot = shell.DialogRoot;
        RequestedTheme = shell.DialogTheme;
        Resources["ContentDialogMaxWidth"] = 620d;
        Width = 620;
        Title = $"What’s new in {version}";
        this.WithSymbol("mark");
        PrimaryButtonText = offer is null ? "Done" : "Install and Relaunch";
        IsPrimaryButtonEnabled = offer is null || canInstall;
        CloseButtonText = offer is null ? "" : "Later";
        DefaultButton = ContentDialogButton.Primary;

        string introduction = offer is not null
            ? $"You have {current}. This update is {Math.Round(offer.Archive.Size / 1048576d).ToString(CultureInfo.CurrentCulture)} MB."
            : version == current ? "The changes in the version you have." : $"The changes in CoD2 Unbound {version}.";
        var rows = new StackPanel { Spacing = 12 };
        string group = "";
        foreach (var note in notes.Take(offer is null ? 6 : 12))
        {
            var words = new StackPanel { Spacing = 2 };
            words.Children.Add(new TextBlock { Text = note.Title, TextWrapping = TextWrapping.Wrap,
                FontWeight = Microsoft.UI.Text.FontWeights.SemiBold });
            if (note.Detail.Length != 0)
                words.Children.Add(Body(note.Detail));
            // The name of a group (“Custom maps and mods”) stands over its changes; a kind (New, Fixed) beside each.
            bool kind = ReleaseNotes.IsKind(note.Tag);
            if (offer is not null && !kind && note.Tag != group && note.Tag.Length != 0)
                rows.Children.Add(new TextBlock { Text = note.Tag, Style = StyleFor("GroupLabelText"), TextWrapping = TextWrapping.Wrap });
            group = note.Tag;
            if (offer is null || !kind)
                rows.Children.Add(words);
            else
            {
                var row = Columns(12, new GridLength(72), new GridLength(1, GridUnitType.Star));
                Put(row, 0, new TextBlock { Text = note.Tag, Style = StyleFor("MonoCaption") });
                Put(row, 1, words);
                rows.Children.Add(row);
            }
        }
        if (rows.Children.Count == 0)
            rows.Children.Add(Caption("Release notes aren’t available here yet."));
        // The list gives way to what stands under it, so that a low window still shows why an update can't be installed.
        var panel = new Grid { RowSpacing = 12 };
        Add(Body(introduction), GridLength.Auto);
        Add(new ScrollViewer
        {
            MaxHeight = Math.Clamp(XamlRoot.Size.Height - 380, 96, 320), Content = rows, VerticalScrollBarVisibility = ScrollBarVisibility.Auto
        }, new GridLength(1, GridUnitType.Star));
        if (offer is not null && hold is { } blocker)
            Add(Caption(blocker == UpdateBlock.GameRunning
                ? "Close Call of Duty 2 to install. The update replaces the launcher, so it can’t run while you play."
                : "Stop your hosted servers to install the update."), GridLength.Auto);
        Add(new HyperlinkButton { Content = offer is null ? "Release notes" : "Full release notes", NavigateUri = link }, GridLength.Auto);
        Content = panel;

        void Add(FrameworkElement part, GridLength height)
        {
            Grid.SetRow(part, panel.RowDefinitions.Count);
            panel.RowDefinitions.Add(new() { Height = height });
            panel.Children.Add(part);
        }
    }
}
