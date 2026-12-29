#include "wrrite.h"

static const char *fonts[]={"Ubuntu Mono","Ubuntu Sans Mono","DejaVu Sans Mono","Liberation Mono","Noto Mono","Monospace",NULL};
static const char *available[6];
static const char *shades[2][5]={
    {"White","Paper","Ivory","Mist","Stone"},
    {"Black","Charcoal","Graphite","Slate","Espresso"}
};
static const int palettes[2][5]={
    {0xffffff,0xfaf9f6,0xf8f5e9,0xf2f4f7,0xeeeeec},
    {0x101010,0x1e1e1e,0x292929,0x1b222c,0x27221f}
};

static void find_fonts(void) {
    PangoFontFamily **list;
    int count,n=0;
    pango_context_list_families(gtk_widget_get_pango_context(e.window),&list,&count);
    gboolean found=FALSE;
    for (int i=0; fonts[i] && n<5; i++) {
        for (int j=0;j<count;j++) {
            if (strcmp(fonts[i],pango_font_family_get_name(list[j]))) continue;
            available[n++]=fonts[i];
            if (!strcmp(e.font,fonts[i])) found=TRUE;
            break;
        }
    }
    g_free(list);
    if (!n) available[0]="Monospace";
    if (!found) { g_free(e.font); e.font=g_strdup(available[0]); }
}

#include "assets.h"

GtkWidget *icon_widget(const char *name) {
    static GdkTexture *textures[sizeof icons / sizeof *icons];
    static const char *fallback[]={"list-add-symbolic","window-close-symbolic","go-previous-symbolic",
        "weather-clear-symbolic","weather-clear-night-symbolic","emblem-system-symbolic","folder-symbolic"};
    for (unsigned i=0;icons[i].name;i++) {
        if (strcmp(icons[i].name,name)) continue;
        if (!textures[i]) {
            GBytes *bytes;
            if (icons[i].pixels) {
                bytes=g_bytes_new_static(icons[i].pixels,32*32*4);
                textures[i]=gdk_memory_texture_new(32,32,GDK_MEMORY_R8G8B8A8,bytes,128);
            } else {
                bytes=g_bytes_new_static(icons[i].svg,strlen(icons[i].svg));
                textures[i]=gdk_texture_new_from_bytes(bytes,NULL);
            }
            g_bytes_unref(bytes);
        }
        if (!textures[i]) return gtk_image_new_from_icon_name(fallback[i]);
        GtkWidget *image=gtk_image_new_from_paintable(GDK_PAINTABLE(textures[i]));
        gtk_image_set_pixel_size(GTK_IMAGE(image),!strcmp(name,"close") ? 16 : 20);
        gtk_widget_add_css_class(image,"drawing");
        return image;
    }
    return gtk_image_new_from_icon_name(name);
}

void apply_style(void) {
    if (!available[0]) find_fonts();
    g_object_set(gtk_settings_get_default(),"gtk-application-prefer-dark-theme",e.dark,NULL);
    if (e.dark) gtk_widget_add_css_class(e.window,"dark");
    else gtk_widget_remove_css_class(e.window,"dark");
    const int *colors=palettes[e.dark];
    int rgb=colors[e.dark ? e.dark_shade : e.shade];
    char *css=g_strdup_printf(
        "@define-color paper #%06x; @define-color sheet rgba(%d,%d,%d,%d.%02d);"
        "@define-color rail alpha(shade(@paper,%s),%d.%02d); @define-color ink %s; @define-color accent %s;"
        ".editor, .preview, .files row {font-family:'%s',monospace; font-size:%dpx;}"
        "%s"
        ".swatch.s0 {background:#%06x;} .swatch.s1 {background:#%06x;}"
        ".swatch.s2 {background:#%06x;} .swatch.s3 {background:#%06x;} .swatch.s4 {background:#%06x;}",
        rgb,rgb>>16,(rgb>>8)&255,rgb&255,e.opacity/100,e.opacity%100,
        e.dark ? "1.25" : "0.94",e.opacity/100,e.opacity%100,e.dark ? "#eeeeee" : "#242424",
        e.dark ? "#8eb9fe" : "#3066a3",e.font,e.size,style,
        colors[0],colors[1],colors[2],colors[3],colors[4]);
    gtk_css_provider_load_from_data(e.css,css,-1);
    g_free(css);
}

static GtkWidget *caption(GtkWidget *box,const char *name,const char *style_name) {
    GtkWidget *label=gtk_label_new(name);
    gtk_label_set_xalign(GTK_LABEL(label),0);
    gtk_widget_add_css_class(label,style_name);
    gtk_box_append(GTK_BOX(box),label);
    return label;
}
void section(GtkWidget *box,const char *name) { caption(box,name,"section"); }

