#pragma once
#include <gtk/gtk.h>
#include <string.h>

typedef struct {
    GtkWidget *view, *page, *tab, *label;
    GtkTextBuffer *buffer;
    char *path, *name, *etag, *id;
    char *saved_text;
    int saved_chars;
    gboolean dirty, pending, has_draft;
    double scroll;
    guint restore;
} Document;

typedef enum { DOCUMENT, FILES, SETTINGS, KEYS } View;

typedef struct {
    GtkApplication *app;
    GtkWidget *window, *tabs, *strip, *stack, *find, *query, *count, *settings;
    GtkWidget *overlay, *body, *settings_host, *settings_tab, *preferences, *shortcuts, *folder;
    GtkWidget *veil, *gear, *shades;
    View active;
    gboolean service_tabs;
    GtkWidget *modal, *pages, *modal_title, *modal_close, *files_box;
    GtkWidget *page_titles[KEYS+1], *back;
    View layers[3];
    guint depth;
    GtkWidget *files_tab, *files_host, *file_list, *directory_label, *file_status, *file_menu;
    GFileMonitor *monitor;
    guint refresh_timer;
    GtkCssProvider *css;
    GPtrArray *docs;
    Document *current;
    char *directory, *config, *session, *drafts, *font;
    int width, height, size, shade, dark_shade, opacity;
    gboolean dark, loading, first, session_error;
    guint config_timer, idle, deadline, search_timer;
} Editor;
extern Editor e;

static inline View current_view(void) {
    return e.depth ? e.layers[e.depth-1] : e.active;
}

static inline GtkWidget *interactive_layer(void) {
    return e.modal ? e.modal : e.body;
}

gboolean modal_contains(View view);
void show_modal(View view);
void close_modal(void);
void close_modals(void);
void focus_settings(void);

static inline const char *tab_shortcut(guint key,GdkModifierType mods) {
    if (!(mods&GDK_CONTROL_MASK) || (mods&(GDK_ALT_MASK|GDK_SUPER_MASK))) return NULL;
    if (key!=GDK_KEY_Tab && key!=GDK_KEY_ISO_Left_Tab) return NULL;
    return (mods&GDK_SHIFT_MASK) || key==GDK_KEY_ISO_Left_Tab ? "previous" : "next";
}

// Documents, Files, Settings. Only documents enter the session.
static inline guint adjacent_tab(const Editor *editor,gboolean forward) {
    guint index=editor->docs->len;
    guint count=index+(editor->files_tab!=NULL)+(editor->settings_tab!=NULL);
    if (editor->active==SETTINGS) index=count-1;
    if (editor->active==DOCUMENT) g_ptr_array_find(editor->docs,editor->current,&index);
    return count ? (index+(forward ? 1 : count-1))%count : 0;
}

#define CONNECT(obj,signal,fn,data) g_signal_connect(obj,signal,G_CALLBACK(fn),data)
typedef enum { DIALOG_NORMAL, DIALOG_DISCARD, DIALOG_TRASH } DialogKind;
typedef void (*Reply)(int response,void *data);
void dialog(const char *title,const char *description,const char *action,
            GtkWidget *entry,Reply reply,void *data,DialogKind kind);
Document *lookup(const char *path);
char *timestamp_name(void);
GtkWidget *page_host(GtkWidget *child);
void show_files(void);
void close_files(void);
void focus_files(void);
void watch_directory(void);
gboolean files_key(guint key,GdkModifierType mods);
void create_window(void);
void register_commands(GtkApplication *app,GActionMap *map);
void error_message(const char *text);
GtkWidget *button(const char *icon, const char *tip, GCallback cb, void *data);
void select_doc(Document *d);
Document *add_doc(const char *path, const char *name, const char *text, char *etag);
char *new_draft_name(void);
gboolean sole_empty_draft(Document *d);
void normalize_draft(void);
void update_label(Document *d);
void track_document(Document *d,const char *text);
void mark_saved(Document *d,char *text);
void restore_baseline(Document *d);
void remove_doc(Document *d);
void request_close(Document *d);
void save_doc(Document *d, gboolean close_after);
void choose_file(gboolean directory);
void open_path(const char *path);
void open_selected(const char *path);
void load_config(void);
void save_config(void);
void schedule_config(void);
void flush_config(void);
gboolean settings_key(guint key,GdkModifierType mods);
void restore_session(void);
void schedule_session(void);
gboolean checkpoint(void);
void apply_style(void);
void show_settings(void);
int find_matches(GtkTextBuffer *buf,const char *q,int step,int *total);
void refresh_search(void);
void fill_shortcuts(GtkWidget *box);
void build_search(void);
GtkWidget *icon_widget(const char *name);
GtkWidget *make_tab(GtkWidget *label,gboolean shorten, GCallback open, GCallback close, void *data);
void close_settings(void);
void back_settings(void);
void dismiss_card(void);
void hide_search(void);
void reveal_tab(GtkWidget *tab);
void section(GtkWidget *box,const char *name);
