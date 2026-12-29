#include "wrrite.h"

// One frame for all service pages. Covered pages stay mounted in the stack.
static GtkWidget *content(View view) {
    if (view==FILES) return e.files_box;
    return view==SETTINGS ? e.preferences : e.shortcuts;
}

gboolean modal_contains(View view) {
    for (guint i=0;i<e.depth;i++)
        if (e.layers[i]==view) return TRUE;
    return FALSE;
}

static gboolean position(GtkOverlay *overlay,GtkWidget *child,GtkAllocation *rect,void *data) {
    int w=gtk_widget_get_width(GTK_WIDGET(overlay));
    int h=gtk_widget_get_height(GTK_WIDGET(overlay));
    rect->width=CLAMP(w-32,1,560);
    rect->height=CLAMP(h-32,1,480);
    rect->x=(w-rect->width)/2;
    rect->y=(h-rect->height)/2;
    return TRUE;
}

static void clicked(GtkWidget *widget,void *data) { close_modal(); }

static void build_modal(void) {
    e.modal=gtk_overlay_new();
    gtk_widget_add_css_class(e.modal,"service-overlay");
    GtkWidget *frame=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
    gtk_widget_add_css_class(frame,"service");
    gtk_widget_add_css_class(frame,"preferences");
    gtk_overlay_add_overlay(GTK_OVERLAY(e.modal),frame);
    CONNECT(e.modal,"get-child-position",position,NULL);
    GtkWidget *bar=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    gtk_widget_add_css_class(bar,"service-header");
    gtk_box_append(GTK_BOX(frame),bar);
    e.modal_title=gtk_label_new(NULL);
    gtk_widget_add_css_class(e.modal_title,"heading");
    gtk_label_set_xalign(GTK_LABEL(e.modal_title),0);
    gtk_label_set_ellipsize(GTK_LABEL(e.modal_title),PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(e.modal_title,TRUE);
    gtk_box_append(GTK_BOX(bar),e.modal_title);
    e.modal_close=button("close","Close (Esc)",G_CALLBACK(clicked),NULL);
    gtk_widget_add_css_class(e.modal_close,"flat");
    gtk_box_append(GTK_BOX(bar),e.modal_close);
    e.pages=gtk_stack_new();
    gtk_stack_set_hhomogeneous(GTK_STACK(e.pages),FALSE);
    gtk_widget_set_vexpand(e.pages,TRUE);
    gtk_box_append(GTK_BOX(frame),e.pages);
    gtk_widget_set_sensitive(e.body,FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(e.overlay),e.modal);
}

// Return each page to its original tab host when removed from the modal.
static void move_page(View view,gboolean into_modal) {
    GtkWidget *page=content(view);
    g_object_ref(page);
    if (into_modal) {
        if (view==FILES) gtk_overlay_remove_overlay(GTK_OVERLAY(e.files_host),page);
        else gtk_stack_remove(GTK_STACK(e.settings),page);
        // GTK can retain the insensitive state inherited from the disabled editor.
        gtk_widget_set_sensitive(page,FALSE);
        gtk_stack_add_child(GTK_STACK(e.pages),page);
        gtk_widget_set_sensitive(page,TRUE);
    } else {
        gtk_stack_remove(GTK_STACK(e.pages),page);
        if (view==FILES) gtk_overlay_add_overlay(GTK_OVERLAY(e.files_host),page);
        else {
            gtk_stack_add_child(GTK_STACK(e.settings),page);
            if (view==SETTINGS) gtk_stack_set_visible_child(GTK_STACK(e.settings),page);
        }
    }
    gtk_widget_set_visible(e.page_titles[view],!into_modal);
    if (view==KEYS) gtk_widget_set_visible(e.back,!into_modal);
    if (view!=FILES) {
        // Keep the settings gutters outside the scrolling content.
        int margin=into_modal ? (view==SETTINGS ? 16 : 0) : 32;
        gtk_widget_set_margin_top(page,margin);
        gtk_widget_set_margin_bottom(page,margin);
    }
    g_object_unref(page);
}

static double scroll_positions[KEYS+1];

static GtkAdjustment *scroll_adjustment(View view) {
    GtkWidget *scroll=view==FILES ? gtk_widget_get_ancestor(e.file_list,GTK_TYPE_SCROLLED_WINDOW)
                                  : content(view);
    return gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroll));
}

static void reveal_page(gboolean returning) {
    View view=current_view();
    gtk_label_set_text(GTK_LABEL(e.modal_title),gtk_label_get_text(GTK_LABEL(e.page_titles[view])));
    gtk_stack_set_visible_child(GTK_STACK(e.pages),content(view));
    if (view==FILES) focus_files();
    else if (view==SETTINGS) focus_settings();
    else gtk_widget_grab_focus(e.modal_close);
    if (returning) gtk_adjustment_set_value(scroll_adjustment(view),scroll_positions[view]);
}

void show_modal(View view) {
    if (!e.depth) {
        hide_search();
        checkpoint();
        if (e.veil) return;
        build_modal();
    }
    if (modal_contains(view)) {
        while (!e.veil && current_view()!=view) close_modal();
        return;
    }
    if (e.depth) {
        View previous=current_view();
        scroll_positions[previous]=gtk_adjustment_get_value(scroll_adjustment(previous));
    }
    e.layers[e.depth++]=view;
    move_page(view,TRUE);
    reveal_page(FALSE);
}

void close_modal(void) {
    if (!e.depth || e.veil) return;
    View view=e.layers[--e.depth];
    move_page(view,FALSE);
    if (e.depth) reveal_page(TRUE);
    else {
        gtk_overlay_remove_overlay(GTK_OVERLAY(e.overlay),e.modal);
        e.modal=e.pages=e.modal_title=e.modal_close=NULL;
        gtk_widget_set_sensitive(e.body,TRUE);
        gtk_widget_grab_focus(e.current->view);
    }
    if (view==SETTINGS) flush_config();
}

void close_modals(void) {
    while (e.depth && !e.veil) close_modal();
}