typedef enum {
    THEME, BACKGROUND, OPACITY, FONT, FONT_SIZE, WIDTH, HEIGHT, DIRECTORY, MODE, SHORTCUTS, ROW_COUNT
} Setting;

static struct { GtkWidget *line,*control; } rows[ROW_COUNT];
static GtkWidget *themes[2], *swatches[5], *modes[2];
static Setting selected;
static gboolean syncing;
static double saved_scroll;

static int shade(void) { return e.dark ? e.dark_shade : e.shade; }

static void mark_row(Setting index) {
    if (rows[selected].line) gtk_widget_remove_css_class(rows[selected].line,"selected");
    selected=index;
    gtk_widget_add_css_class(rows[index].line,"selected");
}

static void focus_row(Setting index) {
    mark_row(index);
    GtkWidget *control=rows[index].control;
    if (index==MODE) control=modes[e.service_tabs];
    if (index==THEME) control=themes[e.dark];
    if (index==BACKGROUND) control=swatches[shade()];
    gtk_widget_grab_focus(control);
    GtkWidget *line=rows[index].line;
    double x,y;
    if (gtk_widget_translate_coordinates(line,gtk_widget_get_parent(line),0,0,&x,&y)) {
        GtkAdjustment *v=gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(e.preferences));
        gtk_adjustment_clamp_page(v,y,y+gtk_widget_get_height(line)+8);
    }
}

static void focus_enter(GtkEventControllerFocus *controller,void *data) {
    mark_row(GPOINTER_TO_INT(data));
}

static void press_row(GtkGestureClick *gesture,int count,double x,double y,void *data) {
    mark_row(GPOINTER_TO_INT(data));
}

static void row(GtkWidget *box,Setting index,const char *name,GtkWidget *control) {
    GtkWidget *line=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    gtk_widget_add_css_class(line,"setting");
    rows[index].line=line;
    rows[index].control=control;
    if (name) {
        GtkWidget *label=caption(line,name,"field");
        gtk_widget_set_size_request(label,88,-1);
    }
    gtk_widget_set_hexpand(control,TRUE);
    gtk_box_append(GTK_BOX(line),control);
    gtk_box_append(GTK_BOX(box),line);
    GtkEventController *focus=gtk_event_controller_focus_new();
    CONNECT(focus,"enter",focus_enter,GINT_TO_POINTER(index));
    gtk_widget_add_controller(line,focus);
    GtkGesture *press=gtk_gesture_click_new();
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(press),GTK_PHASE_CAPTURE);
    CONNECT(press,"pressed",press_row,GINT_TO_POINTER(index));
    gtk_widget_add_controller(line,GTK_EVENT_CONTROLLER(press));
}

static void adjust(int direction,gboolean fast) {
    GtkWidget *control=rows[selected].control;
    if (selected==MODE) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(modes[direction>0]),TRUE);
        focus_row(MODE);
    } else if (selected==THEME) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(themes[direction>0]),TRUE);
        focus_row(THEME);
    } else if (selected==BACKGROUND) {
        int i=(shade()+direction+5)%5;
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(swatches[i]),TRUE);
        focus_row(BACKGROUND);
    } else if (selected==FONT) {
        int n=0;
        while (available[n]) n++;
        int i=gtk_drop_down_get_selected(GTK_DROP_DOWN(control));
        gtk_drop_down_set_selected(GTK_DROP_DOWN(control),(i+direction+n)%n);
    } else if (selected==OPACITY || selected==FONT_SIZE || selected==WIDTH || selected==HEIGHT) {
        int step=(selected==WIDTH || selected==HEIGHT) ? 10 : 1;
        if (fast) step*=selected==FONT_SIZE ? 5 : 10;
        GtkRange *range=GTK_RANGE(control);
        gtk_range_set_value(range,gtk_range_get_value(range)+direction*step);
    }
}

