using CoD2Unbound.Core;
using System.Runtime.InteropServices;
using static Gtk;

namespace CoD2Unbound.Linux;

internal sealed class GtkContext : SynchronizationContext
{
    static readonly Source idle = Dispatch;
    static int Dispatch(nint data)
    {
        var handle = GCHandle.FromIntPtr(data);
        var callback = (Action)handle.Target!;
        handle.Free();
        callback();
        return 0;
    }
    public override void Post(SendOrPostCallback callback, object? state) =>
        g_idle_add(Marshal.GetFunctionPointerForDelegate(idle), GCHandle.ToIntPtr(GCHandle.Alloc((Action)(() => callback(state)))));
}

internal sealed partial class Window
{
    private readonly List<Delegate> permanent = [];
    private List<Delegate> shown = [];
    private void On(nint target,string signal,Delegate handler,bool keep=false)
    {
        (keep?permanent:shown).Add(handler);
        g_signal_connect_data(target,signal,Marshal.GetFunctionPointerForDelegate(handler),0,0,0);
    }
    static nint Widget(nint widget, string style)
    {
        gtk_widget_set_name(widget,style);
        return widget;
    }
    static nint Box(bool vertical,int gap,params nint[] children)
    {
        var box=gtk_box_new(vertical?1:0,gap);
        gtk_widget_set_vexpand(box,false);
        gtk_widget_set_hexpand(box,false);
        foreach (var child in children)
        {
            bool expand=(vertical?gtk_widget_get_vexpand(child):gtk_widget_get_hexpand(child))!=0;
            gtk_box_pack_start(box,child,expand,true,0);
        }
        return box;
    }
    static nint Stack(params nint[] children)=>Box(true,12,children);
    static nint Row(params nint[] children)=>Box(false,10,children);
    static nint Card(params nint[] children)=>Widget(Box(true,10,children),"card");
    [DllImport(Toolkit)] static extern void gtk_box_set_child_packing(nint box, nint child, bool expand, bool fill, uint padding, int pack);

    static nint SingleLine(string text, string style)
    {
        var label = Text(text, style);
        gtk_label_set_line_wrap(label, false);
        gtk_label_set_ellipsize(label, 3);
        gtk_widget_set_tooltip_text(label, text);
        return label;
    }

    [DllImport(Toolkit)] static extern void gtk_box_reorder_child(nint box, nint child, int index);

    // A horizontal box can request more than the entire window. Measure
    // the outer scroller so that shrinking below that minimum still stacks it.
    Action<int>? arrangePage;
    int pageWidth;

    // Change the orientation after allocation so GTK can negotiate heights
    // again. The command queue can replace the whole page before that idle.
    nint Adaptive(nint first, nint second, int breakpoint, int gap = 10, int? trailingWidth = null,
        bool inspectorFirst = false, Action<bool>? onLayout = null)
    {
        var box = Box(true, gap, first, second);
        if (inspectorFirst) gtk_box_reorder_child(box, second, 0);
        var page = shown;
        bool wide = false;
        void Arrange(int available)
        {
            bool columns = available >= breakpoint;
            if (columns == wide) return;
            wide = columns;
            ui.Post(_ =>
            {
                if (closed || page != shown || wide != columns) return;
                gtk_orientable_set_orientation(box, columns ? 0 : 1);
                onLayout?.Invoke(columns);
                if (inspectorFirst) gtk_box_reorder_child(box, second, columns ? 1 : 0);
                gtk_box_set_child_packing(box, second, columns && gtk_widget_get_hexpand(second) != 0, true, 0, 0);
                gtk_box_set_child_packing(box, first, columns && gtk_widget_get_hexpand(first) != 0, true, 0, 0);
                if (trailingWidth is { } width)
                    gtk_widget_set_size_request(second, columns ? width : -1, -1);
            }, null);
        }
        // A recording loads its map and transport after the first allocation.
        // Include late controls now and in every subsequent resize.
        arrangePage += Arrange;
        if (pageWidth > 0) Arrange(pageWidth);
        return box;
    }

