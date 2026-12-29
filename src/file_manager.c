#include "wrrite.h"

typedef enum { OPEN, CREATE, DUPLICATE, COPY, RENAME, TRASH, REFRESH } Operation;

static GtkListBoxRow *selected(void) {
    return gtk_list_box_get_selected_row(GTK_LIST_BOX(e.file_list));
}

static const char *row_path(GtkListBoxRow *row) {
    return row ? g_object_get_data(G_OBJECT(row),"path") : NULL;
}

void focus_files(void) {
    if (current_view()!=FILES || e.veil) return;
    GtkListBoxRow *row=selected();
    gtk_widget_grab_focus(row ? GTK_WIDGET(row) : e.file_list);
}

static void select_row(GtkListBoxRow *row) {
    if (row) gtk_list_box_select_row(GTK_LIST_BOX(e.file_list),row);
    focus_files();
}

static gint compare_names(gconstpointer a,gconstpointer b) {
    const char *left=*(char *const *)a,*right=*(char *const *)b;
    g_autofree char *l=g_utf8_casefold(left,-1), *r=g_utf8_casefold(right,-1);
    int order=g_utf8_collate(l,r);
    return order ? order : strcmp(left,right);
}

static void refresh(const char *prefer) {
    if (!e.files_tab && !modal_contains(FILES)) return;
    GtkListBox *list=GTK_LIST_BOX(e.file_list);
    GtkListBoxRow *old=selected();
    int index=old ? gtk_list_box_row_get_index(old) : 0;
    g_autofree char *previous=g_strdup(row_path(old));
    GtkWidget *child;
    while ((child=gtk_widget_get_first_child(e.file_list))) gtk_list_box_remove(list,child);
    gtk_label_set_text(GTK_LABEL(e.directory_label),e.directory ? e.directory : "Choose a save directory in Settings");
    gtk_widget_set_tooltip_text(e.directory_label,e.directory);
    g_autoptr(GError) error=NULL;
    g_autoptr(GDir) dir=e.directory ? g_dir_open(e.directory,0,&error) : NULL;
    g_autoptr(GPtrArray) names=g_ptr_array_new_with_free_func(g_free);
    const char *name;
    while (dir && (name=g_dir_read_name(dir))) {
        if (*name=='.' || !g_utf8_validate(name,-1,NULL)) continue;
        g_autofree char *path=g_build_filename(e.directory,name,NULL);
        if (!g_file_test(path,G_FILE_TEST_IS_SYMLINK) && g_file_test(path,G_FILE_TEST_IS_REGULAR))
            g_ptr_array_add(names,g_strdup(name));
    }
    g_ptr_array_sort(names,compare_names);
    gtk_label_set_text(GTK_LABEL(e.file_status),error ? error->message : dir ? "Ctrl+N — Create file" : "");
    gtk_widget_set_visible(e.file_status,names->len==0);
    int match=-1;
    for (guint i=0;i<names->len;i++) {
        name=names->pdata[i];
        char *path=g_build_filename(e.directory,name,NULL);
        if (!g_strcmp0(path,prefer)) match=i;
        if (!g_strcmp0(path,previous)) index=i;
        GtkWidget *label=gtk_label_new(name);
        gtk_label_set_xalign(GTK_LABEL(label),0);
        gtk_label_set_ellipsize(GTK_LABEL(label),PANGO_ELLIPSIZE_MIDDLE);
        gtk_widget_set_tooltip_text(label,name);
        GtkWidget *row=gtk_list_box_row_new();
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row),label);
        g_object_set_data_full(G_OBJECT(row),"path",path,g_free);
        gtk_list_box_append(list,row);
    }
    if (names->len) {
        index=match>=0 ? match : MIN(index,(int)names->len-1);
        select_row(gtk_list_box_get_row_at_index(list,index));
    } else focus_files();
}

static void renamed(Document *d,const char *path) {
    if (!d) return;
    g_free(d->path);
    g_free(d->name);
    d->path=g_strdup(path);
    d->name=g_path_get_basename(path);
    update_label(d);
    checkpoint();
}

static void disappeared(Document *d) {
    if (!d) return;
    if (!d->dirty) { remove_doc(d); return; }
    // Preserve the buffer and undo history, even for an edit that erased all text.
    char *draft=new_draft_name();
    g_clear_pointer(&d->path,g_free);
    g_clear_pointer(&d->etag,g_free);
    g_clear_pointer(&d->saved_text,g_free);
    g_free(d->name);
    d->name=draft;
    d->pending=TRUE;
    update_label(d);
    checkpoint();
}