gboolean settings_key(guint key,GdkModifierType mods) {
    View view=current_view();
    if ((view!=SETTINGS && view!=KEYS) || e.veil ||
        (mods&(GDK_CONTROL_MASK|GDK_ALT_MASK|GDK_SUPER_MASK))) return FALSE;
    if (view==KEYS || (!e.modal && e.shortcuts && gtk_stack_get_visible_child(GTK_STACK(e.settings))==e.shortcuts)) {
        if (key==GDK_KEY_Escape) {
            if (e.modal) close_modal();
            else back_settings();
            return TRUE;
        }
        if (key==GDK_KEY_Up || key==GDK_KEY_Down) {
            GtkAdjustment *v=gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(e.shortcuts));
            gtk_adjustment_set_value(v,gtk_adjustment_get_value(v)+(key==GDK_KEY_Up ? -40 : 40));
            return TRUE;
        }
        return FALSE;
    }
    GtkWidget *focus=gtk_window_get_focus(GTK_WINDOW(e.window));
    if (focus && gtk_widget_get_native(focus)!=GTK_NATIVE(e.window)) return FALSE;
    gboolean shift=mods&GDK_SHIFT_MASK;
    switch (key) {
    case GDK_KEY_Up:
    case GDK_KEY_Down:
    case GDK_KEY_Tab:
    case GDK_KEY_ISO_Left_Tab: {
        gboolean prev=key==GDK_KEY_Up || key==GDK_KEY_ISO_Left_Tab || (key==GDK_KEY_Tab && shift);
        focus_row((selected+(prev ? ROW_COUNT-1 : 1))%ROW_COUNT);
        return TRUE;
    }
    case GDK_KEY_Left:
    case GDK_KEY_Right:
        adjust(key==GDK_KEY_Left ? -1 : 1,shift);
        return TRUE;
    case GDK_KEY_Return:
    case GDK_KEY_KP_Enter:
    case GDK_KEY_space:
        if (selected==MODE) adjust(e.service_tabs ? -1 : 1,FALSE);
        else if (selected==THEME || selected==BACKGROUND) adjust(selected==THEME && e.dark ? -1 : 1,FALSE);
        else if (selected==DIRECTORY || selected==SHORTCUTS || selected==FONT)
            gtk_widget_activate(rows[selected].control);
        return TRUE;
    default:
        return FALSE;
    }
}

static void changed(GtkRange *widget,void *data) {
    int *value=data;
    int next=(int)gtk_range_get_value(widget);
    if (value==&e.width || value==&e.height) {
        int rounded=((next+5)/10)*10;
        if (next!=rounded) {
            gtk_range_set_value(widget,rounded);
            return;
        }
    }
    *value=next;
    if (value==&e.size || value==&e.opacity) apply_style();
    schedule_config();
}

static char *scale_value(GtkScale *scale,double value,void *data) {
    return g_strdup_printf("%.0f%s",value,(const char *)data);
}

static GtkWidget *slider(int *value,int low,int high,int step) {
    if (high<*value) high=((*value+9)/10)*10;
    GtkWidget *w=gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL,low,high,step);
    gtk_scale_set_draw_value(GTK_SCALE(w),TRUE);
    gtk_scale_set_value_pos(GTK_SCALE(w),GTK_POS_RIGHT);
    gtk_scale_set_format_value_func(GTK_SCALE(w),scale_value,value==&e.opacity ? "%" : " px",NULL);
    gtk_range_set_value(GTK_RANGE(w),*value);
    CONNECT(w,"value-changed",changed,value);
    return w;
}

static void font_changed(GtkDropDown *w,GParamSpec *ps,void *data) {
    guint index=gtk_drop_down_get_selected(w);
    if (index>=5 || !available[index]) return;
    g_free(e.font);
    e.font=g_strdup(available[index]);
    apply_style();
    schedule_config();
}

static void toggled(GtkToggleButton *button,void *data) {
    if (syncing || !gtk_toggle_button_get_active(button)) return;
    int index=GPOINTER_TO_INT(data);
    if (index<2) {
        e.dark=index;
        syncing=TRUE;
        for (int i=0;i<5;i++) gtk_widget_set_tooltip_text(swatches[i],shades[e.dark][i]);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(swatches[shade()]),TRUE);
        syncing=FALSE;
    } else if (e.dark) e.dark_shade=index-2;
    else e.shade=index-2;
    apply_style();
    schedule_config();
}

static GtkWidget *choices(gboolean theme) {
    GtkWidget *line=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,7);
    gtk_widget_set_halign(line,GTK_ALIGN_END);
    GtkToggleButton *first=NULL;
    for (int i=0;i<(theme?2:5);i++) {
        GtkWidget *b=gtk_toggle_button_new();
        if (theme) themes[i]=b; else swatches[i]=b;
        gtk_widget_add_css_class(b,theme?"theme":"swatch");
        if (theme) gtk_button_set_child(GTK_BUTTON(b),icon_widget(i?"moon":"sun"));
        else {
            char cls[]="s0";
            cls[1]+=i;
            gtk_widget_add_css_class(b,cls);
            gtk_button_set_label(GTK_BUTTON(b),"✓");
        }
        gtk_widget_set_tooltip_text(b,theme ? (i?"Dark":"Light") : shades[e.dark][i]);
        if (first) gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(b),first);
        else first=GTK_TOGGLE_BUTTON(b);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b),i==(theme?e.dark:shade()));
        CONNECT(b,"toggled",toggled,GINT_TO_POINTER(theme?i:i+2));
        gtk_box_append(GTK_BOX(line),b);
    }
    return line;
}

