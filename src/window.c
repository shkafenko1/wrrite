#include "wrrite.h"

Editor e;

GtkWidget *button(const char *icon,const char *tip,GCallback cb,void *data) {
    GtkWidget *w=gtk_button_new();
    gtk_button_set_child(GTK_BUTTON(w),icon_widget(icon));
    gtk_widget_set_tooltip_text(w,tip);
    gtk_widget_add_css_class(w,"flat");
    if (cb) g_signal_connect(w,"clicked",cb,data);
    return w;
}

static const struct { const char *name,*keys,*description,*group; } commands[]={
    {"new","<Control>t","New tab","Tabs"},
    {"close","<Control>w","Close tab",NULL},
    {"previous","<Control><Shift>Tab","Previous tab",NULL},
    {"next","<Control>Tab","Next tab",NULL},
    {"open","<Control>o","Open file","Files and window"},
    {"save","<Control>s","Save file",NULL},
    {"settings","<Control>comma","Open Settings",NULL},
    {"quit","<Control>q","Quit and keep session",NULL},
    {"files","<Control>e","Open Files","File manager"},
    {NULL,"Up Down","Select file",NULL},
    {NULL,"Home End","First / last file",NULL},
    {NULL,"Return","Open selected file",NULL},
    {NULL,"<Control>n","Create file",NULL},
    {NULL,"<Control>d","Duplicate file",NULL},
    {NULL,"<Control>c","Copy file",NULL},
    {NULL,"F2","Rename file",NULL},
    {NULL,"F5","Refresh files",NULL},
    {NULL,"F8","Move to Trash",NULL},
    {NULL,"<Control>a","Select all","Editing"},
    {NULL,"<Control>c","Copy",NULL},
    {NULL,"<Control>v","Paste",NULL},
    {NULL,"<Control>x","Cut",NULL},
    {NULL,"<Control>z","Undo",NULL},
    {NULL,"<Control><Shift>z","Redo",NULL},
    {"find","<Control>f","Find","Search and navigation"},
    {NULL,"Return","Next match / Save file name",NULL},
    {NULL,"<Shift>Return","Previous match",NULL},
    {NULL,"Escape","Close search, dialog or modal window",NULL},
    {NULL,"Up <Shift>Tab","Previous setting","Settings navigation"},
    {NULL,"Down Tab","Next setting",NULL},
    {NULL,"Left Right","Change value",NULL},
    {NULL,"<Shift>Left <Shift>Right","Larger slider step",NULL},
    {NULL,"Return space","Activate control",NULL},
    {NULL,"Escape","Back from Keyboard Shortcuts",NULL},
    {NULL,NULL,NULL,NULL}
};

void fill_shortcuts(GtkWidget *box) {
    for (int i=0;commands[i].keys;i++) {
        if (commands[i].group) section(box,commands[i].group);
        GtkWidget *row=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
        GtkWidget *label=gtk_label_new(commands[i].description);
        gtk_label_set_wrap(GTK_LABEL(label),TRUE);
        gtk_label_set_wrap_mode(GTK_LABEL(label),PANGO_WRAP_WORD_CHAR);
        gtk_label_set_xalign(GTK_LABEL(label),0);
        gtk_widget_set_hexpand(label,TRUE);
        gtk_box_append(GTK_BOX(row),label);
        gtk_box_append(GTK_BOX(row),gtk_shortcut_label_new(commands[i].keys));
        gtk_box_append(GTK_BOX(box),row);
    }
}

static gboolean quit(GtkWindow *w,void *data) {
    if (e.veil) return TRUE;
    flush_config();
    if (e.veil) return TRUE;
    e.session_error=FALSE;
    if (checkpoint()) g_application_quit(G_APPLICATION(e.app));
    return TRUE;
}

static void command(GSimpleAction *action,GVariant *parameter,void *data) {
    if (e.veil) return;
    const char *name=data;
    if (!strcmp(name,"settings")) {
        show_settings();
        if (e.service_tabs) back_settings();
        return;
    }
    if (!strcmp(name,"files")) { show_files(); return; }
    if (e.modal) return;
    if (e.active!=DOCUMENT) {
        if (!strcmp(name,"close")) {
            if (e.active==FILES) close_files();
            else close_settings();
            return;
        }
        if (!strcmp(name,"save") || !strcmp(name,"find")) return;
    }
    if (!strcmp(name,"new")) add_doc(NULL,NULL,"",NULL);
    else if (!strcmp(name,"close")) request_close(e.current);
    else if (!strcmp(name,"open")) choose_file(FALSE);
    else if (!strcmp(name,"save")) save_doc(e.current,FALSE);
    else if (!strcmp(name,"quit")) quit(NULL,NULL);
    else if (!strcmp(name,"find")) {
        gtk_widget_set_visible(e.find,TRUE);
        gtk_widget_grab_focus(e.query);
        gtk_editable_select_region(GTK_EDITABLE(e.query),0,-1);
        refresh_search();
    } else {
        guint i=adjacent_tab(&e,!strcmp(name,"next"));
        if (i<e.docs->len) select_doc(e.docs->pdata[i]);
        else if (i==e.docs->len && e.files_tab) show_files();
        else show_settings();
    }
}
static void new_tab(GtkWidget *w,void *data) { add_doc(NULL,NULL,"",NULL); }
static void settings(GtkWidget *w,void *data) { show_settings(); }

static void resize_begin(GtkGestureClick *gesture,int count,double x,double y,void *data) {
    GdkEvent *event=gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(gesture));
    if (!event || !gdk_event_get_position(event,&x,&y)) return;
    GdkSurface *surface=gtk_native_get_surface(GTK_NATIVE(e.window));
    gdk_toplevel_begin_resize(GDK_TOPLEVEL(surface),GPOINTER_TO_INT(data),
        gdk_event_get_device(event),1,x,y,gdk_event_get_time(event));
}

