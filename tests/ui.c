#include "wrrite.h"
#include <assert.h>
#include <stdio.h>
#include <unistd.h>

static void command(const char *name) {
    g_action_group_activate_action(G_ACTION_GROUP(e.window),name,NULL);
}

static GtkWidget *find_entry(GtkWidget *root) {
    if (GTK_IS_ENTRY(root)) return root;
    for (GtkWidget *w=gtk_widget_get_first_child(root);w;w=gtk_widget_get_next_sibling(w)) {
        GtkWidget *entry=find_entry(w);
        if (entry) return entry;
    }
    return NULL;
}

static int check_commands(void) {
    GtkApplication *app=gtk_application_new("io.github.wrrite.CommandTest",G_APPLICATION_NON_UNIQUE);
    GSimpleActionGroup *actions=g_simple_action_group_new();
    register_commands(app,G_ACTION_MAP(actions));
    char **names=gtk_application_get_actions_for_accel(app,"<Control>f");
    gboolean found=g_strv_contains((const char *const *)names,"win.find") &&
                   g_action_group_has_action(G_ACTION_GROUP(actions),"find");
    g_strfreev(names);
    g_object_unref(actions);
    g_object_unref(app);
    if (!found) fprintf(stderr,"Ctrl+F is not bound to a registered win.find action\n");
    if (!found) return 1;
    GtkTextBuffer *buf=gtk_text_buffer_new(NULL);
    gtk_text_buffer_create_tag(buf,"match",NULL);
    gtk_text_buffer_set_text(buf,"Текст, ещё текст",-1);
    GtkTextIter start;
    gtk_text_buffer_get_start_iter(buf,&start);
    gtk_text_buffer_place_cursor(buf,&start);
    int total=0;
    g_assert_cmpint(find_matches(buf,"текст",0,&total),==,1);
    g_assert_cmpint(total,==,2);
    g_assert_cmpint(find_matches(buf,"текст",1,&total),==,2);
    g_assert_cmpint(find_matches(buf,"текст",1,&total),==,1);
    g_assert_cmpint(find_matches(buf,"текст",-1,&total),==,2);
    g_assert_cmpint(find_matches(buf,"missing",0,&total),==,0);
    g_assert_cmpint(total,==,0);
    g_object_unref(buf);
    return 0;
}

static void enter_name(const char *name) {
    GtkWidget *entry=find_entry(e.veil);
    assert(entry);
    gtk_editable_set_text(GTK_EDITABLE(entry),name);
    g_signal_emit_by_name(entry,"activate");
}

static void drain_events(int ms) {
    gint64 until=g_get_monotonic_time()+ms*1000;
    do {
        while (g_main_context_iteration(NULL,FALSE)) {}
        g_usleep(1000);
    } while (g_get_monotonic_time()<until);
}

static void clipboard_ready(GObject *source,GAsyncResult *result,void *data) {
    GInputStream **stream=data;
    *stream=gdk_clipboard_read_finish(GDK_CLIPBOARD(source),result,NULL,NULL);
    assert(*stream);
}

static void bytes_ready(GObject *source,GAsyncResult *result,void *data) {
    gsize length;
    assert(g_input_stream_read_all_finish(G_INPUT_STREAM(source),result,&length,NULL));
    *(gsize *)data=length;
}

static void check_clipboard(const char *format,const char *expected) {
    GInputStream *stream=NULL;
    const char *types[]={format,NULL};
    gdk_clipboard_read_async(gtk_widget_get_clipboard(e.window),types,G_PRIORITY_DEFAULT,
                             NULL,clipboard_ready,&stream);
    while (!stream) g_main_context_iteration(NULL,TRUE);
    char bytes[1024]={0};
    gsize length=G_MAXSIZE;
    g_input_stream_read_all_async(stream,bytes,sizeof bytes-1,G_PRIORITY_DEFAULT,NULL,bytes_ready,&length);
    while (length==G_MAXSIZE) g_main_context_iteration(NULL,TRUE);
    assert(length==strlen(expected) && !strcmp(bytes,expected));
    g_object_unref(stream);
}

