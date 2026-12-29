#include "wrrite.h"
#include <stdio.h>

static void clear_matches(Document *d) {
    GtkTextIter a,b;
    gtk_text_buffer_get_bounds(d->buffer,&a,&b);
    gtk_text_buffer_remove_tag_by_name(d->buffer,"match",&a,&b);
}

int find_matches(GtkTextBuffer *buf,const char *q,int step,int *total) {
    GtkTextIter it,a,b,cursor,first,last,hit,end;
    int n=0,index=0;
    *total=0;
    if (!*q) return 0;
    gtk_text_buffer_get_start_iter(buf,&it);
    if (!gtk_text_buffer_get_selection_bounds(buf,&cursor,&end))
        gtk_text_buffer_get_iter_at_mark(buf,&cursor,gtk_text_buffer_get_insert(buf));
    while (gtk_text_iter_forward_search(&it,q,GTK_TEXT_SEARCH_CASE_INSENSITIVE,&a,&b,NULL)) {
        n++;
        gtk_text_buffer_apply_tag_by_name(buf,"match",&a,&b);
        if (n==1) { first=a; last=b; }
        int cmp=gtk_text_iter_compare(&a,&cursor);
        if (step<0 ? cmp<0 : (!index && cmp>=step)) {
            index=n; hit=a; end=b;
        }
        it=b;
    }
    if (n && !index) {
        if (step<0) {
            gtk_text_buffer_get_end_iter(buf,&it);
            gtk_text_iter_backward_search(&it,q,GTK_TEXT_SEARCH_CASE_INSENSITIVE,&hit,&end,NULL);
            index=n;
        } else { hit=first; end=last; index=1; }
    }
    if (index) gtk_text_buffer_select_range(buf,&hit,&end);
    *total=n;
    return index;
}

static gboolean search(void *direction) {
    e.search_timer=0;
    Document *d=e.current;
    clear_matches(d);
    const char *q=gtk_editable_get_text(GTK_EDITABLE(e.query));
    gtk_label_set_text(GTK_LABEL(e.count),"");
    if (!*q || !gtk_widget_get_visible(e.find)) return FALSE;
    int n;
    int index=find_matches(d->buffer,q,GPOINTER_TO_INT(direction),&n);
    if (index)
        gtk_text_view_scroll_to_mark(GTK_TEXT_VIEW(d->view),gtk_text_buffer_get_insert(d->buffer),0.1,FALSE,0,0);
    char info[48];
    g_snprintf(info,sizeof info,"%d / %d",index,n);
    gtk_label_set_text(GTK_LABEL(e.count),info);
    return FALSE;
}

void refresh_search(void) {
    if (e.search_timer) g_source_remove(e.search_timer);
    e.search_timer=0;
    if (gtk_widget_get_visible(e.find)) e.search_timer=g_timeout_add(90,search,NULL);
}
static void navigate(GtkWidget *widget,void *data) {
    if (e.search_timer) g_source_remove(e.search_timer);
    search(data);
}
static void hide_find(GtkWidget *widget,void *data) {
    gtk_widget_set_visible(e.find,FALSE);
    refresh_search();
    clear_matches(e.current);
    gtk_widget_grab_focus(e.current->view);
}
void hide_search(void) {
    if (gtk_widget_get_visible(e.find)) hide_find(NULL,NULL);
}

static gboolean find_key(GtkEventControllerKey *keys,guint key,guint code,GdkModifierType mods,void *data) {
    if (e.veil) {
        if (key!=GDK_KEY_Escape) return FALSE;
        dismiss_card();
        return TRUE;
    }
    if (e.modal) {
        GtkWidget *focus=gtk_window_get_focus(GTK_WINDOW(e.window));
        if (focus && gtk_widget_get_native(focus)!=GTK_NATIVE(e.window)) return FALSE;
        if (key==GDK_KEY_Escape) {
            if (e.file_menu && gtk_widget_get_visible(e.file_menu))
                gtk_popover_popdown(GTK_POPOVER(e.file_menu));
            else close_modal();
            return TRUE;
        }
    }
    // Capture before the text view or a settings control can move keyboard focus.
    const char *action=tab_shortcut(key,mods);
    if (action) {
        g_action_group_activate_action(G_ACTION_GROUP(e.window),action,NULL);
        return TRUE;
    }
    if (current_view()==FILES) return files_key(key,mods);
    if (current_view()==SETTINGS || current_view()==KEYS) return settings_key(key,mods);
    if (key==GDK_KEY_Escape && gtk_widget_get_visible(e.find)) {
        hide_find(NULL,NULL);
        return TRUE;
    }
    GtkWidget *focus=gtk_window_get_focus(GTK_WINDOW(e.window));
    if (!focus || !gtk_widget_is_ancestor(focus,e.query)) return FALSE;
    if (key!=GDK_KEY_Return && key!=GDK_KEY_KP_Enter) return FALSE;
    navigate(NULL,GINT_TO_POINTER((mods&GDK_SHIFT_MASK) ? -1 : 1));
    return TRUE;
}
static void query_changed(GtkEditable *entry,void *data) { refresh_search(); }
void build_search(void) {
    e.find=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,5);
    gtk_widget_add_css_class(e.find,"search");
    e.query=gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(e.query),"Find…");
    gtk_widget_set_hexpand(e.query,TRUE);
    e.count=gtk_label_new("");
    gtk_box_append(GTK_BOX(e.find),e.query);
    gtk_box_append(GTK_BOX(e.find),e.count);
    gtk_box_append(GTK_BOX(e.find),button("go-up-symbolic","Previous",G_CALLBACK(navigate),GINT_TO_POINTER(-1)));
    gtk_box_append(GTK_BOX(e.find),button("go-down-symbolic","Next",G_CALLBACK(navigate),GINT_TO_POINTER(1)));
    gtk_box_append(GTK_BOX(e.find),button("window-close-symbolic","Close",G_CALLBACK(hide_find),NULL));
    CONNECT(e.query,"changed",query_changed,NULL);
    GtkEventController *keys=gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(keys,GTK_PHASE_CAPTURE);
    CONNECT(keys,"key-pressed",find_key,NULL);
    gtk_widget_add_controller(e.window,keys);
    gtk_widget_set_visible(e.find,FALSE);
}