static void add_edges(void) {
    static const struct { int h,v,edge; const char *cursor; } edges[]={
        {GTK_ALIGN_FILL,GTK_ALIGN_START,GDK_SURFACE_EDGE_NORTH,"n-resize"},
        {GTK_ALIGN_FILL,GTK_ALIGN_END,GDK_SURFACE_EDGE_SOUTH,"s-resize"},
        {GTK_ALIGN_START,GTK_ALIGN_FILL,GDK_SURFACE_EDGE_WEST,"w-resize"},
        {GTK_ALIGN_END,GTK_ALIGN_FILL,GDK_SURFACE_EDGE_EAST,"e-resize"},
        {GTK_ALIGN_START,GTK_ALIGN_START,GDK_SURFACE_EDGE_NORTH_WEST,"nw-resize"},
        {GTK_ALIGN_START,GTK_ALIGN_END,GDK_SURFACE_EDGE_SOUTH_WEST,"sw-resize"},
        {GTK_ALIGN_END,GTK_ALIGN_START,GDK_SURFACE_EDGE_NORTH_EAST,"ne-resize"},
        {GTK_ALIGN_END,GTK_ALIGN_END,GDK_SURFACE_EDGE_SOUTH_EAST,"se-resize"}
    };
    for (unsigned i=0;i<8;i++) {
        GtkWidget *edge=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,0);
        gtk_widget_set_halign(edge,edges[i].h);
        gtk_widget_set_valign(edge,edges[i].v);
        gtk_widget_set_size_request(edge,5,5);
        gtk_widget_set_cursor_from_name(edge,edges[i].cursor);
        GtkGesture *g=gtk_gesture_click_new();
        CONNECT(g,"pressed",resize_begin,GINT_TO_POINTER(edges[i].edge));
        gtk_widget_add_controller(edge,GTK_EVENT_CONTROLLER(g));
        gtk_overlay_add_overlay(GTK_OVERLAY(e.overlay),edge);
    }
}

static GtkWidget *toolbar(void) {
    GtkWidget *bar=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,0);
    gtk_widget_add_css_class(bar,"bar");
    e.tabs=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,0);
    e.strip=gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(e.strip),GTK_POLICY_AUTOMATIC,GTK_POLICY_NEVER);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(e.strip),TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(e.strip),e.tabs);
    gtk_box_append(GTK_BOX(bar),e.strip);
    GtkWidget *plus=button("plus","New tab",G_CALLBACK(new_tab),NULL);
    gtk_widget_add_css_class(plus,"tool");
    gtk_box_append(GTK_BOX(bar),plus);
    GtkWidget *handle=gtk_window_handle_new();
    gtk_widget_set_hexpand(handle,TRUE);
    gtk_widget_set_size_request(handle,32,-1);
    gtk_box_append(GTK_BOX(bar),handle);
    GtkWidget *files=button("folder","Files (Ctrl+E)",NULL,NULL);
    gtk_actionable_set_action_name(GTK_ACTIONABLE(files),"win.files");
    gtk_widget_add_css_class(files,"tool");
    gtk_box_append(GTK_BOX(bar),files);
    e.gear=button("gear","Settings (Ctrl+,)",G_CALLBACK(settings),NULL);
    gtk_widget_add_css_class(e.gear,"tool");
    gtk_box_append(GTK_BOX(bar),e.gear);
    return bar;
}

void create_window(void) {
    load_config();
    e.docs=g_ptr_array_new();
    e.window=gtk_application_window_new(e.app);
    gtk_window_set_title(GTK_WINDOW(e.window),"wrrite");
    gtk_window_set_default_size(GTK_WINDOW(e.window),e.width,e.height);
    gtk_widget_add_css_class(e.window,"wrrite");
    e.css=gtk_css_provider_new();
    gtk_style_context_add_provider_for_display(gtk_widget_get_display(e.window),
        GTK_STYLE_PROVIDER(e.css),GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    apply_style();
    gtk_window_set_decorated(GTK_WINDOW(e.window),FALSE);
    gtk_widget_set_size_request(e.window,320,240);
    e.overlay=gtk_overlay_new();
    gtk_window_set_child(GTK_WINDOW(e.window),e.overlay);
    e.body=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
    gtk_overlay_set_child(GTK_OVERLAY(e.overlay),e.body);
    gtk_box_append(GTK_BOX(e.body),toolbar());
    build_search();
    gtk_box_append(GTK_BOX(e.body),e.find);
    e.stack=gtk_stack_new();
    gtk_widget_add_css_class(e.stack,"sheet");
    gtk_widget_set_vexpand(e.stack,TRUE);
    gtk_box_append(GTK_BOX(e.body),e.stack);
    add_edges();
    CONNECT(e.window,"close-request",quit,NULL);
    register_commands(e.app,G_ACTION_MAP(e.window));
    restore_session();
    watch_directory();
}


void register_commands(GtkApplication *app,GActionMap *map) {
    for (int i=0;commands[i].keys;i++) {
        if (!commands[i].name) continue;
        GSimpleAction *a=g_simple_action_new(commands[i].name,NULL);
        CONNECT(a,"activate",command,(void *)commands[i].name);
        g_action_map_add_action(map,G_ACTION(a));
        // GTK reserves Tab for focus traversal. The capture controller handles it.
        if (strcmp(commands[i].name,"next") && strcmp(commands[i].name,"previous")) {
            char *id=g_strconcat("win.",commands[i].name,NULL);
            const char *accels[]={commands[i].keys,NULL};
            gtk_application_set_accels_for_action(app,id,accels);
            g_free(id);
        }
        g_object_unref(a);
    }
}