    // A very wide desktop should not put a server name and Join two
    // thousand pixels apart. Measure the viewport, never the inset content.
    void ConstrainPage(nint viewport, nint child, bool home)
    {
        int side = 0, top = 0;
        var page = shown;
        On(viewport, "size-allocate", (SizeCallback)((widget, _, _) =>
        {
            if (page != shown || closed) return;
            int width = gtk_widget_get_allocated_width(widget);
            int x = Math.Max(0, (width - 1420) / 2);
            pageWidth = width - 2 * x - 56; // 28 px of page padding on each side
            arrangePage?.Invoke(pageWidth);
            int y = home ? Math.Max(0, (gtk_widget_get_allocated_height(widget) - 820) / 3) : 0;
            if (x == side && y == top) return;
            side = x;
            top = y;
            ui.Post(_ =>
            {
                if (closed || page != shown || side != x || top != y) return;
                gtk_widget_set_margin_start(child, side);
                gtk_widget_set_margin_end(child, side);
                gtk_widget_set_margin_top(child, top);
            }, null);
        }));
    }

    static nint Space()
    {
        var spacer=gtk_box_new(0,0);
        gtk_widget_set_hexpand(spacer,true);
        gtk_widget_set_vexpand(spacer,true);
        return spacer;
    }
    static nint Separator()=>gtk_separator_new(0);
    static nint Scroll(nint child)
    {
        nint scroller=gtk_scrolled_window_new(0,0);
        gtk_scrolled_window_set_policy(scroller,2,1);
        gtk_widget_set_hexpand(scroller,true);
        gtk_widget_set_vexpand(scroller,true);
        gtk_container_add(scroller,child);
        return scroller;
    }
    static nint Text(string value,string style="body")
    {
        nint widget=Widget(gtk_label_new(value),style);
        gtk_label_set_line_wrap(widget,style is not ("eyebrow" or "brand"));
        gtk_label_set_line_wrap_mode(widget,2);
        gtk_label_set_max_width_chars(widget,86);
        gtk_label_set_xalign(widget,0);
        return widget;
    }
    [DllImport(Toolkit)] static extern nint gtk_button_new();

    nint Tile(string name, nint child, Func<Task> click, string style = "tile", bool enabled = true)
    {
        var button = Widget(gtk_button_new(), style);
        gtk_container_add(button, child);
        gtk_widget_set_sensitive(button, enabled);
        RecordingAccessible(button, name);
        On(button, "clicked", (Click)((_, _) => Queue(click)));
        return button;
    }

    static nint Grow(nint widget)
    {
        gtk_widget_set_hexpand(widget, true);
        return widget;
    }

    nint Button(string label,Func<Task> click,string style="button",bool enabled=true,string? icon=null)
    {
        nint widget=Widget(gtk_button_new_with_label(label),style);
        if ((icon ?? ActionSymbol(label)) is { Length: > 0 } symbol)
            WithSymbol(widget, symbol, style == "find-server" || label == "Launch" ? 18 : 16);
        gtk_widget_set_valign(widget,3);
        gtk_widget_set_sensitive(widget,enabled);
        On(widget,"clicked",(Click)((_,_)=>Queue(click)));
        return widget;
    }
    [DllImport(Toolkit)] static extern nint gtk_menu_button_new();
    [DllImport(Toolkit)] static extern nint gtk_popover_new(nint relativeTo);
    [DllImport(Toolkit)] static extern void gtk_menu_button_set_popover(nint button, nint popover);

    nint ActionMenu(string label, string icon, params nint[] items)
    {
        var menu = Widget(gtk_menu_button_new(), "quiet");
        if (icon != "ellipsis") gtk_button_set_label(menu, label);
        WithSymbol(menu, icon);
        gtk_widget_set_tooltip_text(menu, label);
        RecordingAccessible(menu, label);
        var popup = gtk_popover_new(menu);
        foreach (var item in items) gtk_button_set_alignment(item, 0, .5f);
        var list = Box(true, 4, items);
        gtk_container_add(popup, list);
        gtk_widget_show_all(list);
        gtk_menu_button_set_popover(menu, popup);
        return menu;
    }

    [DllImport(Toolkit)] static extern nint gtk_toggle_button_new_with_label(string label);