static void check_files(const char *dir) {
    watch_directory();
    command("settings");
    command("files");
    GtkWidget *tab=e.files_tab;
    command("files");
    assert(tab && tab==e.files_tab && e.active==FILES);
    assert(gtk_widget_get_next_sibling(tab)==e.settings_tab);
    command("next");
    assert(e.active==SETTINGS);
    command("previous");
    assert(e.active==FILES);
    command("save");
    assert(!e.veil);
    assert(files_key(GDK_KEY_n,GDK_CONTROL_MASK));
    enter_name("заметка");
    drain_events(250);
    Document *doc=e.current;
    assert(e.active==DOCUMENT && !strcmp(doc->name,"заметка.txt"));
    assert(!files_key(GDK_KEY_c,GDK_CONTROL_MASK));
    command("files");
    assert(files_key(GDK_KEY_Return,0));
    assert(e.active==DOCUMENT && e.current==doc);
    gtk_text_buffer_set_text(doc->buffer,"original",-1);
    command("save");
    gtk_text_buffer_insert_at_cursor(doc->buffer,"!",-1);
    command("files");
    assert(files_key(GDK_KEY_d,GDK_CONTROL_MASK));
    assert(!strcmp(gtk_editable_get_text(GTK_EDITABLE(find_entry(e.veil))),"заметка-copy.txt"));
    enter_name("заметка-copy.txt");
    g_autofree char *copy=g_build_filename(dir,"заметка-copy.txt",NULL);
    g_autofree char *text=NULL;
    assert(g_file_get_contents(copy,&text,NULL,NULL) && !strcmp(text,"original"));
    assert(files_key(GDK_KEY_c,GDK_CONTROL_MASK));
    GdkContentFormats *formats=gdk_clipboard_get_formats(gtk_widget_get_clipboard(e.window));
    assert(gdk_content_formats_contain_mime_type(formats,"text/uri-list"));
    assert(gdk_content_formats_contain_mime_type(formats,"x-special/gnome-copied-files"));
    g_autofree char *uri=g_filename_to_uri(copy,NULL,NULL);
    g_autofree char *uris=g_strconcat(uri,"\r\n",NULL);
    g_autofree char *gnome=g_strconcat("copy\n",uri,NULL);
    check_clipboard("text/uri-list",uris);
    check_clipboard("x-special/gnome-copied-files",gnome);
    command("files");
    files_key(GDK_KEY_d,GDK_CONTROL_MASK);
    assert(!strcmp(gtk_editable_get_text(GTK_EDITABLE(find_entry(e.veil))),"заметка-copy-2.txt"));
    dismiss_card();
    assert(files_key(GDK_KEY_F2,0));
    enter_name("note.txt");
    assert(e.veil && !strcmp(doc->name,"заметка.txt"));
    dismiss_card();
    files_key(GDK_KEY_F2,0);
    enter_name("renamed.txt");
    assert(!e.veil && doc->dirty && !strcmp(doc->name,"renamed.txt"));
    assert(gtk_text_buffer_get_can_undo(doc->buffer));
    assert(files_key(GDK_KEY_F8,0));
    GtkWidget *cancel=gtk_window_get_focus(GTK_WINDOW(e.window));
    assert(GTK_IS_BUTTON(cancel) && !strcmp(gtk_button_get_label(GTK_BUTTON(cancel)),"Cancel"));
    dismiss_card();
    assert(g_file_test(doc->path,G_FILE_TEST_EXISTS));
    g_autofree char *external=g_build_filename(dir,"external.txt",NULL);
    g_autofree char *intermediate=g_build_filename(dir,"intermediate.txt",NULL);
    assert(rename(doc->path,intermediate)==0);
    assert(rename(intermediate,external)==0);
    drain_events(350);
    assert(doc->path && !strcmp(doc->path,external) && doc->dirty);
    command("files");
    // Make the isolated Trash location unavailable, then retry after fixing it.
    g_autofree char *trash=g_build_filename(dir,"Trash",NULL);
    assert(g_file_set_contents(trash,"blocked",-1,NULL));
    files_key(GDK_KEY_F8,0);
    cancel=gtk_window_get_focus(GTK_WINDOW(e.window));
    g_signal_emit_by_name(gtk_widget_get_next_sibling(cancel),"clicked");
    assert(e.veil && doc->dirty && doc->path && g_file_test(external,G_FILE_TEST_EXISTS));
    dismiss_card();
    assert(remove(trash)==0);
    files_key(GDK_KEY_F8,0);
    cancel=gtk_window_get_focus(GTK_WINDOW(e.window));
    g_signal_emit_by_name(gtk_widget_get_next_sibling(cancel),"clicked");

    assert(!e.veil && !doc->path && doc->dirty && doc->has_draft && e.active==FILES);
    assert(!g_file_test(external,G_FILE_TEST_EXISTS));
    g_autofree char *session=NULL;
    assert(g_file_get_contents(e.session,&session,NULL,NULL) && !strstr(session,"external.txt"));
    remove_doc(doc);
    open_path(copy);
    drain_events(200);
    assert(lookup(copy));
    command("files");
    assert(remove(copy)==0);
    drain_events(350);
    assert(!lookup(copy) && e.active==FILES);
    assert(files_key(GDK_KEY_Home,0));
    assert(files_key(GDK_KEY_End,0));
    assert(files_key(GDK_KEY_F5,0));
    assert(!files_key(GDK_KEY_Delete,0));
    g_autofree char *empty=g_build_filename(dir,"empty",NULL);
    assert(!g_mkdir_with_parents(empty,0700));
    g_free(e.directory);
    e.directory=g_strdup(empty);
    watch_directory();
    assert(gtk_widget_get_visible(e.file_status));
    assert(!gtk_list_box_get_selected_row(GTK_LIST_BOX(e.file_list)));
    assert(files_key(GDK_KEY_F8,0) && !e.veil);
    g_free(e.directory);
    e.directory=g_strdup(dir);
    watch_directory();
    assert(gtk_list_box_get_selected_row(GTK_LIST_BOX(e.file_list)));
    rmdir(empty);
    command("close");
    assert(!e.files_tab && e.active==DOCUMENT);
    close_settings();
    const char *cleanup[]={"Trash/files/external.txt","Trash/info/external.txt.trashinfo",
                           "Trash/files","Trash/info","Trash","ibus/bus","ibus"};
    for (guint i=0;i<G_N_ELEMENTS(cleanup);i++) {
        g_autofree char *path=g_build_filename(dir,cleanup[i],NULL);
        remove(path);
    }
    g_clear_pointer(&e.directory,g_free);
    watch_directory();
}