// Wait for bursts of replacement events to settle. A dialog can still hold a
// Document pointer, so defer changes to the tab list until it has closed.
typedef struct { char *from,*to; } Change;
static GQueue changes=G_QUEUE_INIT;

static void free_change(Change *change) {
    g_free(change->from);
    g_free(change->to);
    g_free(change);
}

static gboolean reconcile(void *unused) {
    GtkWindow *active=gtk_application_get_active_window(e.app);
    if (e.veil || (e.file_menu && gtk_widget_get_visible(e.file_menu)) ||
        (active && active!=GTK_WINDOW(e.window))) return G_SOURCE_CONTINUE;
    e.refresh_timer=0;
    Change *change;
    g_autofree char *prefer=NULL;
    while ((change=g_queue_pop_head(&changes))) {
        g_autoptr(GFile) file=g_file_new_for_path(change->from);
        g_autoptr(GError) error=NULL;
        g_autoptr(GFileInfo) info=g_file_query_info(file,G_FILE_ATTRIBUTE_STANDARD_TYPE,
                                                     G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS,NULL,&error);
        if (!info && g_error_matches(error,G_IO_ERROR,G_IO_ERROR_NOT_FOUND)) {
            Document *d=lookup(change->from);
            if (change->to && !lookup(change->to) && g_file_test(change->to,G_FILE_TEST_IS_REGULAR)) {
                if ((e.files_tab || modal_contains(FILES)) && !g_strcmp0(change->from,row_path(selected()))) {
                    g_free(prefer);
                    prefer=g_strdup(change->to);
                }
                renamed(d,change->to);
            } else disappeared(d);
        }
        free_change(change);
    }
    refresh(prefer);
    return G_SOURCE_REMOVE;
}

static void changed(GFileMonitor *monitor,GFile *file,GFile *other,GFileMonitorEvent event,void *data) {
    if (event==G_FILE_MONITOR_EVENT_DELETED || event==G_FILE_MONITOR_EVENT_MOVED_OUT ||
        event==G_FILE_MONITOR_EVENT_RENAMED) {
        Change *change=g_new0(Change,1);
        change->from=g_file_get_path(file);
        if (other && event==G_FILE_MONITOR_EVENT_RENAMED) change->to=g_file_get_path(other);
        // Collapse a rapid A → B → C into one move before checking the disk.
        Change *previous=NULL;
        for (GList *link=changes.tail;link;link=link->prev) {
            Change *pending=link->data;
            if (!g_strcmp0(pending->to,change->from)) { previous=pending; break; }
        }
        if (previous && !lookup(change->from)) {
            g_free(previous->to);
            previous->to=g_steal_pointer(&change->to);
            free_change(change);
        } else g_queue_push_tail(&changes,change);
    }
    if (!e.refresh_timer) e.refresh_timer=g_timeout_add(120,reconcile,NULL);
}

void watch_directory(void) {
    if (e.monitor) g_file_monitor_cancel(e.monitor);
    g_clear_object(&e.monitor);
    if (e.refresh_timer) g_source_remove(e.refresh_timer);
    e.refresh_timer=0;
    while (!g_queue_is_empty(&changes)) free_change(g_queue_pop_head(&changes));
    if (e.directory) {
        g_autoptr(GFile) dir=g_file_new_for_path(e.directory);
        e.monitor=g_file_monitor_directory(dir,G_FILE_MONITOR_WATCH_MOVES,NULL,NULL);
        if (e.monitor) CONNECT(e.monitor,"changed",changed,NULL);
    }
    refresh(NULL);
}

static void copy_file(const char *path) {
    g_autoptr(GFile) file=g_file_new_for_path(path);
    g_autofree char *uri=g_file_get_uri(file);
    g_autofree char *uris=g_strconcat(uri,"\r\n",NULL);
    g_autofree char *copy=g_strconcat("copy\n",uri,NULL);
    g_autoptr(GBytes) a=g_bytes_new(uris,strlen(uris)), b=g_bytes_new(copy,strlen(copy));
    GdkContentProvider *formats[]={
        gdk_content_provider_new_for_bytes("text/uri-list",a),
        gdk_content_provider_new_for_bytes("x-special/gnome-copied-files",b)
    };
    g_autoptr(GdkContentProvider) provider=gdk_content_provider_new_union(formats,G_N_ELEMENTS(formats));
    if (!gdk_clipboard_set_content(gtk_widget_get_clipboard(e.window),provider))
        error_message("Could not copy the file to the clipboard.");
}

