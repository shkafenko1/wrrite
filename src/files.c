#include "wrrite.h"
#include <stdio.h>

static struct {
    Reply reply;
    void *data;
    GtkWidget *entry;
    GPtrArray *errors;
} card;

static void respond(int response) {
    if (response==GTK_RESPONSE_ACCEPT && card.entry) {
        const char *name=gtk_editable_get_text(GTK_EDITABLE(card.entry));
        if (!*name || strchr(name,'/') || !strcmp(name,".") || !strcmp(name,"..")) {
            gtk_widget_add_css_class(card.entry,"error");
            gtk_widget_grab_focus(card.entry);
            return;
        }
    }
    Reply reply=card.reply;
    void *data=card.data;
    GtkWidget *entry=card.entry;
    if (entry) g_object_ref(entry);
    gtk_overlay_remove_overlay(GTK_OVERLAY(e.overlay),e.veil);
    e.veil=NULL;
    gtk_widget_set_sensitive(interactive_layer(),TRUE);
    if (reply) reply(response,data);
    if (entry) g_object_unref(entry);
    if (!e.veil && card.errors && card.errors->len) {
        char *error=g_ptr_array_remove_index(card.errors,0);
        error_message(error);
        g_free(error);
    }
    if (e.veil) return;
    if (current_view()==FILES) focus_files();
    else if (current_view()==KEYS) gtk_widget_grab_focus(e.modal_close);
    else if (current_view()==SETTINGS && e.modal) focus_settings();
    else if (e.current)
        gtk_widget_grab_focus(e.active==SETTINGS ? e.gear : e.current->view);
}

void dismiss_card(void) {
    if (e.veil) respond(GTK_RESPONSE_CANCEL);
}

static void clicked(GtkWidget *button,void *data) { respond(GPOINTER_TO_INT(data)); }

static void action_button(GtkWidget *bar,const char *label,int response) {
    GtkWidget *w=gtk_button_new_with_label(label);
    if (response==GTK_RESPONSE_ACCEPT) gtk_widget_add_css_class(w,"primary");
    CONNECT(w,"clicked",clicked,GINT_TO_POINTER(response));
    gtk_box_append(GTK_BOX(bar),w);
}

static gboolean position_card(GtkOverlay *veil,GtkWidget *box,GtkAllocation *rect,void *data) {
    int width=gtk_widget_get_width(GTK_WIDGET(veil));
    int height=gtk_widget_get_height(GTK_WIDGET(veil));
    rect->width=width>412 ? 380 : width-32;
    gtk_widget_measure(box,GTK_ORIENTATION_VERTICAL,rect->width,NULL,&rect->height,NULL,NULL);
    rect->x=(width-rect->width)/2;
    rect->y=(height-rect->height)/2;
    return TRUE;
}

static void clear_error(GtkEditable *entry,void *data) {
    gtk_widget_remove_css_class(GTK_WIDGET(entry),"error");
}

void dialog(const char *title,const char *description,const char *action,
            GtkWidget *entry,Reply reply,void *data,DialogKind kind) {
    card.reply=reply;
    card.data=data;
    card.entry=entry;
    e.veil=gtk_overlay_new();
    gtk_widget_add_css_class(e.veil,"veil");
    GtkWidget *box=gtk_box_new(GTK_ORIENTATION_VERTICAL,10);
    gtk_widget_add_css_class(box,"card");
    gtk_overlay_add_overlay(GTK_OVERLAY(e.veil),box);
    CONNECT(e.veil,"get-child-position",position_card,NULL);
    GtkWidget *heading=gtk_label_new(title);
    gtk_label_set_xalign(GTK_LABEL(heading),0);
    gtk_widget_add_css_class(heading,"heading");
    gtk_box_append(GTK_BOX(box),heading);
    if (entry) {
        gtk_entry_set_has_frame(GTK_ENTRY(entry),FALSE);
        gtk_widget_add_css_class(entry,"filename");
        gtk_box_append(GTK_BOX(box),entry);
        CONNECT(entry,"changed",clear_error,NULL);
        CONNECT(entry,"activate",clicked,GINT_TO_POINTER(GTK_RESPONSE_ACCEPT));
    }
    GtkWidget *desc=gtk_label_new(description);
    gtk_label_set_xalign(GTK_LABEL(desc),0);
    gtk_widget_add_css_class(desc,"detail");
    if (entry) {
        gtk_label_set_ellipsize(GTK_LABEL(desc),PANGO_ELLIPSIZE_MIDDLE);
        gtk_widget_set_tooltip_text(desc,description);
        gtk_box_append(GTK_BOX(box),desc);
    } else {
        // Only a long explanation can scroll. Keep all actions visible.
        gtk_label_set_wrap(GTK_LABEL(desc),TRUE);
        gtk_label_set_wrap_mode(GTK_LABEL(desc),PANGO_WRAP_WORD_CHAR);
        GtkWidget *message=gtk_scrolled_window_new();
        GtkScrolledWindow *scroll=GTK_SCROLLED_WINDOW(message);
        gtk_scrolled_window_set_policy(scroll,GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
        gtk_scrolled_window_set_propagate_natural_height(scroll,TRUE);
        gtk_scrolled_window_set_max_content_height(scroll,78);
        gtk_scrolled_window_set_child(scroll,desc);
        gtk_box_append(GTK_BOX(box),message);
    }
    GtkWidget *bar=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,6);
    gtk_widget_set_halign(bar,GTK_ALIGN_END);
    gtk_widget_set_margin_top(bar,8);
    gtk_box_append(GTK_BOX(box),bar);
    if (kind==DIALOG_DISCARD) action_button(bar,"Discard",GTK_RESPONSE_REJECT);
    if (action) action_button(bar,"Cancel",GTK_RESPONSE_CANCEL);
    action_button(bar,action ? action : "OK",GTK_RESPONSE_ACCEPT);
    gtk_widget_set_sensitive(interactive_layer(),FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(e.overlay),e.veil);
    GtkWidget *focus=kind==DIALOG_TRASH ? gtk_widget_get_first_child(bar)
                                             : gtk_widget_get_last_child(bar);
    gtk_widget_grab_focus(entry ? entry : focus);
    if (entry) gtk_editable_select_region(GTK_EDITABLE(entry),0,-1);
}