// Reserve the wider of the two weights even while the title is inactive.
static void size_title(GtkWidget *label,GParamSpec *ps,void *frame) {
    PangoLayout *layout=gtk_widget_create_pango_layout(label,gtk_label_get_text(GTK_LABEL(label)));
    PangoFontDescription *font=pango_font_description_new();
    pango_font_description_set_absolute_size(font,16.0*PANGO_SCALE);
    int width=0;
    for (int weight=PANGO_WEIGHT_NORMAL;weight<=PANGO_WEIGHT_MEDIUM;weight+=100) {
        pango_font_description_set_weight(font,weight);
        pango_layout_set_font_description(layout,font);
        int measured;
        pango_layout_get_pixel_size(layout,&measured,NULL);
        if (measured>width) width=measured;
    }
    pango_font_description_free(font);
    g_object_unref(layout);
    width+=6;
    // The title padding, close button and divider occupy another 46 px.
    gtk_widget_set_size_request(frame,width<54 ? 54 : width>194 ? 194 : width,-1);
}

void update_label(Document *d) {
    char *s=g_strconcat(d->name,d->dirty ? " •" : "",NULL);
    gtk_label_set_text(GTK_LABEL(d->label),s);
    gtk_widget_set_tooltip_text(d->tab,d->path ? d->path : d->name);
    g_free(s);
}

static gboolean reveal(void *data) {
    Document *d=data;
    d->restore=0;
    if (d!=e.current) return FALSE;
    GtkAdjustment *v=gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(d->page));
    if (d->scroll>0) {
        gtk_adjustment_set_value(v,d->scroll);
        d->scroll=0;
    }
    if (e.active==DOCUMENT) reveal_tab(d->tab);
    return FALSE;
}

void reveal_tab(GtkWidget *tab) {
    GtkAdjustment *h=gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(e.strip));
    double x,y;
    if (gtk_widget_translate_coordinates(tab,e.tabs,0,0,&x,&y))
        gtk_adjustment_clamp_page(h,x,x+gtk_widget_get_width(tab));
}

void select_doc(Document *d) {
    if (e.active==SETTINGS) gtk_widget_remove_css_class(e.settings_tab,"active");
    if (e.active==FILES) gtk_widget_remove_css_class(e.files_tab,"active");
    e.active=DOCUMENT;
    if (e.current && e.current!=d) {
        gtk_widget_remove_css_class(e.current->tab,"active");
        if (gtk_widget_get_visible(e.find)) clear_matches(e.current);
    }
    e.current=d;
    gtk_widget_add_css_class(d->tab,"active");
    gtk_stack_set_visible_child(GTK_STACK(e.stack),d->page);
    if (!e.veil && !e.modal) gtk_widget_grab_focus(d->view);
    if (!d->restore) d->restore=g_timeout_add(40,reveal,d);
    refresh_search();
    if (!e.loading) checkpoint();
}
static gboolean history_key(GtkEventControllerKey *keys,guint key,guint code,GdkModifierType mods,void *data) {
    if (!(mods&GDK_CONTROL_MASK) || (mods&GDK_ALT_MASK) || gdk_keyval_to_lower(key)!=GDK_KEY_z)
        return FALSE;
    Document *d=data;
    if (mods&GDK_SHIFT_MASK) {
        if (gtk_text_buffer_get_can_redo(d->buffer)) gtk_text_buffer_redo(d->buffer);
    } else if (gtk_text_buffer_get_can_undo(d->buffer)) gtk_text_buffer_undo(d->buffer);
    return TRUE;
}
static void activate_tab(GtkWidget *w,void *data) { select_doc(data); }
static void close_tab(GtkWidget *w,void *data) { request_close(data); }

