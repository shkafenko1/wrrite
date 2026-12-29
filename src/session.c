#include "wrrite.h"
#include <stdio.h>
#include <errno.h>

static char *location(const char *root, const char *file) {
    char *dir = g_build_filename(root, "wrrite", NULL);
    g_mkdir_with_parents(dir, 0700);
    char *path = g_build_filename(dir, file, NULL);
    g_free(dir);
    return path;
}

static gboolean write_private(const char *path, const char *text) {
    GError *err = NULL;
    if (g_file_set_contents_full(path, text, -1, G_FILE_SET_CONTENTS_CONSISTENT, 0600, &err))
        return TRUE;
    if (!e.session_error) error_message(err->message);
    g_error_free(err);
    return FALSE;
}

static gboolean write_keyfile(GKeyFile *k, const char *path) {
    char *s = g_key_file_to_data(k, NULL, NULL);
    gboolean ok = write_private(path, s);
    g_free(s);
    g_key_file_unref(k);
    return ok;
}

static int setting(GKeyFile *k, const char *key, int min, int max, int fallback) {
    GError *error=NULL;
    int n = g_key_file_get_integer(k, "Editor", key, &error);
    if (error) {
        g_error_free(error);
        return fallback;
    }
    return n >= min && n <= max ? n : fallback;
}

void load_config(void) {
    e.config = location(g_get_user_config_dir(), "config.ini");
    e.session = location(g_get_user_state_dir(), "session.ini");
    e.drafts = location(g_get_user_state_dir(), "drafts");
    g_mkdir_with_parents(e.drafts, 0700);
    GKeyFile *k = g_key_file_new();
    g_key_file_load_from_file(k, e.config, 0, NULL);
    e.width = setting(k,"Width",320,10000,800);
    e.height = setting(k,"Height",240,10000,600);
    e.size = setting(k,"Size",10,36,16);
    e.opacity = setting(k,"Opacity",20,100,100);
    e.shade = setting(k,"Shade",0,4,0);
    e.dark_shade = setting(k,"DarkShade",0,4,1);
    e.service_tabs = g_key_file_get_boolean(k,"Editor","ServiceTabs",NULL);
    e.dark = g_key_file_get_boolean(k,"Editor","Dark",NULL);
    e.font = g_key_file_get_string(k,"Editor","Font",NULL);
    if (!e.font) e.font = g_strdup("Ubuntu Mono");
    e.directory = g_key_file_get_string(k,"Editor","Directory",NULL);
    e.first = !e.directory;
    g_key_file_unref(k);
}

static gboolean timed_config(void *unused) {
    e.config_timer=0;
    save_config();
    return FALSE;
}

void schedule_config(void) {
    if (e.config_timer) g_source_remove(e.config_timer);
    e.config_timer=g_timeout_add(250,timed_config,NULL);
}

void flush_config(void) {
    if (e.config_timer) save_config();
}

void save_config(void) {
    if (e.config_timer) g_source_remove(e.config_timer);
    e.config_timer=0;
    GKeyFile *k = g_key_file_new();
    g_key_file_set_integer(k,"Editor","Width",e.width);
    g_key_file_set_integer(k,"Editor","Height",e.height);
    g_key_file_set_integer(k,"Editor","Size",e.size);
    g_key_file_set_integer(k,"Editor","Opacity",e.opacity);
    g_key_file_set_integer(k,"Editor","Shade",e.shade);
    g_key_file_set_integer(k,"Editor","DarkShade",e.dark_shade);
    g_key_file_set_boolean(k,"Editor","ServiceTabs",e.service_tabs);
    g_key_file_set_boolean(k,"Editor","Dark",e.dark);
    g_key_file_set_string(k,"Editor","Font",e.font);
    if (e.directory) g_key_file_set_string(k,"Editor","Directory",e.directory);
    write_keyfile(k, e.config);
}

static gboolean timed_save(void *unused) {
    checkpoint();
    return FALSE;
}

void schedule_session(void) {
    if (e.loading) return;
    if (e.idle) g_source_remove(e.idle);
    e.idle = g_timeout_add(2000, timed_save, NULL);
    if (!e.deadline) e.deadline = g_timeout_add(10000, timed_save, NULL);
}

static char *draft_path(const char *id) {
    return g_build_filename(e.drafts, id, NULL);
}