static void browse(GtkWidget *w,void *data) { choose_file(TRUE); }
static void activate_settings(GtkWidget *w,void *data) { show_settings(); }
static void close_clicked(GtkWidget *w,void *data) { close_settings(); }
static void back_clicked(GtkWidget *w,void *data) { back_settings(); }

static GtkWidget *page(GtkWidget **scroll) {
    *scroll=gtk_scrolled_window_new();
    // Keep the gutters outside the viewport so focus scrolling cannot consume them.
    gtk_widget_set_margin_top(*scroll,32);
    gtk_widget_set_margin_bottom(*scroll,32);
    GtkScrolledWindow *sw=GTK_SCROLLED_WINDOW(*scroll);
    gtk_scrolled_window_set_policy(sw,GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
    GtkWidget *box=gtk_box_new(GTK_ORIENTATION_VERTICAL,10);
    gtk_widget_add_css_class(box,"page");
    gtk_scrolled_window_set_child(sw,box);
    gtk_stack_add_child(GTK_STACK(e.settings),*scroll);
    return box;
}

static gboolean page_width(GtkOverlay *host,GtkWidget *child,GtkAllocation *rect,void *data) {
    int width=gtk_widget_get_width(GTK_WIDGET(host));
    rect->width=width>560 ? 560 : width;
    rect->height=gtk_widget_get_height(GTK_WIDGET(host));
    rect->x=(width-rect->width)/2;
    rect->y=0;
    if (GTK_WIDGET(host)==e.files_host) {
        rect->y=rect->height<320 ? 8 : 32;
        rect->height=MAX(0,rect->height-2*rect->y);
    }
    return TRUE;
}

void back_settings(void) {
    gboolean was_shortcuts=e.shortcuts && gtk_stack_get_visible_child(GTK_STACK(e.settings))==e.shortcuts;
    gtk_stack_set_visible_child(GTK_STACK(e.settings),e.preferences);
    if (e.active==SETTINGS && was_shortcuts) {
        focus_row(SHORTCUTS);
        gtk_adjustment_set_value(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(e.preferences)),saved_scroll);
    }
}

static void shortcuts(GtkWidget *w,void *data) {
    if (current_view()!=SETTINGS || e.veil) return;
    if (!e.shortcuts) {
        GtkWidget *box=page(&e.shortcuts);
        GtkWidget *back=e.back=gtk_button_new();
        CONNECT(back,"clicked",back_clicked,NULL);
        GtkWidget *line=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,6);
        gtk_box_append(GTK_BOX(line),icon_widget("back"));
        gtk_box_append(GTK_BOX(line),gtk_label_new("Back"));
        gtk_button_set_child(GTK_BUTTON(back),line);
        gtk_widget_add_css_class(back,"back");
        gtk_widget_set_halign(back,GTK_ALIGN_START);
        gtk_box_append(GTK_BOX(box),back);
        e.page_titles[KEYS]=caption(box,"Keyboard Shortcuts","heading");
        fill_shortcuts(box);
    }
    if (e.modal) { show_modal(KEYS); return; }
    saved_scroll=gtk_adjustment_get_value(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(e.preferences)));
    gtk_stack_set_visible_child(GTK_STACK(e.settings),e.shortcuts);
    gtk_widget_grab_focus(e.back);
}

GtkWidget *page_host(GtkWidget *child) {
    GtkWidget *host=gtk_overlay_new();
    gtk_widget_add_css_class(host,"preferences");
    gtk_overlay_add_overlay(GTK_OVERLAY(host),child);
    CONNECT(host,"get-child-position",page_width,NULL);
    gtk_stack_add_child(GTK_STACK(e.stack),host);
    return host;
}

static void switch_mode(GtkToggleButton *toggle,void *data) {
    if (!gtk_toggle_button_get_active(toggle)) return;
    if (e.files_tab) close_files();
    if (e.settings_tab) close_settings();
    close_modals();
    e.service_tabs=GPOINTER_TO_INT(data);
    schedule_config();
    if (e.veil) return;
    show_settings();
    focus_row(MODE);
}

