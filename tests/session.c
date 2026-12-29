#include "wrrite.h"
#include <assert.h>
#include <stdio.h>
#include <unistd.h>
#include <utime.h>

Editor e;
void focus_files(void) {}
void focus_settings(void) {}
void close_modals(void) { g_assert_not_reached(); }
void watch_directory(void) {}
static Document *closed;
void remove_doc(Document *d) { closed=d; }
void refresh_search(void) {}
void update_label(Document *d) {}
void select_doc(Document *d) { e.current=d; }

Document *add_doc(const char *path,const char *name,const char *text,char *etag) {
    Document *d=g_new0(Document,1);
    d->buffer=gtk_text_buffer_new(NULL);
    gtk_text_buffer_set_text(d->buffer,text,-1);
    gtk_text_buffer_set_enable_undo(d->buffer,TRUE);
    track_document(d,text);
    d->id=g_uuid_string_random();
    d->path=g_strdup(path);
    d->etag=etag;
    d->name=name ? g_strdup(name) : new_draft_name();
    g_ptr_array_add(e.docs,d);
    select_doc(d);
    return d;
}

static void reset(void) {
    for (guint i=0;i<e.docs->len;i++) {
        Document *d=e.docs->pdata[i];
        g_object_unref(d->buffer);
        g_free(d->saved_text);
        g_free(d->name); g_free(d->id); g_free(d->etag); g_free(d->path); g_free(d);
    }
    g_ptr_array_unref(e.docs);
    g_free(e.directory); g_free(e.font); g_free(e.drafts); g_free(e.config); g_free(e.session);
    e=(Editor){0};
}

static void check_edits(Document *d,const char *original) {
    GtkTextBuffer *buf=d->buffer;
    assert(!d->dirty);
    gtk_text_buffer_begin_user_action(buf);
    gtk_text_buffer_insert_at_cursor(buf,"я",-1);
    gtk_text_buffer_end_user_action(buf);
    assert(d->dirty && d->pending);
    gtk_text_buffer_undo(buf);
    assert(!d->dirty && !d->pending);
    gtk_text_buffer_redo(buf);
    assert(d->dirty);
    GtkTextIter start,end;
    gtk_text_buffer_get_iter_at_mark(buf,&end,gtk_text_buffer_get_insert(buf));
    start=end;
    gtk_text_iter_backward_char(&start);
    gtk_text_buffer_delete(buf,&start,&end);
    assert(!d->dirty && !gtk_text_buffer_get_modified(buf));
    gtk_text_buffer_set_text(buf,original,-1);
    assert(!d->dirty && !d->pending);
    assert(!gtk_text_buffer_get_modified(buf));
    request_close(d);
    assert(closed==d);
    closed=NULL;
}

static void expect_name(const char *expected) {
    char *name=new_draft_name();
    assert(!strcmp(name,expected));
    g_free(name);
}

static void check_draft_names(void) {
    load_config();
    e.docs=g_ptr_array_new();
    gboolean ok=g_file_set_contents(e.session,
        "[Session]\nCount=1\nNext=581\n[Tab0]\nName=new580\n",-1,NULL);
    assert(ok);
    restore_session();
    Document *first=e.current;
    assert(!strcmp(first->name,"new0"));
    for (int i=0;i<50;i++) request_close(first);
    assert(!closed && e.current==first && e.docs->len==1);
    expect_name("new1");
    Document *second=add_doc(NULL,NULL,"",NULL);
    Document *third=add_doc(NULL,NULL,"",NULL);
    assert(!strcmp(second->name,"new1") && !strcmp(third->name,"new2"));
    g_ptr_array_remove_index(e.docs,1);
    expect_name("new1");
    g_ptr_array_remove_index(e.docs,0);
    gtk_text_buffer_set_text(third->buffer,"keep",-1);
    normalize_draft();
    assert(!strcmp(third->name,"new2"));
    gtk_text_buffer_set_text(third->buffer,"",-1);
    assert(!strcmp(third->name,"new0"));
    g_ptr_array_add(e.docs,first);
    g_ptr_array_add(e.docs,second);
    first->path=g_strdup("/saved/new0");
    second->path=g_strdup("/saved/new1");
    expect_name("new1");
    ok=checkpoint();
    assert(ok);
    char *session=NULL;
    ok=g_file_get_contents(e.session,&session,NULL,NULL);
    assert(ok && !strstr(session,"Next="));
    g_free(session);
    remove(e.session);
    reset();
}