gboolean checkpoint(void) {
    if (e.loading) return TRUE;
    if (e.idle) g_source_remove(e.idle);
    if (e.deadline) g_source_remove(e.deadline);
    e.idle = e.deadline = 0;
    GKeyFile *k = g_key_file_new();
    g_key_file_set_integer(k,"Session","Count",e.docs->len);
    for (guint i=0; i<e.docs->len; i++) {
        Document *d = e.docs->pdata[i];
        if (d == e.current) g_key_file_set_integer(k,"Session","Active",i);
        if (d->dirty && d->pending) {
            GtkTextIter a,b;
            gtk_text_buffer_get_bounds(d->buffer,&a,&b);
            char *text = gtk_text_buffer_get_text(d->buffer,&a,&b,TRUE);
            char *path = draft_path(d->id);
            gboolean ok = write_private(path,text);
            g_free(text);
            g_free(path);
            if (!ok) {
                g_key_file_unref(k);
                e.session_error = TRUE;
                return FALSE;
            }
            d->pending = FALSE;
            d->has_draft = TRUE;
        }
        char group[32];
        g_snprintf(group,sizeof group,"Tab%u",i);
        if (d->path) g_key_file_set_string(k,group,"Path",d->path);
        if (d->etag) g_key_file_set_string(k,group,"ETag",d->etag);
        if (d->dirty) g_key_file_set_string(k,group,"Draft",d->id);
        g_key_file_set_string(k,group,"Name",d->name);
        GtkTextIter pos;
        gtk_text_buffer_get_iter_at_mark(d->buffer,&pos,gtk_text_buffer_get_insert(d->buffer));
        g_key_file_set_integer(k,group,"Cursor",gtk_text_iter_get_offset(&pos));
        double scroll = d->scroll;
        if (d->page && scroll == 0)
            scroll = gtk_adjustment_get_value(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(d->page)));
        g_key_file_set_double(k,group,"Scroll",scroll);
    }
    e.session_error = !write_keyfile(k,e.session);
    if (e.session_error) return FALSE;
    // Keep recovery files until the new session no longer references them.
    for (guint i=0;i<e.docs->len;i++) {
        Document *d=e.docs->pdata[i];
        if (d->dirty || !d->has_draft) continue;
        char *path=draft_path(d->id);
        if (remove(path)==0 || errno==ENOENT) d->has_draft=FALSE;
        g_free(path);
    }
    return TRUE;
}

void restore_session(void) {
    e.loading = TRUE;
    GKeyFile *k = g_key_file_new();
    g_key_file_load_from_file(k,e.session,0,NULL);
    int n = g_key_file_get_integer(k,"Session","Count",NULL);
    int active = g_key_file_get_integer(k,"Session","Active",NULL);
    Document *selected = NULL;
    gboolean failed = FALSE;
    for (int i=0;i<n;i++) {
        char group[32];
        g_snprintf(group,sizeof group,"Tab%d",i);
        char *path = g_key_file_get_string(k,group,"Path",NULL);
        char *name = g_key_file_get_string(k,group,"Name",NULL);
        char *id = g_key_file_get_string(k,group,"Draft",NULL);
        char *text = NULL, *etag = NULL;
        gsize len=0;
        if (id && g_uuid_string_is_valid(id)) {
            char *draft = draft_path(id);
            g_file_get_contents(draft,&text,&len,NULL);
            g_free(draft);
            etag = g_key_file_get_string(k,group,"ETag",NULL);
        } else if (path && !id) {
            GFile *f = g_file_new_for_path(path);
            g_file_load_contents(f,NULL,&text,&len,&etag,NULL);
            g_object_unref(f);
        }
        if (((path || id) && !text) || (text && !g_utf8_validate(text,len,NULL))) {
            failed = TRUE;
            g_free(etag);
        } else {
            Document *d = add_doc(path,name,text ? text : "",etag);
            if (id) {
                g_free(d->id);
                d->id = g_strdup(id);
                restore_baseline(d);
            }
            GtkTextIter it;
            gtk_text_buffer_get_iter_at_offset(d->buffer,&it,g_key_file_get_integer(k,group,"Cursor",NULL));
            gtk_text_buffer_place_cursor(d->buffer,&it);
            d->scroll = g_key_file_get_double(k,group,"Scroll",NULL);
            if (i==active) selected=d;
        }
        g_free(id); g_free(name); g_free(path); g_free(text);
    }
    if (!e.docs->len) add_doc(NULL,NULL,"",NULL);
    normalize_draft();
    if (selected) select_doc(selected);
    g_key_file_unref(k);
    e.loading = FALSE;
    if (failed) error_message("Some files could not be restored. Check their paths and UTF-8 encoding.");
}