static void escape(void) {
    g_autoptr(GListModel) controllers=gtk_widget_observe_controllers(e.window);
    for (guint i=0;i<g_list_model_get_n_items(controllers);i++) {
        g_autoptr(GtkEventController) controller=g_list_model_get_item(controllers,i);
        if (!GTK_IS_EVENT_CONTROLLER_KEY(controller) ||
            gtk_event_controller_get_propagation_phase(controller)!=GTK_PHASE_CAPTURE) continue;
        gboolean handled=FALSE;
        g_signal_emit_by_name(controller,"key-pressed",GDK_KEY_Escape,0,0,&handled);
        if (handled) return;
    }
    assert(FALSE);
}

static void check_modals(const char *dir) {
    assert(!e.service_tabs);
    Document *doc=e.current;
    command("files");
    GtkWidget *modal=e.modal;
    assert(modal && current_view()==FILES && !e.files_tab && !gtk_widget_get_sensitive(e.body));
    assert(gtk_widget_is_sensitive(e.file_list));
    command("settings");
    command("settings");
    assert(gtk_widget_is_sensitive(e.shades));
    assert(gtk_widget_is_ancestor(gtk_window_get_focus(GTK_WINDOW(e.window)),e.preferences));
    assert(e.depth==2 && !e.settings_tab && current_view()==SETTINGS);
    assert(gtk_widget_get_margin_top(e.preferences)==16);
    assert(gtk_widget_get_margin_bottom(e.preferences)==16);
    command("new");
    command("next");
    command("find");
    assert(e.docs->len==1 && !gtk_widget_get_visible(e.find));
    drain_events(150);
    GtkWidget *frame=gtk_widget_get_parent(e.pages);
    assert(gtk_widget_get_allocated_width(frame)==560 && gtk_widget_get_allocated_height(frame)==480);
    settings_key(GDK_KEY_Up,0);
    drain_events(220);
    GtkWidget *keys=gtk_window_get_focus(GTK_WINDOW(e.window));
    GtkAdjustment *v=gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(e.preferences));
    double scroll=gtk_adjustment_get_value(v);
    assert(scroll>0);
    settings_key(GDK_KEY_Return,0);
    drain_events(300);
    assert(e.depth==3 && current_view()==KEYS && e.modal==modal);
    escape();
    assert(current_view()==SETTINGS);
    assert(gtk_window_get_focus(GTK_WINDOW(e.window))==keys);
    assert(gtk_adjustment_get_value(v)==scroll);
    g_signal_emit_by_name(e.modal_close,"clicked");
    assert(current_view()==FILES && e.depth==1);
    assert(files_key(GDK_KEY_n,GDK_CONTROL_MASK));
    assert(e.veil && !gtk_widget_get_sensitive(modal));
    escape();
    assert(!e.veil && gtk_widget_get_sensitive(modal) && !gtk_widget_get_sensitive(e.body));
    command("settings");
    command("files");
    assert(e.depth==1 && current_view()==FILES);
    escape();
    assert(!e.modal && gtk_widget_get_sensitive(e.body) && e.current==doc);
    assert(gtk_window_get_focus(GTK_WINDOW(e.window))==doc->view);

    g_autofree char *bad=g_build_filename(dir,"bad.txt",NULL);
    assert(g_file_set_contents(bad,"\xff",1,NULL));
    command("files");
    files_key(GDK_KEY_Return,0);
    drain_events(150);
    assert(e.veil && current_view()==FILES);
    escape();
    assert(remove(bad)==0);
    files_key(GDK_KEY_n,GDK_CONTROL_MASK);
    enter_name("created");
    drain_events(180);
    assert(!e.modal && e.current!=doc && !strcmp(e.current->name,"created.txt"));
    command("files");
    files_key(GDK_KEY_Return,0);
    assert(!e.modal);
    assert(remove(e.current->path)==0);
    command("close");
    assert(e.current==doc);

    command("files");
    command("settings");
    settings_key(GDK_KEY_Up,0);
    settings_key(GDK_KEY_Up,0);
    settings_key(GDK_KEY_Right,0);
    assert(e.service_tabs && e.settings_tab && !e.files_tab && !e.modal);
    assert(gtk_widget_is_sensitive(e.shades));
    settings_key(GDK_KEY_Left,0);
    assert(!e.service_tabs && !e.settings_tab && e.depth==1 && current_view()==SETTINGS);
    settings_key(GDK_KEY_Right,0);
    assert(e.service_tabs && e.settings_tab && !e.modal);
    command("close");
    g_autoptr(GKeyFile) config=g_key_file_new();
    assert(g_key_file_load_from_file(config,e.config,G_KEY_FILE_NONE,NULL));
    assert(g_key_file_get_boolean(config,"Editor","ServiceTabs",NULL));
}

