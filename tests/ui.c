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

int main(int argc,char **argv) {
    if (argc==2 && !strcmp(argv[1],"--commands")) return check_commands();
    char *dir=g_dir_make_tmp("wrrite-ui-XXXXXX",NULL);
    assert(dir);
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
    Document *first=e.current;
    command("new");
    Document *last=e.current;
    assert(e.docs->len==2 && last!=first);
    command("settings");
    GtkWidget *tab=e.settings_tab;
    show_settings();
    assert(tab && e.settings_tab==tab && e.in_settings);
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
    assert(e.current==first && !e.in_settings);
    gtk_widget_measure(tab,GTK_ORIENTATION_HORIZONTAL,-1,NULL,&inactive_width,NULL,NULL);
    assert(active_width==inactive_width);
    command(tab_shortcut(GDK_KEY_ISO_Left_Tab,GDK_CONTROL_MASK|GDK_SHIFT_MASK));
    assert(e.in_settings);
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
    assert(e.current==first && !e.in_settings);
    command("previous");
    assert(e.in_settings);
    command("close");
    assert(!e.settings_tab && !e.in_settings && e.current==first);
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
    gtk_window_destroy(GTK_WINDOW(e.window));
    g_object_unref(e.app);
    remove(file); remove(e.config); remove(e.session);
    rmdir(e.drafts);
    char *root=g_build_filename(dir,"wrrite",NULL);
    rmdir(root); rmdir(dir);
    g_free(root); g_free(file); g_free(dir);
    return 0;
}