static GtkWidget *mode_choices(void) {
    GtkWidget *line=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,6);
    gtk_widget_set_halign(line,GTK_ALIGN_END);
    for (int i=0;i<2;i++) {
        modes[i]=gtk_toggle_button_new_with_label(i ? "Tabs" : "Modal");
        GtkToggleButton *toggle=GTK_TOGGLE_BUTTON(modes[i]);
        gtk_widget_add_css_class(modes[i],"service-mode");
        if (i) gtk_toggle_button_set_group(toggle,GTK_TOGGLE_BUTTON(modes[0]));
        gtk_toggle_button_set_active(toggle,i==e.service_tabs);
        CONNECT(toggle,"toggled",switch_mode,GINT_TO_POINTER(i));
        gtk_box_append(GTK_BOX(line),modes[i]);
    }
    return line;
}

static void build_settings(void) {
    e.settings=gtk_stack_new();
    e.settings_host=page_host(e.settings);
    GtkWidget *box=page(&e.preferences);
    gtk_widget_add_css_class(box,"settings-page");
    e.page_titles[SETTINGS]=caption(box,"Settings","heading");
    section(box,"Appearance");
    e.shades=choices(FALSE);
    row(box,THEME,"Theme",choices(TRUE));
    row(box,BACKGROUND,"Background",e.shades);
    row(box,OPACITY,"Opacity",slider(&e.opacity,20,100,1));
    section(box,"Editor");
    guint index=0;
    while (available[index] && strcmp(available[index],e.font)) index++;
    GtkWidget *fonts_menu=gtk_drop_down_new_from_strings(available);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(fonts_menu),index);
    CONNECT(fonts_menu,"notify::selected",font_changed,NULL);
    row(box,FONT,"Font",fonts_menu);
    row(box,FONT_SIZE,"Font size",slider(&e.size,10,36,1));
    GtkWidget *preview=caption(box,"The quick brown fox jumps over the lazy dog.","preview");
    gtk_label_set_ellipsize(GTK_LABEL(preview),PANGO_ELLIPSIZE_END);
    section(box,"Window · next launch");
    row(box,WIDTH,"Width",slider(&e.width,320,3840,10));
    row(box,HEIGHT,"Height",slider(&e.height,240,2160,10));
    section(box,"Files");
    e.folder=gtk_button_new_with_label(e.directory ? e.directory : "Choose…");
    GtkLabel *label=GTK_LABEL(gtk_button_get_child(GTK_BUTTON(e.folder)));
    gtk_label_set_ellipsize(label,PANGO_ELLIPSIZE_MIDDLE);
    gtk_label_set_max_width_chars(label,30);
    CONNECT(e.folder,"clicked",browse,NULL);
    row(box,DIRECTORY,"Save directory",e.folder);
    section(box,"Interface");
    row(box,MODE,"Service windows",mode_choices());
    GtkWidget *keys=gtk_button_new_with_label("Keyboard Shortcuts    →");
    CONNECT(keys,"clicked",shortcuts,NULL);
    row(box,SHORTCUTS,NULL,keys);
}

static gboolean scroll_settings(void *data) {
    if (e.settings_tab && e.active==SETTINGS) reveal_tab(e.settings_tab);
    return FALSE;
}

void focus_settings(void) {
    focus_row(selected);
}

void show_settings(void) {
    if (!e.settings) build_settings();
    if (!e.service_tabs) {
        if (!modal_contains(SETTINGS)) mark_row(THEME);
        show_modal(SETTINGS);
        return;
    }
    gboolean fresh=!e.settings_tab;
    if (fresh)
        e.settings_tab=make_tab(gtk_label_new("Settings"),FALSE,G_CALLBACK(activate_settings),G_CALLBACK(close_clicked),NULL);
    hide_search();
    if (e.active!=SETTINGS) checkpoint();
    if (e.files_tab) gtk_widget_remove_css_class(e.files_tab,"active");
    e.active=SETTINGS;
    gtk_widget_remove_css_class(e.current->tab,"active");
    gtk_widget_add_css_class(e.settings_tab,"active");
    gtk_stack_set_visible_child(GTK_STACK(e.stack),e.settings_host);
    if (e.shortcuts && gtk_stack_get_visible_child(GTK_STACK(e.settings))==e.shortcuts)
        gtk_widget_grab_focus(e.back);
    else focus_row(fresh ? THEME : selected);
    g_timeout_add(40,scroll_settings,NULL);
}

void close_settings(void) {
    flush_config();
    if (e.active==SETTINGS) select_doc(e.current);
    gtk_box_remove(GTK_BOX(e.tabs),e.settings_tab);
    e.settings_tab=NULL;
    back_settings();
}
