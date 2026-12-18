#include "wrrite.h"

char *new_draft_name(void) {
    GHashTable *used=g_hash_table_new(g_str_hash,g_str_equal);
    for (guint i=0;i<e.docs->len;i++) {
        Document *d=e.docs->pdata[i];
        if (!d->path) g_hash_table_add(used,d->name);
    }
    char name[32];
    guint number=0;
    do {
        g_snprintf(name,sizeof name,"new%u",number++);
    } while (g_hash_table_contains(used,name));
    g_hash_table_unref(used);
    return g_strdup(name);
}

gboolean sole_empty_draft(Document *d) {
    return e.docs->len==1 && e.docs->pdata[0]==d && !d->path &&
           gtk_text_buffer_get_char_count(d->buffer)==0;
}

void normalize_draft(void) {
    if (e.docs->len!=1) return;
    Document *d=e.docs->pdata[0];
    if (!sole_empty_draft(d) || !strcmp(d->name,"new0")) return;
    g_free(d->name);
    d->name=g_strdup("new0");
    update_label(d);
}

// NULL means that a restored draft has no verified on-disk baseline.
static gboolean differs(Document *d) {
    if (!d->saved_text) return TRUE;
    if (gtk_text_buffer_get_char_count(d->buffer)!=d->saved_chars) return TRUE;
    if (!d->saved_chars) return FALSE;
    GtkTextIter start,end;
    gtk_text_buffer_get_bounds(d->buffer,&start,&end);
    char *text=gtk_text_buffer_get_text(d->buffer,&start,&end,TRUE);
    gboolean different=strcmp(text,d->saved_text)!=0;
    g_free(text);
    return different;
}

static void changed(GtkTextBuffer *buffer,void *data) {
    Document *d=data;
    gboolean dirty=differs(d);
    d->pending=dirty;
    gtk_text_buffer_set_modified(buffer,dirty);
    if (d->dirty!=dirty) {
        d->dirty=dirty;
        update_label(d);
    }
    if (!dirty) normalize_draft();
    schedule_session();
    if (d==e.current) refresh_search();
}

// Take ownership of the exact UTF-8 bytes that were successfully written.
void mark_saved(Document *d,char *text) {
    g_free(d->saved_text);
    d->saved_text=text;
    d->saved_chars=gtk_text_buffer_get_char_count(d->buffer);
    d->dirty=d->pending=FALSE;
    gtk_text_buffer_set_modified(d->buffer,FALSE);
}

void track_document(Document *d,const char *text) {
    mark_saved(d,g_strdup(text));
    // GTK sets modified in its default changed handler, so compare afterwards.
    g_signal_connect_after(d->buffer,"changed",G_CALLBACK(changed),d);
}

void restore_baseline(Document *d) {
    g_free(d->saved_text);
    d->saved_text=NULL;
    d->saved_chars=0;
    if (!d->path) {
        d->saved_text=g_strdup("");
    } else if (d->etag) {
        GFile *file=g_file_new_for_path(d->path);
        char *text=NULL,*etag=NULL;
        gsize len=0;
        if (g_file_load_contents(file,NULL,&text,&len,&etag,NULL) &&
            etag && !strcmp(d->etag,etag) && g_utf8_validate(text,len,NULL)) {
            d->saved_text=text;
            d->saved_chars=g_utf8_strlen(text,len);
        } else g_free(text);
        g_free(etag);
        g_object_unref(file);
    }
    d->has_draft=TRUE;
    d->dirty=differs(d);
    gtk_text_buffer_set_modified(d->buffer,d->dirty);
    update_label(d);
}