void error_message(const char *text) {
    if (e.veil) {
        if (!card.errors) card.errors=g_ptr_array_new();
        g_ptr_array_add(card.errors,g_strdup(text));
    } else dialog("wrrite",text,NULL,NULL,NULL,NULL,DIALOG_NORMAL);
}

Document *lookup(const char *path) {
    for (guint i=0;i<e.docs->len;i++) {
        Document *d = e.docs->pdata[i];
        if (d->path && !strcmp(path,d->path)) return d;
    }
    return NULL;
}

typedef struct {
    char *path;
    GtkWidget *origin;
} OpenRequest;

static void loaded(GObject *source,GAsyncResult *result,void *data) {
    OpenRequest *request=data;
    char *path=request->path, *text=NULL, *etag=NULL;
    GError *err = NULL;
    gsize len;
    if (!g_file_load_contents_finish(G_FILE(source),result,&text,&len,&etag,&err)) {
        error_message(err->message);
        g_error_free(err);
    } else {
        Document *existing=lookup(path);
        if (!existing && !g_utf8_validate(text,len,NULL))
            error_message("Only UTF-8 text files are supported.");
        else {
            if (request->origin && request->origin==e.modal && current_view()==FILES)
                close_modals();
            if (existing) select_doc(existing);
            else add_doc(path,NULL,text,g_steal_pointer(&etag));
        }
    }
    g_clear_object(&request->origin);
    g_free(request);
    g_free(etag); g_free(text); g_free(path);
    g_application_release(G_APPLICATION(e.app));
}

static void open_file(const char *path,GtkWidget *origin) {
    if (!path) { error_message("Select a local file."); return; }
    Document *d = lookup(path);
    if (d) {
        if (origin) close_modals();
        select_doc(d);
        return;
    }
    OpenRequest *request=g_new0(OpenRequest,1);
    request->path=g_strdup(path);
    if (origin) request->origin=g_object_ref(origin);
    GFile *f = g_file_new_for_path(path);
    g_application_hold(G_APPLICATION(e.app));
    g_file_load_contents_async(f,NULL,loaded,request);
    g_object_unref(f);
}

void open_path(const char *path) { open_file(path,NULL); }
void open_selected(const char *path) { open_file(path,e.modal); }

typedef struct {
    Document *doc;
    gboolean close_after;
    char *path;
    GtkWidget *entry;
} Save;

static void finish_save(Save *s) {
    g_free(s->path);
    g_free(s);
}

static void write_doc(Save *s, gboolean force);
static void overwrite(int response,void *data) {
    if (response==GTK_RESPONSE_ACCEPT) write_doc(data,TRUE);
    else finish_save(data);
}

static void confirm_replace(Save *s) {
    dialog("Replace file?","This file already exists or has changed on disk. Replace its contents?",
           "Replace",NULL,overwrite,s,DIALOG_NORMAL);
}

static void write_doc(Save *s, gboolean force) {
    Document *d=s->doc;
    Document *other=lookup(s->path);
    if (other && other!=d) {
        error_message("This file is open in another tab.");
        finish_save(s);
        return;
    }
    GFile *file=g_file_new_for_path(s->path);
    if (!force && (!d->path || !d->saved_text) && g_file_query_exists(file,NULL)) {
        g_object_unref(file);
        confirm_replace(s);
        return;
    }
    GtkTextIter a,b;
    gtk_text_buffer_get_bounds(d->buffer,&a,&b);
    char *text=gtk_text_buffer_get_text(d->buffer,&a,&b,TRUE);
    char *etag=NULL;
    GError *err=NULL;
    gboolean ok=g_file_replace_contents(file,text,strlen(text),force ? NULL : d->etag,
                                         FALSE,G_FILE_CREATE_NONE,&etag,NULL,&err);
    g_object_unref(file);
    if (!ok) {
        g_free(text);
        if (g_error_matches(err,G_IO_ERROR,G_IO_ERROR_WRONG_ETAG)) confirm_replace(s);
        else { error_message(err->message); finish_save(s); }
        g_error_free(err);
        return;
    }
    g_free(d->etag); d->etag=etag;
    g_free(d->path); d->path=g_strdup(s->path);
    g_free(d->name); d->name=g_path_get_basename(d->path);
    mark_saved(d,text);
    update_label(d);
    if (s->close_after) remove_doc(d);
    else checkpoint();
    finish_save(s);
}