    // Keep one set of controls and focus targets. Narrow windows can unfold
    // the same list above the editor instead of scrolling past its right edge.
    nint WithSectionRail(string title, List<nint> items, nint editor)
    {
        var rail = Widget(Box(true, 6, [.. items]), "section-rail");
        gtk_widget_set_valign(rail, 1);
        var toggle = WithSymbol(gtk_toggle_button_new_with_label(title), "chevron-down");
        gtk_widget_set_halign(toggle, 1);
        On(toggle, "toggled", (Click)((widget, _) =>
        {
            gtk_widget_set_visible(rail, gtk_toggle_button_get_active(widget) != 0);
        }));
        var layout = Adaptive(rail, Grow(editor), 900, 16, onLayout: wide =>
        {
            gtk_toggle_button_set_active(toggle, false);
            gtk_widget_set_visible(toggle, !wide);
            gtk_widget_set_visible(rail, wide);
        });
        gtk_widget_show_all(rail);
        gtk_widget_hide(rail);
        gtk_widget_set_no_show_all(rail, true);
        return Box(true, 8, toggle, layout);
    }

    // One edit, one history entry. Changing focus during teardown can also
    // emit focus-out, so only commit from the page that owns the field.
    readonly Dictionary<string, nint> settingEditors = [];

    void CommitEntry(string key, nint field, Func<bool> changed, Func<Task> apply)
    {
        settingEditors[key] = field;
        var page = shown;
        void Commit()
        {
            if (page == shown && !closed && !working && changed()) Queue(apply, keepEditorFocus: true);
        }
        On(field, "activate", (Click)((_, _) => Commit()));
        On(field, "focus-out-event", (CloseCallback)((_, _, _) => { Commit(); return 0; }));
    }

    nint SearchEntry(string initial,string placeholder,Action<string> change,Func<Task> submit)
    {
        searchBox=Entry(initial,placeholder,change);
        On(searchBox,"activate",(Click)((_,_)=>Queue(submit)));
        return searchBox;
    }
    nint Entry(string initial,string placeholder,Action<string> change,bool secret=false)
    {
        bool search = !secret && (placeholder.StartsWith("Search ", StringComparison.Ordinal) ||
            placeholder is "Find an action or key" or "Setting or console name" or "Servers, loadouts, settings and actions");
        nint widget = search ? Widget(gtk_search_entry_new(), "search") : gtk_entry_new();
        inputs.Add(widget);
        if(placeholder.StartsWith("Search ",StringComparison.Ordinal))searchBox=widget;
        gtk_entry_set_placeholder_text(widget,placeholder);
        gtk_entry_set_visibility(widget,!secret);
        gtk_entry_set_text(widget,initial);
        gtk_widget_set_hexpand(widget,true);
        AttachSteamKeyboard(widget, secret);
        On(widget,"changed",(Click)((w,_)=>change(Marshal.PtrToStringUTF8(gtk_entry_get_text(w))??"")));
        return widget;
    }
    nint Switch(string label,bool value,Func<bool,Task> change)
    {
        var widget = gtk_switch_new();
        gtk_switch_set_active(widget, value);
        gtk_widget_set_valign(widget, 3);
        RecordingAccessible(widget, label);
        On(widget, "notify::active", (SizeCallback)((w, _, _) =>
        {
            bool active = gtk_switch_get_active(w) != 0;
            Queue(() => change(active));
        }));
        return widget;
    }
    nint Toggle(string label,bool value,Func<bool,Task> change)
    {
        var caption = Text(label);
        gtk_widget_set_hexpand(caption, true);
        return Row(caption, Switch(label, value, change));
    }
    nint Select(string[] labels,int index,Func<int,Task> change)
    {
        nint widget=gtk_combo_box_text_new();
        foreach(var label in labels)gtk_combo_box_text_append_text(widget,label);
        gtk_combo_box_set_active(widget,index);
        On(widget,"changed",(Click)((w,_)=>{int active=gtk_combo_box_get_active(w);if(active>=0)Queue(()=>change(active));}));
        return widget;
    }
    Task<bool> AskAsync(string title,string message,string accept)
    {
        var dialog=Dialog();
        gtk_window_set_transient_for(dialog,win);
        gtk_window_set_modal(dialog,true);
        gtk_window_set_title(dialog,title);
        var body=gtk_dialog_get_content_area(dialog);
        gtk_container_add(body, Card(Row(Icon("circle-alert", 24), Text(message))));
        DialogAction(dialog,"Cancel",-6);
        Widget(DialogAction(dialog,accept,-3),"primary");
        gtk_dialog_set_default_response(dialog,-6);
        gtk_widget_show_all(dialog);
        bool result=gtk_dialog_run(dialog)==-3;
        gtk_widget_destroy(dialog);
        return Task.FromResult(result);
    }
}