int main(int argc,char **argv) {
    if (argc==2 && !strcmp(argv[1],"--commands")) return check_commands();
    char *dir=g_dir_make_tmp("wrrite-ui-XXXXXX",NULL);
    assert(dir);
    g_setenv("HOME",dir,TRUE);
    g_setenv("GIO_USE_VFS","local",TRUE);
    g_setenv("XDG_DATA_HOME",dir,TRUE);
    g_setenv("XDG_CONFIG_HOME",dir,TRUE);
    g_setenv("XDG_STATE_HOME",dir,TRUE);
    if (!gtk_init_check()) {
        puts("No GTK display. Skipping window tests.");
        rmdir(dir);
        g_free(dir);
        return 77;
    }
    e.app=gtk_application_new("io.github.wrrite.UiTest",G_APPLICATION_NON_UNIQUE);
    gboolean registered=g_application_register(G_APPLICATION(e.app),NULL,NULL);
    assert(registered);
    create_window();
    e.directory=g_strdup(dir);
    gtk_window_present(GTK_WINDOW(e.window));
    assert(!gtk_window_get_decorated(GTK_WINDOW(e.window)));
    check_modals(dir);
    Document *first=e.current;
    command("new");
    Document *last=e.current;
    assert(e.docs->len==2 && last!=first);
    command("settings");
    GtkWidget *tab=e.settings_tab;
    show_settings();
    assert(tab && e.settings_tab==tab && e.active==SETTINGS);
    GtkWidget *title=gtk_widget_get_first_child(tab);
    GtkWidget *frame=gtk_button_get_child(GTK_BUTTON(title));
    GtkWidget *label=gtk_overlay_get_child(GTK_OVERLAY(frame));
    assert(label && !strcmp(gtk_label_get_text(GTK_LABEL(label)),"Settings"));
    assert(gtk_label_get_ellipsize(GTK_LABEL(label))==PANGO_ELLIPSIZE_NONE);
    assert(gtk_widget_get_margin_top(e.preferences)==32);
    assert(gtk_widget_get_margin_bottom(e.preferences)==32);
    int active_width,inactive_width;
    gtk_widget_measure(tab,GTK_ORIENTATION_HORIZONTAL,-1,NULL,&active_width,NULL,NULL);
    command(tab_shortcut(GDK_KEY_Tab,GDK_CONTROL_MASK));
    assert(e.current==first && e.active!=SETTINGS);
    gtk_widget_measure(tab,GTK_ORIENTATION_HORIZONTAL,-1,NULL,&inactive_width,NULL,NULL);
    assert(active_width==inactive_width);
    command(tab_shortcut(GDK_KEY_ISO_Left_Tab,GDK_CONTROL_MASK|GDK_SHIFT_MASK));
    assert(e.active==SETTINGS);
    settings_key(GDK_KEY_Right,0);
    assert(e.dark && e.dark_shade==1);
    settings_key(GDK_KEY_Down,0);
    settings_key(GDK_KEY_Right,0);
    assert(e.dark_shade==2 && !e.shade);
    settings_key(GDK_KEY_Up,0);
    settings_key(GDK_KEY_Left,0);
    assert(!e.dark && e.dark_shade==2 && !e.shade);
    settings_key(GDK_KEY_Tab,0);
    settings_key(GDK_KEY_Left,0);
    assert(e.shade==4);
    settings_key(GDK_KEY_Down,0);
    settings_key(GDK_KEY_Left,GDK_SHIFT_MASK);
    assert(e.opacity==90);
    settings_key(GDK_KEY_Down,0);
    settings_key(GDK_KEY_Down,0);
    settings_key(GDK_KEY_Right,GDK_SHIFT_MASK);
    assert(e.size==21);
    settings_key(GDK_KEY_Down,0);
    settings_key(GDK_KEY_Right,GDK_SHIFT_MASK);
    assert(e.width==900);
    settings_key(GDK_KEY_Down,0);
    settings_key(GDK_KEY_Left,0);
    assert(e.height==590);
    gboolean handled=settings_key(GDK_KEY_Left,GDK_ALT_MASK);
    assert(!handled && e.height==590);
    command("save");
    command("find");
    assert(!e.veil && !gtk_widget_get_visible(e.find));
    command("next");
    assert(e.current==first && e.active!=SETTINGS);
    command("previous");
    assert(e.active==SETTINGS);
    command("close");
    assert(!e.settings_tab && e.active!=SETTINGS && e.current==first);
    gtk_text_buffer_set_text(first->buffer,"test",-1);
    command("find");
    assert(gtk_widget_get_visible(e.find));
    GtkWidget *focus=gtk_window_get_focus(GTK_WINDOW(e.window));
    assert(focus==e.query || (focus && gtk_widget_is_ancestor(focus,e.query)));
    gtk_editable_set_text(GTK_EDITABLE(e.query),"TEST");
    while (e.search_timer) g_main_context_iteration(NULL,TRUE);
    assert(!strcmp(gtk_label_get_text(GTK_LABEL(e.count)),"1 / 1"));
    hide_search();
    assert(!gtk_widget_get_visible(e.find));
    GtkTextIter end;
    gtk_text_buffer_get_end_iter(first->buffer,&end);
    gtk_text_buffer_place_cursor(first->buffer,&end);
    command("save");
    assert(e.veil && !gtk_widget_get_sensitive(e.body));
    command("new");
    command("next");
    assert(e.docs->len==2 && e.current==first);
    dismiss_card();
    assert(first->dirty && !first->path && gtk_widget_get_sensitive(e.body));
    command("save");
    GtkWidget *entry=find_entry(e.veil);
    assert(entry && !gtk_entry_get_has_frame(GTK_ENTRY(entry)));
    assert(gtk_widget_has_css_class(entry,"filename"));
    gtk_editable_set_text(GTK_EDITABLE(entry),"bad/name");
    g_signal_emit_by_name(entry,"activate");
    assert(e.veil && gtk_widget_has_css_class(entry,"error"));
    gtk_editable_set_text(GTK_EDITABLE(entry),"note");
    assert(!gtk_widget_has_css_class(entry,"error"));
    g_signal_emit_by_name(entry,"activate");
    char *file=g_build_filename(dir,"note.txt",NULL);
    assert(!e.veil && !first->dirty && !strcmp(file,first->path));
    gtk_text_buffer_insert_at_cursor(first->buffer,"!",-1);
    assert(strstr(gtk_label_get_text(GTK_LABEL(first->label)),"•"));
    gtk_text_buffer_undo(first->buffer);
    assert(!strcmp(gtk_label_get_text(GTK_LABEL(first->label)),"note.txt"));
    command("close");
    assert(!e.veil && e.docs->len==1 && e.current==last);
    assert(!strcmp(last->name,"new0"));
    char *id=g_strdup(last->id);
    for (int i=0;i<50;i++) command("close");
    assert(e.current==last && !strcmp(e.current->id,id) && e.docs->len==1);
    g_free(id);
    command("new");
    Document *middle=e.current;
    command("new");
    assert(!strcmp(e.current->name,"new2"));
    request_close(middle);
    command("new");
    assert(!strcmp(e.current->name,"new1"));
    check_files(dir);
    gtk_window_destroy(GTK_WINDOW(e.window));
    g_object_unref(e.app);
    remove(file); remove(e.config); remove(e.session);
    rmdir(e.drafts);
    char *root=g_build_filename(dir,"wrrite",NULL);
    rmdir(root); rmdir(dir);
    g_free(root); g_free(file); g_free(dir);
    return 0;
}