static void named(int response,void *data) {
    Save *s=data;
    if (response!=GTK_RESPONSE_ACCEPT) {
        finish_save(s);
        return;
    }
    const char *name=gtk_editable_get_text(GTK_EDITABLE(s->entry));
    char *full=strchr(name,'.') ? g_strdup(name) : g_strconcat(name,".txt",NULL);
    s->path=g_build_filename(e.directory,full,NULL);
    g_free(full);
    write_doc(s,FALSE);
}

static void pick(gboolean directory, Save *s);
static void choose_destination(int response,void *data) {
    if (response==GTK_RESPONSE_ACCEPT) pick(TRUE,data);
    else finish_save(data);
}

char *timestamp_name(void) {
    GDateTime *now=g_date_time_new_now_local();
    char *name=g_date_time_format(now,"%Y-%m-%d_%H-%M-%S.txt");
    g_date_time_unref(now);
    return name;
}

static void ask_name(Save *s) {
    if (!e.directory) {
        dialog("Save file","Choose where to save new files.","Choose folder",NULL,choose_destination,s,DIALOG_NORMAL);
        return;
    }
    char *name=timestamp_name();
    s->entry=gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(s->entry),name);
    gtk_editable_set_width_chars(GTK_EDITABLE(s->entry),16);
    gtk_editable_set_max_width_chars(GTK_EDITABLE(s->entry),32);
    g_free(name);
    dialog("Save file",e.directory,"Save",s->entry,named,s,DIALOG_NORMAL);
}

void save_doc(Document *d,gboolean close_after) {
    Save *s=g_new0(Save,1);
    s->doc=d; s->close_after=close_after;
    if (!d->path) ask_name(s);
    else { s->path=g_strdup(d->path); write_doc(s,FALSE); }
}

// GtkFileChooserNative supports desktop portals and the GTK 4.6 ABI.
static void chosen(GtkNativeDialog *dialog,int response,void *data) {
    Save *s=data;
    GtkFileChooser *chooser=GTK_FILE_CHOOSER(dialog);
    gboolean directory=gtk_file_chooser_get_action(chooser)==GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER;
    GFile *file=response==GTK_RESPONSE_ACCEPT ? gtk_file_chooser_get_file(chooser) : NULL;
    g_object_unref(dialog);
    if (!file) {
        if (s) finish_save(s);
        return;
    }
    char *path=g_file_get_path(file);
    g_object_unref(file);
    if (!directory) { open_path(path); g_free(path); return; }
    if (!path) {
        error_message("Choose a local directory.");
        if (s) finish_save(s);
        return;
    }
    g_free(e.directory); e.directory=path;
    watch_directory();
    save_config();
    if (e.folder) gtk_button_set_label(GTK_BUTTON(e.folder),path);
    if (s) ask_name(s);
}

static void pick(gboolean directory,Save *s) {
    GtkFileChooserNative *dlg=gtk_file_chooser_native_new(
        directory ? "Choose save directory" : "Open file",GTK_WINDOW(e.window),
        directory ? GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER : GTK_FILE_CHOOSER_ACTION_OPEN,
        directory ? "Select" : "Open","Cancel");
    gtk_native_dialog_set_modal(GTK_NATIVE_DIALOG(dlg),TRUE);
    const char *docs=g_get_user_special_dir(G_USER_DIRECTORY_DOCUMENTS);
    char *path=e.directory ? g_strdup(e.directory) : g_build_filename(docs ? docs : g_get_home_dir(),"wrrite",NULL);
    if (!e.directory && directory) g_mkdir_with_parents(path,0700);
    GFile *dir=g_file_new_for_path(path);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dlg),dir,NULL);
    g_object_unref(dir); g_free(path);
    CONNECT(dlg,"response",chosen,s);
    gtk_native_dialog_show(GTK_NATIVE_DIALOG(dlg));
}
void choose_file(gboolean directory) { pick(directory,NULL); }

static void close_response(int response,void *data) {
    if (response==GTK_RESPONSE_ACCEPT) save_doc(data,TRUE);
    else if (response==GTK_RESPONSE_REJECT) remove_doc(data);
}
void request_close(Document *d) {
    if (sole_empty_draft(d)) return;
    if (!d->dirty) { remove_doc(d); return; }
    char *msg=g_strdup_printf("Save changes to %s?",d->name);
    dialog("Unsaved changes",msg,"Save",NULL,close_response,d,DIALOG_DISCARD);
    g_free(msg);
}