GtkWidget *make_tab(GtkWidget *label,gboolean shorten,GCallback activate,GCallback close,void *data) {
    GtkWidget *tab=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,0);
    gtk_widget_add_css_class(tab,"tab");
    GtkWidget *open=gtk_button_new();
    gtk_widget_add_css_class(open,"title-button");
    GtkWidget *frame=gtk_overlay_new();
    if (shorten) {
        gtk_label_set_ellipsize(GTK_LABEL(label),PANGO_ELLIPSIZE_MIDDLE);
        gtk_overlay_add_overlay(GTK_OVERLAY(frame),label);
    } else {
        // Settings always contributes its full natural width, including at large text scales.
        gtk_overlay_set_child(GTK_OVERLAY(frame),label);
    }
    gtk_button_set_child(GTK_BUTTON(open),frame);
    CONNECT(label,"notify::label",size_title,frame);
    g_signal_connect(open,"clicked",activate,data);
    gtk_box_append(GTK_BOX(tab),open);
    GtkWidget *cross=button("close","Close tab",close,data);
    gtk_widget_add_css_class(cross,"close");
    gtk_box_append(GTK_BOX(tab),cross);
    gtk_box_append(GTK_BOX(e.tabs),tab);
    size_title(label,NULL,frame);
    return tab;
}

Document *add_doc(const char *path,const char *name,const char *text,char *etag) {
    Document *d=g_new0(Document,1);
    d->path=g_strdup(path);
    d->etag=etag;
    d->name=name ? g_strdup(name) : path ? g_path_get_basename(path) : new_draft_name();
    d->id=g_uuid_string_random();
    d->view=gtk_text_view_new();
    gtk_widget_add_css_class(d->view,"editor");
    GtkTextView *view=GTK_TEXT_VIEW(d->view);
    gtk_text_view_set_wrap_mode(view,GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_left_margin(view,16);
    gtk_text_view_set_right_margin(view,16);
    gtk_text_view_set_top_margin(view,16);
    gtk_text_view_set_bottom_margin(view,16);
    d->buffer=gtk_text_view_get_buffer(view);
    GtkEventController *keys=gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(keys,GTK_PHASE_CAPTURE);
    CONNECT(keys,"key-pressed",history_key,d);
    gtk_widget_add_controller(d->view,keys);
    gtk_text_buffer_set_enable_undo(d->buffer,FALSE);
    gtk_text_buffer_set_text(d->buffer,text,-1);
    gtk_text_buffer_set_enable_undo(d->buffer,TRUE);
    gtk_text_buffer_create_tag(d->buffer,"match","background","#ffda78","foreground","#202020",NULL);
    GtkTextIter start;
    gtk_text_buffer_get_start_iter(d->buffer,&start);
    gtk_text_buffer_place_cursor(d->buffer,&start);
    track_document(d,text);
    d->page=gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(d->page),d->view);
    gtk_stack_add_child(GTK_STACK(e.stack),d->page);
    d->label=gtk_label_new("");
    d->tab=make_tab(d->label,TRUE,G_CALLBACK(activate_tab),G_CALLBACK(close_tab),d);
    if (e.settings_tab)
        gtk_box_reorder_child_after(GTK_BOX(e.tabs),e.settings_tab,d->tab);
    if (e.files_tab)
        gtk_box_reorder_child_after(GTK_BOX(e.tabs),e.files_tab,d->tab);
    g_ptr_array_add(e.docs,d);
    update_label(d);
    select_doc(d);
    return d;
}

void remove_doc(Document *d) {
    guint i=0;
    if (!g_ptr_array_find(e.docs,d,&i)) return;
    View keep=e.active;
    if (d->restore) g_source_remove(d->restore);
    g_ptr_array_remove_index(e.docs,i);
    normalize_draft();
    if (e.current==d) e.current=NULL;
    gtk_stack_remove(GTK_STACK(e.stack),d->page);
    gtk_box_remove(GTK_BOX(e.tabs),d->tab);
    if (!e.docs->len) add_doc(NULL,NULL,"",NULL);
    else if (!e.current) {
        Document *next=e.docs->pdata[i<e.docs->len ? i : i-1];
        if (keep==DOCUMENT) select_doc(next);
        else e.current=next;
    }
    if (keep==SETTINGS && e.active!=SETTINGS) show_settings();
    if (keep==FILES && e.active!=FILES) show_files();
    if (checkpoint()) {
        char *draft=g_build_filename(e.drafts,d->id,NULL);
        remove(draft); g_free(draft);
    }
    g_free(d->saved_text);
    g_free(d->name); g_free(d->path); g_free(d->etag); g_free(d->id); g_free(d);
}