typedef struct {
    Operation op;
    char *source;
    GtkWidget *entry;
    char *etag;
} Request;

static void complete(int response,void *data) {
    Request *request=data;
    Operation op=request->op;
    g_autofree char *source=request->source;
    g_autofree char *etag=request->etag;
    GtkWidget *entry=request->entry;
    g_free(request);
    if (response!=GTK_RESPONSE_ACCEPT) return;
    g_autoptr(GError) error=NULL;
    g_autoptr(GFile) src=source ? g_file_new_for_path(source) : NULL;
    Document *doc=source ? lookup(source) : NULL;
    if (src) {
        g_autoptr(GFileInfo) info=g_file_query_info(src,"standard::type,etag::value",
                                                     G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS,NULL,&error);
        if (!info || g_file_info_get_file_type(info)!=G_FILE_TYPE_REGULAR ||
            g_strcmp0(etag,g_file_info_get_etag(info))) {
            error_message(error ? error->message : "The file changed. Please try again.");
            return;
        }
    }
    if (op==TRASH) {
        if (doc && doc->dirty && !checkpoint()) return;
        if (!g_file_trash(src,NULL,&error)) { error_message(error->message); return; }
        disappeared(doc);
        refresh(NULL);
        return;
    }
    const char *name=gtk_editable_get_text(GTK_EDITABLE(entry));
    g_autofree char *full=op==CREATE && !strchr(name,'.') ? g_strconcat(name,".txt",NULL) : g_strdup(name);
    g_autofree char *path=g_build_filename(e.directory,full,NULL);
    if (op==RENAME && !strcmp(path,source)) return;
    if (lookup(path)) { error_message("This file is open in another tab."); return; }
    g_autoptr(GFile) dest=g_file_new_for_path(path);
    if (op==CREATE) {
        g_autoptr(GFileOutputStream) out=g_file_create(dest,G_FILE_CREATE_NONE,NULL,&error);
        if (!out || !g_output_stream_close(G_OUTPUT_STREAM(out),NULL,&error)) {
            error_message(error->message);
            return;
        }
        open_selected(path);
    } else if (op==DUPLICATE) {
        if (!g_file_copy(src,dest,G_FILE_COPY_NOFOLLOW_SYMLINKS,NULL,NULL,NULL,&error)) {
            error_message(error->message);
            return;
        }
    } else {
        if (!g_file_move(src,dest,G_FILE_COPY_NOFOLLOW_SYMLINKS,NULL,NULL,NULL,&error)) {
            error_message(error->message);
            return;
        }
        renamed(doc,path);
    }
    refresh(path);
}

static char *duplicate_name(const char *name) {
    const char *ext=strrchr(name,'.');
    if (!ext) ext=name+strlen(name);
    g_autofree char *stem=g_strndup(name,ext-name);
    for (guint i=1;;i++) {
        char *candidate=i==1 ? g_strdup_printf("%s-copy%s",stem,ext)
                             : g_strdup_printf("%s-copy-%u%s",stem,i,ext);
        g_autofree char *path=g_build_filename(e.directory,candidate,NULL);
        if (!g_file_test(path,G_FILE_TEST_EXISTS) && !g_file_test(path,G_FILE_TEST_IS_SYMLINK)) return candidate;
        g_free(candidate);
    }
}