int main(void) {
    assert(!strcmp(tab_shortcut(GDK_KEY_Tab,GDK_CONTROL_MASK),"next"));
    assert(!strcmp(tab_shortcut(GDK_KEY_Tab,GDK_CONTROL_MASK|GDK_SHIFT_MASK),"previous"));
    assert(!strcmp(tab_shortcut(GDK_KEY_ISO_Left_Tab,GDK_CONTROL_MASK|GDK_SHIFT_MASK),"previous"));
    assert(!tab_shortcut(GDK_KEY_Tab,0));
    assert(!tab_shortcut(GDK_KEY_ISO_Left_Tab,GDK_SHIFT_MASK));
    assert(!tab_shortcut(GDK_KEY_Left,GDK_ALT_MASK));
    assert(!tab_shortcut(GDK_KEY_Right,GDK_ALT_MASK));
    char *dir=g_dir_make_tmp("wrrite-test-XXXXXX",NULL);
    assert(dir);
    g_setenv("XDG_CONFIG_HOME",dir,TRUE);
    g_setenv("XDG_STATE_HOME",dir,TRUE);
    check_draft_names();
    load_config();
    assert(e.first && e.width==800 && e.height==600 && e.opacity==100);
    assert(e.shade==0 && e.dark_shade==1);
    e.docs=g_ptr_array_new();
    gboolean written=g_file_set_contents(e.config,"[Editor]\nShade=3\nDark=true\n",-1,NULL);
    assert(written);
    reset();
    load_config();
    assert(e.shade==3 && e.dark && e.dark_shade==1 && !e.service_tabs);
    e.service_tabs=TRUE;
    save_config();
    e.docs=g_ptr_array_new();
    reset();
    load_config();
    assert(e.service_tabs && e.shade==3 && e.dark);
    e.directory=g_strdup(dir);
    e.opacity=52; e.dark=TRUE; e.size=20;
    e.dark_shade=4;
    schedule_config();
    e.dark_shade=0;
    schedule_config();
    assert(e.config_timer);
    flush_config();
    assert(!e.config_timer);
    e.docs=g_ptr_array_new();
    char *file=g_build_filename(dir,"имя файла.txt",NULL);
    gboolean ok=g_file_set_contents(file,"on disk",-1,NULL);
    assert(ok);
    GFile *source=g_file_new_for_path(file);
    char *original=NULL,*etag=NULL;
    ok=g_file_load_contents(source,NULL,&original,NULL,&etag,NULL);
    assert(ok && etag);
    g_object_unref(source);
    Document *d=add_doc(file,"имя файла.txt",original,etag);
    check_edits(d,original);
    g_free(original);
    gtk_text_buffer_set_text(d->buffer,"On disk",-1);
    assert(d->dirty);
    gtk_text_buffer_set_text(d->buffer,"черновик",-1);
    d->scroll=42;
    check_edits(add_doc(NULL,"new1","",NULL),"");
    select_doc(d);
    assert(adjacent_tab(&e,TRUE)==1 && adjacent_tab(&e,FALSE)==1);
    e.settings_tab=(GtkWidget *)&e;
    assert(adjacent_tab(&e,FALSE)==2);
    e.active=SETTINGS;
    assert(adjacent_tab(&e,TRUE)==0 && adjacent_tab(&e,FALSE)==1);
    ok=checkpoint();
    assert(ok && !d->pending);
    reset();
    load_config();
    assert(!e.first && e.opacity==52 && e.dark && e.size==20);
    assert(e.shade==3 && e.dark_shade==0);
    e.dark_shade=4;
    schedule_config();
    while (e.config_timer) g_main_context_iteration(NULL,TRUE);
    e.docs=g_ptr_array_new();
    restore_session();
    assert(e.docs->len==2 && e.current==e.docs->pdata[0]);
    d=e.current;
    assert(d->dirty && d->scroll==42 && !strcmp(file,d->path));
    GtkTextIter a,b;
    gtk_text_buffer_get_bounds(d->buffer,&a,&b);
    char *text=gtk_text_buffer_get_text(d->buffer,&a,&b,TRUE);
    assert(!strcmp(text,"черновик"));
    g_free(text);
    ok=g_file_get_contents(file,&text,NULL,NULL);
    assert(ok && !strcmp(text,"on disk"));
    g_free(text);
    char *draft=g_build_filename(e.drafts,d->id,NULL);
    gtk_text_buffer_set_text(d->buffer,"on disk",-1);
    assert(!d->dirty && !d->pending);
    ok=checkpoint();
    assert(ok && access(draft,F_OK)!=0);
    gtk_text_buffer_set_text(d->buffer,"черновик",-1);
    ok=checkpoint();
    assert(ok && access(draft,F_OK)==0);
    save_doc(d,FALSE);
    check_edits(d,"черновик");
    gtk_text_buffer_set_text(d->buffer,"Черновик",-1);
    assert(d->dirty);
    gtk_text_buffer_set_text(d->buffer,"черновик\n",-1);
    assert(d->dirty);
    gtk_text_buffer_set_text(d->buffer,"черновик",-1);
    assert(!d->dirty);
    ok=checkpoint();
    assert(ok);
    assert(!d->dirty && d->etag && access(draft,F_OK)!=0);
    ok=g_file_get_contents(file,&text,NULL,NULL);
    assert(ok && !strcmp(text,"черновик"));
    g_free(text);
    reset();
    load_config();
    e.docs=g_ptr_array_new();
    restore_session();
    assert(e.shade==3 && e.dark_shade==4);
    assert(e.docs->len==2 && !e.current->dirty && e.current->etag);
    assert(gtk_text_buffer_get_char_count(e.current->buffer)==8);
    gtk_text_buffer_set_text(e.current->buffer,"",-1);
    assert(e.current->dirty);
    save_doc(e.current,FALSE);
    check_edits(e.current,"");
    gtk_text_buffer_begin_user_action(e.current->buffer);
    gtk_text_buffer_insert_at_cursor(e.current->buffer,"saved",-1);
    gtk_text_buffer_end_user_action(e.current->buffer);
    save_doc(e.current,FALSE);
    gtk_text_buffer_undo(e.current->buffer);
    assert(e.current->dirty && !gtk_text_buffer_get_char_count(e.current->buffer));
    gtk_text_buffer_redo(e.current->buffer);
    assert(!e.current->dirty);
    gtk_text_buffer_set_text(e.current->buffer,"recover",-1);
    ok=checkpoint();
    assert(ok);
    g_free(draft);
    draft=g_build_filename(e.drafts,e.current->id,NULL);
    reset();
    ok=g_file_set_contents(file,"outside",-1,NULL);
    assert(ok);
    // Force a distinct ETag even when both writes occur in the same clock tick.
    struct utimbuf timestamp={1,1};
    int result=utime(file,&timestamp);
    assert(result==0);
    load_config();
    e.docs=g_ptr_array_new();
    restore_session();
    assert(e.current->dirty && !e.current->saved_text);
    gtk_text_buffer_set_text(e.current->buffer,"outside",-1);
    assert(e.current->dirty);
    ok=checkpoint();
    assert(ok && access(draft,F_OK)==0);
    reset();
    remove(file);
    load_config();
    e.docs=g_ptr_array_new();
    restore_session();
    assert(e.current->dirty && !e.current->saved_text);
    remove(draft); remove(e.config); remove(e.session);
    rmdir(e.drafts);
    char *root=g_build_filename(dir,"wrrite",NULL);
    rmdir(root); rmdir(dir);
    g_free(root); g_free(draft); g_free(file); g_free(dir);
    reset();
    puts("Navigation, preferences, undo/redo, manual edits, clean close and recovery passed.");
    return 0;
}
