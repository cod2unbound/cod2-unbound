using CoD2Unbound.Windows.ViewModels;
using Microsoft.UI.Xaml;

namespace CoD2Unbound.Windows.Views;

public sealed partial class ServersPage
{
    internal bool ShowsServerBrowser => HostingLayout.Visibility != Visibility.Visible;
    internal HostingPage? ActiveHosting => ShowsServerBrowser ? null : hosting;
    internal bool IsRefreshing => refreshing is not null;
    private ServerRow? ShortcutRow => ShowsServerBrowser ? FocusedRow() ?? ServerList.SelectedItem as ServerRow : null;
    internal bool CanRunRowShortcut => ShortcutRow is not null;
    internal bool FocusShellSearch() => ShowsServerBrowser && SearchBox.Focus(FocusState.Keyboard);
    internal void OpenShellFilters() => FilterButton.Flyout.ShowAt(FilterButton);
    internal Task JoinSelectedFromShellAsync() => ShortcutRow is { } row ? LaunchRowAsync(row) : Task.CompletedTask;
    internal Task ConnectFromShellAsync() => ShowConnectAsync();
    internal Task ToggleShellFavoriteAsync() => ShortcutRow is { } row ? ToggleFavoriteAsync(row) : Task.CompletedTask;
    internal Task CopyShellAddressAsync() => ShortcutRow is { } row ? CopyRowAddressAsync(row) : Task.CompletedTask;

}
