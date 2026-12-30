using System.Runtime.InteropServices;
using CoD2Unbound.Core;
using static Gtk;
namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    [DllImport("libgdk-3.so.0")] static extern int gdk_event_get_state(nint ev, out uint state);
    [DllImport("libgtk-3.so.0")] static extern nint gtk_window_get_focus(nint window);
    [DllImport("libgtk-3.so.0")] static extern void gtk_window_fullscreen(nint window);
    [DllImport("libgtk-3.so.0")] static extern void gtk_window_unfullscreen(nint window);
    [DllImport("libgtk-3.so.0")] static extern void gtk_window_iconify(nint window);
    [DllImport("libgtk-3.so.0")] static extern void gtk_window_deiconify(nint window);
    [DllImport("libgtk-3.so.0")] static extern void gtk_widget_hide(nint widget);
    [DllImport("libgobject-2.0.so.0")] static extern nint g_type_name_from_instance(nint instance);
    [DllImport("libgtk-3.so.0")] static extern void gtk_widget_grab_focus(nint widget);
    readonly HashSet<nint> inputs=[];
    readonly HashSet<ushort> pressed=[];
    bool showHelp,jumpOpen,hostedMenu,fullscreen;
    readonly LinuxGameWindow gameWindow = new();
    readonly string? displayType = Marshal.PtrToStringUTF8(g_type_name_from_instance(gdk_display_get_default()));
    string jumpText="";
    nint searchBox,jumpBox;
    LinuxPage? lastPage;

    void InstallCommands()
    {
        On(win,"key-press-event",(CloseCallback)KeyPress,true);
        On(win,"key-release-event",(CloseCallback)((_,ev,_)=>{
            if(gdk_event_get_keycode(ev,out ushort code)!=0)pressed.Remove(code);
            return 0;
        }),true);
        On(win,"focus-out-event",(CloseCallback)((_,_,_)=>{pressed.Clear();return 0;}),true);
    }
    int KeyPress(nint window,nint ev,nint unused)
    {
        if(working||closed||gdk_event_get_keyval(ev,out uint key)==0||gdk_event_get_state(ev,out uint state)==0)return 0;
        string? symbol=Marshal.PtrToStringUTF8(gdk_keyval_name(key));
        if(symbol is null || (state&(0x40|0x80|0x1C000000))!=0) return 0;
        if(symbol=="F4" && (state&13)==8)
        {
            Queue(CloseAsync);
            return 1;
        }
        if(symbol=="Escape"&&(jumpOpen||showHelp))
        {
            showHelp=jumpOpen=hostedMenu=false;Invalidate();return 1;
        }
        if(jumpOpen && gtk_window_get_focus(win)==jumpBox && symbol is "Down" or "Up")
        {
            jump.Move(symbol=="Down");
            ShowResults();
            return 1;
        }
        if(jumpOpen && gtk_window_get_focus(win)==jumpBox && symbol is "Return" or "KP_Enter" && (state&4)!=0)
            return 1;
        if(!app.Ready||launcher.Desktop.Review!=null)return 0;
        if(!jumpOpen && !showHelp && !PlayerOpen && launcher.Desktop.Page==LinuxPage.Library &&
            !inputs.Contains(gtk_window_get_focus(win)) && (RecordingMapKey(symbol,state,ev) || LibraryKey(symbol,state))) return 1;
        var command=LinuxShortcuts.Resolve(symbol,(state&4)!=0,(state&1)!=0,(state&8)!=0,
            inputs.Contains(gtk_window_get_focus(win)),hostedMenu,Enabled);
        if(!command.HasValue)return 0;
        if(gdk_event_get_keycode(ev,out ushort code)==0||pressed.Add(code))
        {
            if(command==ShellCommand.Find && searchBox!=0)gtk_widget_grab_focus(searchBox);
            else Queue(()=>Execute(command.Value));
        }
        return 1;
    }
    bool Enabled(ShellCommand action)
    {
        if(LinuxShortcuts.Page(action)!=null)return true;
        if(PlayerOpen)return action==ShellCommand.Close;
        bool browsing=launcher.Desktop.Page==LinuxPage.Servers && launcher.Servers.Scope!=ServerScope.Hosting;
        return action switch
        {
            ShellCommand.Launch=>!launcher.Game.Running,
            ShellCommand.RejoinLastServer=>!launcher.Game.Running && launcher.Servers.Library.Recent.FirstOrDefault() is {} last && ServerAllowed(last),
            ShellCommand.ToggleSidebar or ShellCommand.Jump or ShellCommand.ShortcutHelp or ShellCommand.FullScreen or
            ShellCommand.Close or ShellCommand.Connect or ShellCommand.Help=>true,
            ShellCommand.RefreshServers=>browsing||launcher.Desktop.Page!=LinuxPage.Servers,
            ShellCommand.FilterServers=>browsing,
            ShellCommand.Favorite or ShellCommand.CopyAddress=>browsing&&VisibleSelection!=null,
            ShellCommand.JoinSelectedServer=>browsing&&VisibleSelection is {} target&&ServerAllowed(target)&&
                serverPolling==null&&!launcher.Servers.Refreshing,
            ShellCommand.Find=>(searchBox!=0||ShowsLoadout)&&!jumpOpen&&!showHelp,
            ShellCommand.Import or ShellCommand.Paste=>!launcher.Game.Running && failedSetting==null,
            ShellCommand.Checkup or ShellCommand.History=>configStudio?.State.Current!=null && failedSetting==null,
            ShellCommand.GameDataFolder=>app.Setup.DataPath.Length!=0,
            ShellCommand.MyFilesFolder or ShellCommand.LogsFolder or ShellCommand.CheckUpdates or
                ShellCommand.ReleaseNotes or ShellCommand.ReportProblem=>true,
            ShellCommand.ClearRecent=>!launcher.Servers.Library.Recent.IsEmpty,
            ShellCommand.ContextMenu or ShellCommand.ExportHostedServer or ShellCommand.RevealHostedServer or
                ShellCommand.DeleteHostedServer or ShellCommand.RevealHostedExport or ShellCommand.RetryHostedExport
                =>CanRunHostedAction(action),
            ShellCommand.CloseGame=>launcher.Game.Running&&!launcher.Game.Quitting,
            _=>false
        };
    }
    async Task Execute(ShellCommand action)
    {
        showHelp=action==ShellCommand.ShortcutHelp&&!showHelp;
        jumpOpen=action==ShellCommand.Jump&&!jumpOpen;
        hostedMenu=action==ShellCommand.ContextMenu;
        jumpText="";
        jump.Update([]);
        if(LinuxShortcuts.Page(action) is {} next){Navigate(next);return;}
        switch(action)
        {
            case ShellCommand.Help:
            case ShellCommand.ReleaseNotes:
            case ShellCommand.ReportProblem:
                await SettingsPaneAsync(6);
                aboutSection=action switch
                {
                    ShellCommand.Help=>AboutSection.Help,
                    ShellCommand.ReleaseNotes=>AboutSection.Notes,
                    _=>AboutSection.Overview
                };
                settingsReportOpen=action==ShellCommand.ReportProblem;
                if (action==ShellCommand.ReleaseNotes) releaseVersion=null;
                Navigate(LinuxPage.Settings);
                break;
            case ShellCommand.CheckUpdates:
                await SettingsPaneAsync(4);
                Navigate(LinuxPage.Settings);
                break;
            case ShellCommand.GameDataFolder:await dialogs.ShowFolderAsync(app.Setup.DataPath);break;
            case ShellCommand.MyFilesFolder:await dialogs.ShowFolderAsync(app.Home);break;
            case ShellCommand.LogsFolder:await dialogs.ShowFolderAsync(Path.Join(app.Folders.State.Root,"logs"));break;
            case ShellCommand.ClearRecent:await ClearRecentAsync();break;
            case ShellCommand.Launch:await LaunchAsync();break;
            case ShellCommand.RejoinLastServer:await ServerJoinAsync(launcher.Servers.Library.Recent.First());break;
            case ShellCommand.CloseGame:if(launcher.Game.Running)await LaunchAsync();break;
            case ShellCommand.Close:await CloseAsync();break;
            case ShellCommand.FullScreen:
                if(fullscreen)gtk_window_unfullscreen(win);else gtk_window_fullscreen(win);
                fullscreen=!fullscreen;break;
            case ShellCommand.ToggleSidebar:launcher.Desktop.ToggleSidebar();break;
            case ShellCommand.Connect:ServerScopeChanged(ServerScope.All);serverConnect=true;Navigate(LinuxPage.Servers);break;
            case ShellCommand.FilterServers:serverFilters=!serverFilters;break;
            case ShellCommand.RefreshServers:
                if(launcher.Desktop.Page!=LinuxPage.Servers)
                {
                    if(!await LeaveAdvancedBindsAsync())return;
                    if(launcher.Servers.Scope==ServerScope.Hosting)ServerScopeChanged(ServerScope.All);
                    Navigate(LinuxPage.Servers);
                }
                if(serverPolling!=null || launcher.Servers.Refreshing) ServerStopRefresh();
                else ServerBeginRefresh();
                break;
            case ShellCommand.JoinSelectedServer:if(VisibleSelection is {} rowAddress)await ServerJoinAsync(rowAddress);break;
            case ShellCommand.CopyAddress:if(VisibleSelection is {} address)await ServerCopyAsync(address);break;
            case ShellCommand.Favorite:if(VisibleSelection is {} selected)await launcher.Servers.ToggleFavoriteAsync(selected);break;
            case ShellCommand.Import:
                if(await dialogs.OpenFileAsync("Import a config",[".cfg"]) is {} path)
                    launcher.Desktop.Receive(LinuxActivation.Parse([path]));
                break;
            case ShellCommand.Paste:PasteConfig();break;
            case ShellCommand.Find:await FindInLoadoutAsync();break;
            case ShellCommand.Checkup:
            case ShellCommand.History:await OpenLoadoutToolAsync(action);break;
            case ShellCommand.ExportHostedServer:
            case ShellCommand.RevealHostedServer:
            case ShellCommand.DeleteHostedServer:
            case ShellCommand.RevealHostedExport:
            case ShellCommand.RetryHostedExport:await RunHostedActionAsync(action);break;
        }
    }
    bool focusSearch;
    nint Panel(Func<nint> body)
    {
        if(PlayerOpen||launcher.Desktop.Review!=null)jumpOpen=showHelp=hostedMenu=false;
        if(hostedMenu)
        {
            if(CanRunHostedAction(ShellCommand.ContextMenu))return HostedActionsMenu();
            hostedMenu=false;
        }
        if(showHelp)
        {
            List<nint> keys=[Row(Icon("keyboard",22),Text("Keyboard shortcuts","heading"),Space(),Button("Done",()=>Execute(ShellCommand.ShortcutHelp)))];
            foreach(var shortcut in LauncherShortcuts.All.Where(x=>Enabled(x.Command)))
                keys.Add(Row(Text(shortcut.Title),Space(),Text(shortcut.Keys,"code")));
            return Card([..keys]);
        }
        if(!jumpOpen)return body();
        return JumpPanel();
    }
    void WindowState()
    {
        var action = gameWindow.Update(launcher.Game.Running, app.Settings.HideWhilePlaying,
            displayType, gtk_window_is_active(win) != 0);
        if (action == GameWindowAction.Minimize) gtk_window_iconify(win);
        if (action is GameWindowAction.Restore or GameWindowAction.Remap)
        {
            // Wayland has no request to undo xdg_toplevel.set_minimized.
            // Present a newly mapped surface so the return notice is visible.
            if (action == GameWindowAction.Remap) gtk_widget_hide(win);
            gtk_window_deiconify(win);
            gtk_window_present(win);
        }
        if(jumpOpen&&jumpBox!=0){gtk_widget_grab_focus(jumpBox);gtk_editable_set_position(jumpBox,-1);}
        else if(focusSearch&&searchBox!=0)gtk_widget_grab_focus(searchBox);
        if (serverSearchCursor is { } cursor && searchBox != 0 && launcher.Desktop.Page == LinuxPage.Servers && !jumpOpen)
        {
            gtk_widget_grab_focus(searchBox);
            gtk_editable_set_position(searchBox, cursor);
        }
        serverSearchCursor = null;
        focusSearch=false;
        var page=launcher.Desktop.Page;
        if(lastPage!=page && page==LinuxPage.Servers && launcher.Desktop.Review==null) ServerRefreshOnOpen();
        lastPage=page;
    }
}