static void run(Operation op) {
    if (e.veil || current_view()!=FILES) return;
    if (op==REFRESH) {
        if (e.monitor) refresh(NULL);
        else watch_directory();
        return;
    }
    if (!e.directory) { choose_file(TRUE); return; }
    const char *path=op==CREATE ? NULL : row_path(selected());
    if (!path && op!=CREATE) return;
    if (path && (!g_file_test(path,G_FILE_TEST_IS_REGULAR) || g_file_test(path,G_FILE_TEST_IS_SYMLINK))) {
        refresh(NULL);
        error_message("The selected file is no longer available.");
        return;
    }
    if (op==OPEN) { open_selected(path); return; }
    if (op==COPY) { copy_file(path); return; }
    Request *request=g_new0(Request,1);
    request->op=op;
    request->source=g_strdup(path);
    if (path) {
        g_autoptr(GFile) file=g_file_new_for_path(path);
        g_autoptr(GFileInfo) info=g_file_query_info(file,G_FILE_ATTRIBUTE_ETAG_VALUE,0,NULL,NULL);
        if (info) request->etag=g_strdup(g_file_info_get_etag(info));
    }
    g_autofree char *name=path ? g_path_get_basename(path) : timestamp_name();
    if (op==TRASH) {
        Document *d=lookup(path);
        g_autofree char *msg=g_strconcat(name,d && d->dirty ? "\nUnsaved changes will be kept as a draft." : "",NULL);
        dialog("Move file to Trash?",msg,"Move to Trash",NULL,complete,request,DIALOG_TRASH);
        return;
    }
    g_autofree char *copy=op==DUPLICATE ? duplicate_name(name) : NULL;
    const char *value=copy ? copy : name;
    request->entry=gtk_entry_new();
    GtkEditable *entry=GTK_EDITABLE(request->entry);
    gtk_editable_set_text(entry,value);
    gtk_editable_set_width_chars(entry,16);
    dialog(op==CREATE ? "Create file" : op==RENAME ? "Rename file" : "Duplicate file",e.directory,
           op==CREATE ? "Create" : op==RENAME ? "Rename" : "Duplicate",request->entry,complete,request,DIALOG_NORMAL);
    const char *ext=strrchr(value,'.');
    if (ext) gtk_editable_select_region(entry,0,g_utf8_pointer_to_offset(value,ext));
}

static const struct { Operation op; guint key; GdkModifierType mods; const char *label; } actions[]={
    {OPEN,GDK_KEY_Return,0,"Open"},
    {CREATE,GDK_KEY_n,GDK_CONTROL_MASK,"Create file"},
    {DUPLICATE,GDK_KEY_d,GDK_CONTROL_MASK,"Duplicate"},
    {COPY,GDK_KEY_c,GDK_CONTROL_MASK,"Copy file"},
    {RENAME,GDK_KEY_F2,0,"Rename"},
    {REFRESH,GDK_KEY_F5,0,"Refresh"},
    {TRASH,GDK_KEY_F8,0,"Move to Trash"}
};

gboolean files_key(guint key,GdkModifierType mods) {
    if (current_view()!=FILES || e.veil || gtk_widget_get_visible(e.file_menu)) return FALSE;
    mods&=gtk_accelerator_get_default_mod_mask();
    if (key==GDK_KEY_KP_Enter) key=GDK_KEY_Return;
    for (guint i=0;i<G_N_ELEMENTS(actions);i++) {
        if (actions[i].key==gdk_keyval_to_lower(key) && actions[i].mods==mods) {
            run(actions[i].op);
            return TRUE;
        }
    }
    if (mods || !selected()) return FALSE;
    int index=gtk_list_box_row_get_index(selected());
    if (key==GDK_KEY_Up) index--;
    else if (key==GDK_KEY_Down) index++;
    else if (key==GDK_KEY_Home) index=0;
    else if (key==GDK_KEY_End) {
        select_row(GTK_LIST_BOX_ROW(gtk_widget_get_last_child(e.file_list)));
        return TRUE;
    } else return FALSE;
    select_row(gtk_list_box_get_row_at_index(GTK_LIST_BOX(e.file_list),MAX(0,index)));
    return TRUE;
}

static void menu_clicked(GtkWidget *button,void *data) {
    gtk_popover_popdown(GTK_POPOVER(e.file_menu));
    run(GPOINTER_TO_INT(data));
}

static void context_menu(GtkGestureClick *gesture,int count,double x,double y,void *data) {
    GtkListBoxRow *row=gtk_list_box_get_row_at_y(GTK_LIST_BOX(e.file_list),y);
    if (row) select_row(row);
    GtkWidget *box=gtk_popover_get_child(GTK_POPOVER(e.file_menu));
    GtkWidget *item=gtk_widget_get_first_child(box);
    for (guint i=0;i<G_N_ELEMENTS(actions);i++,item=gtk_widget_get_next_sibling(item))
        gtk_widget_set_sensitive(item,row || actions[i].op==CREATE || actions[i].op==REFRESH);
    double px,py;
    if (!gtk_widget_translate_coordinates(e.file_list,data,x,y,&px,&py)) return;
    GdkRectangle rect={(int)px,(int)py,1,1};
    gtk_popover_set_pointing_to(GTK_POPOVER(e.file_menu),&rect);
    gtk_popover_popup(GTK_POPOVER(e.file_menu));
}

