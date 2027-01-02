using CoD2Unbound.Core;
using System.Collections.Immutable;
using System.Runtime.InteropServices;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed partial class Window
{
    readonly LinuxLauncher launcher;
    readonly LinuxLauncherSession app;
    readonly LinuxFileDialogs dialogs = new();
    readonly GtkContext ui;
    LinuxHomeState? home;
    string homePlayer = "Player";
    LinuxDisplay? display;
    nint win, area, content, svg, titleBar;
    bool working, queued, closed, quitting, endReview;
    string notice="";
    LinuxPage? nextPage;
    string Asset(string name) => Path.Combine(AppContext.BaseDirectory, "Assets", name);

    // GTK sizes the content in logical units. The game mode may include
    // desktop panels and uses a different scale on high-density displays.
    void SetInitialSize()
    {
        const int width = 1280, height = 800;
        nint connection = gdk_display_get_default();
        nint monitor = gdk_display_get_primary_monitor(connection);
        if (monitor == 0) monitor = gdk_display_get_monitor(connection, 0);
        if (monitor != 0)
        {
            gdk_monitor_get_workarea(monitor, out var area);
            // Leave room for decorations when restoring a maximized window.
            if (area.Width > 0 && area.Height > 0 &&
                (area.Width < width + 64 || area.Height < height + 100))
            {
                gtk_window_set_default_size(win, Math.Min(width, Math.Max(1, area.Width - 64)),
                    Math.Min(height, Math.Max(1, area.Height - 100)));
                gtk_window_maximize(win);
                return;
            }
        }
        gtk_window_set_default_size(win, width, height);
    }

    Window(LinuxLauncher host,GtkContext context,ImmutableArray<LinuxDisplay> panels)
    {
        launcher=host;
        displayInventory=panels;
        display=LinuxDisplays.Selected(panels);
        app=host.Session;
        ui=context;
        win=gtk_window_new(0);
        ConfigureTheme();
        titleBar = Widget(Header(win), "skybar");
        On(titleBar, "draw", (DrawCallback)Draw, true);
        FollowDesktopEntry();
        gtk_window_set_title(win,"CoD2 Unbound");
        InstallCommands();
        gtk_window_set_position(win,1);
        SetInitialSize();
        On(win,"delete-event",(CloseCallback)((_,_,_)=>{Queue(CloseAsync);return 1;}),true);
        area=gtk_overlay_new();
        gtk_container_add(win,area);
        var art=gtk_drawing_area_new();
        On(art,"draw",(DrawCallback)Draw,true);
        gtk_container_add(area,art);
        launcher.Desktop.Notice+=Notice;
        launcher.Library.Changed+=()=>{if(launcher.Desktop.Page==LinuxPage.Library)Invalidate();};
        app.Check.Changed+=GameFilesChanged;
        launcher.Desktop.RaiseWindow+=()=>gtk_window_present(win);
        On(win,"destroy",(Click)((_,_)=>gtk_main_quit()),true);
        Source pulse=_=>{
            if(!closed && !working && app.Ready) PollUpdates();
            bool hosting = HostingDashboardVisible && launcher.Desktop.Page == LinuxPage.Servers &&
                launcher.Servers.Scope == ServerScope.Hosting && !jumpOpen && launcher.Desktop.Review == null;
            if(!closed && !working && app.Ready && (launcher.Game.Running || hosting) &&
                !inputs.Contains(gtk_window_get_focus(win)))
                Queue(async ()=>{
                    if (launcher.Game.Running) await launcher.ReconcileAsync();
                    if (hosting) await PollHosting();
                },clear:false);
            return closed?0:1;
        };
        permanent.Add(pulse);
        g_timeout_add(3000,Marshal.GetFunctionPointerForDelegate(pulse),0);
    }

    Task CloseAsync()
    {
        if (campaignRunning)
        {
            Notice("Close single-player before quitting CoD2 Unbound.");
            return Task.CompletedTask;
        }
        quitting=true;
        return Task.CompletedTask;
    }
    Task<LinuxQuitAnswer> AskQuitAsync(LinuxQuitQuestion question)
    {
        var dialog=Dialog();
        gtk_window_set_transient_for(dialog,win);
        gtk_window_set_modal(dialog,true);
        gtk_window_set_title(dialog,question.Title);
        gtk_container_add(gtk_dialog_get_content_area(dialog), Card(Row(Icon("circle-alert", 24), Text(question.Message))));
        DialogAction(dialog,"Cancel",-6);
        if(question.Secondary!=null)DialogAction(dialog,question.Secondary,2);
        Widget(DialogAction(dialog,question.Primary,1),"primary");
        gtk_dialog_set_default_response(dialog,-6);
        gtk_widget_show_all(dialog);
        int answer=gtk_dialog_run(dialog);
        gtk_widget_destroy(dialog);
        return Task.FromResult(answer switch{1=>LinuxQuitAnswer.Primary,2=>LinuxQuitAnswer.Secondary,_=>LinuxQuitAnswer.Cancel});
    }
    void CloseReview()=>endReview=true;
    void Notice(string text)=>notice=text;
    void Navigate(LinuxPage page)=>nextPage=page;
    void Invalidate()
    {
        if(queued||closed)return;
        queued=true;
        ui.Post(_=>{ queued=false; if(!working&&!closed)Queue(()=>Task.CompletedTask,false); },null);
    }
    void Queue(Func<Task> work,bool clear=true, bool keepEditorFocus = false)
    {
        if(working||closed)return;
        working=true;
        ui.Post(async _=>{
            // On Tab, focus has already moved since the previous field lost it.
            // Remember a setting name, never a GTK pointer across a rebuild.
            string? editor = null;
            if (keepEditorFocus && !closed)
            {
                nint focus = gtk_window_get_focus(win);
                editor = settingEditors.FirstOrDefault(pair => pair.Value == focus).Key;
            }
            try
            {
                if(clear)notice="";
                if(content!=0)gtk_widget_set_sensitive(content,false);
                await launcher.Desktop.RunAsync(work);
                if(quitting)
                {
                    quitting=false;
                    if(await LeavePlayerAsync() && await LeaveOptionsAsync() && await LeaveAdvancedBindsAsync() &&
                        await LeaveHostingAsync() && await LinuxQuit.RequestAsync(launcher,AskQuitAsync))
                    {
                        menus?.Cancel();
                        closed=true;
                        LeaveDiscs();
                        LibraryMapClosed();
                        await StopUpdatesAsync();
                        StopSteamWatch();
                        ServerStopRefresh();
                        CancelDirectory();
                        gtk_widget_destroy(win);
                        return;
                    }
                }
                if(endReview){endReview=false;launcher.Desktop.CloseReview();}
                if(nextPage is {} target)
                {
                    nextPage=null;
                    if(await LeavePlayerAsync() && (target==LinuxPage.Configs || await LeaveAdvancedBindsAsync()))launcher.Desktop.Navigate(target);
                }
                if(!PlayerOpen)await launcher.Desktop.OpenNextAsync();
                if(!PlayerOpen && launcher.Desktop.Page==LinuxPage.Settings && app.Settings.LastSettingsPane==1)
                    await RefreshDisplayPaneAsync();
                if(launcher.Desktop.Page==LinuxPage.Library && lastPage!=LinuxPage.Library)
                    await LibraryInitialAsync();
                if (launcher.Desktop.Page == LinuxPage.Home)
                {
                    home = await launcher.ReadHomeAsync();
                    homePlayer = "Player";
                    if (home.ActiveLoadout != null && !launcher.Game.Running)
                    {
                        var mode = home.Selected == GameEdition.Original ? ConfigDialect.Stock : ConfigDialect.Cod2x;
                        try
                        {
                            var name = await ConfigProfileStore.ReadPlayerNameAsync(app.Folders.Data, mode, preserveColors: true);
                            if (!string.IsNullOrWhiteSpace(name) && name != SetupPlayer.Unknown)
                                homePlayer = name;
                        }
                        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
                        {
                            // The player chip still opens the editor when a profile is unavailable.
                        }
                    }
                }
            }
            catch(Exception e)
            {
                Console.Error.WriteLine("Launcher action failed (" + e.GetType().Name + ").");
                Notice("This action couldn’t finish. Check your choices and try again.");
            }
            finally
            {
                working=false;
                if (!closed)
                {
                    Render();
                    if (editor != null && settingEditors.TryGetValue(editor, out var field))
                        gtk_widget_grab_focus(field);
                }
            }
        },null);
    }
    async Task LaunchAsync()
    {
        if(launcher.Game.ActiveGame is {} running)
        {
            if(await AskAsync("Close the game?","Your current game will end.","Close Game"))
                await launcher.CloseGameAsync(running);
            return;
        }
        if(!await LeaveOptionsAsync())return;
        await RunGameStartAsync(() => launcher.LaunchAsync());
    }
    nint Sidebar()
    {
        bool visible = launcher.Desktop.SidebarVisible;
        var title = visible ? "Hide sidebar" : "Show sidebar";
        var toggle = Button("", () => Execute(ShellCommand.ToggleSidebar), "quiet", icon: "panel-left");
        RecordingAccessible(toggle, title);
        gtk_widget_set_tooltip_text(toggle, title + " (Ctrl+Shift+S)");
        if (!visible)
        {
            gtk_widget_set_margin_top(toggle, 16);
            gtk_widget_set_valign(toggle, 1);
            return toggle;
        }

        nint Item(nint button)
        {
            gtk_button_set_alignment(button, 0, .5f);
            return button;
        }

        nint PageButton(ShellCommand command) => Item(Button(command.ToString(), () => Execute(command),
            !PlayerOpen && launcher.Desktop.Page == LinuxShortcuts.Page(command) ? "selected" : "quiet",
            launcher.Desktop.Review is null));

        var mark = BrandMark(36);
        var wordmark = Drawing(lightAppearance ? "wordmark-light" : "wordmark-dark", 104, 16, DrawWordmark);
        RecordingAccessible(wordmark, "CoD2 Unbound");
        var favorites = new List<nint>();
        var library = launcher.Servers.Library;
        foreach (var server in library.Cache.Where(s => library.Favorites.Contains(s.Address)).Take(3))
        {
            if (favorites.Count == 0) favorites.Add(Text("Favorites", "muted"));
            var name = QuakeColors.Plain(server.Name);
            var count = server.MaxPlayers > 0 ? $"{server.PlayerCount}/{server.MaxPlayers}" : "—";
            var shortcut = Tile(name, Box(false, 8, Widget(Icon("star-filled", 14), "gold"),
                Grow(SingleLine(name, "body")), Text(count, "muted")), () => ExecuteFavorite(server.Address),
                "quiet", !PlayerOpen && launcher.Desktop.Review is null);
            gtk_widget_set_tooltip_text(shortcut, name);
            favorites.Add(shortcut);
        }
        var brand = Box(false, 9, mark, wordmark, Space(), toggle);
        gtk_widget_set_margin_bottom(brand, 14);
        var saved = Box(true, 4, [.. favorites]);
        gtk_widget_set_margin_top(saved, 12);
        var nav = Widget(Box(true, 6, brand,
            PageButton(ShellCommand.Home), PageButton(ShellCommand.Servers),
            PageButton(ShellCommand.Library), PageButton(ShellCommand.Configs),
            Item(Button("Jump to…", () => Execute(ShellCommand.Jump), "quiet",
                !PlayerOpen && launcher.Desktop.Review is null)), saved, Space(),
            PageButton(ShellCommand.Settings), Separator(), PlayerButton(plate: true)), "sidebar");
        gtk_widget_set_size_request(nav, 210, -1);
        return nav;
    }

    async Task ExecuteFavorite(string address)
    {
        if (!await LeaveAdvancedBindsAsync()) return;
        jumpOpen = showHelp = hostedMenu = false;
        await HomeServers(ServerScope.Favorites, address);
    }

    void Render()
    {
        SyncDirectoryNavigation();
        LibraryMapClosed();
        var old=shown;
        ApplyAppearance(app.Settings.Appearance);
        inputs.Clear();
        settingEditors.Clear();
        searchBox=jumpBox=0;
        shown=[];
        arrangePage=null;
        pageWidth=0;
        if(content!=0)gtk_widget_destroy(content);
        GC.KeepAlive(old);
        var page=launcher.Desktop.Page;
        nint banner=string.IsNullOrEmpty(notice) ? gtk_box_new(0,0) :
            Widget(Row(Icon("info"), Text(notice)), "notice");
        if(page==LinuxPage.Setup)content=SetupPage(banner);
        else
        {
            nint Body()
            {
                if(launcher.Desktop.Review is LinuxActivation.Setup or LinuxActivation.Connect) return ReviewPanel();
                nint body=PlayerOpen?PlayerPanel(0):page switch
                {
                    LinuxPage.Home=>HomePage(),LinuxPage.Servers=>ServersPage(),LinuxPage.Library=>LibraryPage(),
                    LinuxPage.Configs=>ConfigsPage(),_=>SettingsPage()
                };
                return EnableFileDrop(body);
            }
            var panel = Panel(Body);
            var pageContent = Widget(notice.Length == 0 ? Stack(panel) : Stack(banner, panel), "page");
            nint main = Scroll(pageContent);
            // Do not pass a wide row’s minimum width up to the overlay.
            gtk_scrolled_window_set_policy(main, 1, 1);
            ConstrainPage(main, pageContent, page == LinuxPage.Home && !PlayerOpen && !jumpOpen && !showHelp);
            content=Box(false,0,Sidebar(),main);
        }
        gtk_overlay_add_overlay(area,content);
        gtk_widget_show_all(win);
        gtk_widget_queue_draw(titleBar);
        gtk_widget_queue_draw(area);
        WindowState();
        if(page==LinuxPage.Setup){gtk_widget_grab_default(setupDefault);gtk_window_set_focus(win,setupFocus);}
    }
}