static void activated(GtkListBox *list,GtkListBoxRow *row,void *data) {
    select_row(row);
    run(OPEN);
}

static GtkWidget *caption(GtkWidget *box,const char *text) {
    GtkWidget *label=gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(label),0);
    gtk_label_set_ellipsize(GTK_LABEL(label),PANGO_ELLIPSIZE_MIDDLE);
    gtk_box_append(GTK_BOX(box),label);
    return label;
}

static void build_files(void) {
    GtkWidget *box=gtk_box_new(GTK_ORIENTATION_VERTICAL,10);
    e.files_box=box;
    e.files_host=page_host(box);
    gtk_widget_add_css_class(box,"page");
    e.page_titles[FILES]=caption(box,"Files");
    gtk_widget_add_css_class(e.page_titles[FILES],"heading");
    e.directory_label=caption(box,"");
    gtk_widget_add_css_class(e.directory_label,"directory");
    e.file_status=caption(box,"");
    GtkWidget *scroll=gtk_scrolled_window_new();
    gtk_widget_set_vexpand(scroll,TRUE);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
    gtk_box_append(GTK_BOX(box),scroll);
    e.file_list=gtk_list_box_new();
    gtk_widget_add_css_class(e.file_list,"files");
    gtk_widget_set_focusable(e.file_list,TRUE);
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(e.file_list),GTK_SELECTION_BROWSE);
    gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(e.file_list),FALSE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll),e.file_list);
    CONNECT(e.file_list,"row-activated",activated,NULL);
    GtkGesture *gesture=gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(gesture),GDK_BUTTON_SECONDARY);
    CONNECT(gesture,"pressed",context_menu,box);
    gtk_widget_add_controller(e.file_list,GTK_EVENT_CONTROLLER(gesture));
    e.file_menu=gtk_popover_new();
    gtk_widget_set_parent(e.file_menu,box);
    gtk_popover_set_has_arrow(GTK_POPOVER(e.file_menu),FALSE);
    GtkWidget *menu=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
    gtk_popover_set_child(GTK_POPOVER(e.file_menu),menu);
    for (guint i=0;i<G_N_ELEMENTS(actions);i++) {
        GtkWidget *item=gtk_button_new();
        gtk_widget_add_css_class(item,"flat");
        GtkWidget *line=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,16);
        gtk_widget_set_hexpand(caption(line,actions[i].label),TRUE);
        g_autofree char *keys=gtk_accelerator_name(actions[i].key,actions[i].mods);
        gtk_box_append(GTK_BOX(line),gtk_shortcut_label_new(keys));
        gtk_button_set_child(GTK_BUTTON(item),line);
        gtk_box_append(GTK_BOX(menu),item);
        CONNECT(item,"clicked",menu_clicked,GINT_TO_POINTER(actions[i].op));
    }
}

static void activate_tab(GtkWidget *button,void *data) { show_files(); }
static void close_tab(GtkWidget *button,void *data) { close_files(); }

static gboolean scroll_files(void *data) {
    if (e.active==FILES) reveal_tab(e.files_tab);
    return G_SOURCE_REMOVE;
}

void show_files(void) {
    if (!e.files_host) build_files();
    if (!e.service_tabs) {
        gboolean fresh=!modal_contains(FILES);
        show_modal(FILES);
        if (fresh) refresh(e.current->path);
        return;
    }
    if (!e.files_tab) {
        e.files_tab=make_tab(gtk_label_new("Files"),FALSE,G_CALLBACK(activate_tab),G_CALLBACK(close_tab),NULL);
        if (e.settings_tab) gtk_box_reorder_child_after(GTK_BOX(e.tabs),e.settings_tab,e.files_tab);
    }
    hide_search();
    if (e.active==DOCUMENT) checkpoint();
    if (e.settings_tab) gtk_widget_remove_css_class(e.settings_tab,"active");
    gtk_widget_remove_css_class(e.current->tab,"active");
    e.active=FILES;
    gtk_widget_add_css_class(e.files_tab,"active");
    gtk_stack_set_visible_child(GTK_STACK(e.stack),e.files_host);
    refresh(e.current->path);
    g_timeout_add(40,scroll_files,NULL);
}

void close_files(void) {
    if (e.active==FILES) select_doc(e.current);
    gtk_box_remove(GTK_BOX(e.tabs),e.files_tab);
    e.files_tab=NULL;
}
