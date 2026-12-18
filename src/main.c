#include "wrrite.h"

static void present(void) {
    if (!e.window) create_window();
    gtk_window_present(GTK_WINDOW(e.window));
    if (e.first && !e.veil) {
        e.first=FALSE;
        choose_file(TRUE);
    }
}
static void activate(GApplication *app,void *data) {
    GtkWindow *modal=gtk_application_get_active_window(e.app);
    if (modal && GTK_WIDGET(modal)!=e.window) gtk_window_present(modal);
    else if (e.window && gtk_widget_get_visible(e.window)) {
        flush_config();
        if (checkpoint()) gtk_widget_set_visible(e.window,FALSE);
    } else present();
}
static void open_files(GApplication *app,GFile **files,int n,const char *hint,void *data) {
    present();
    for (int i=0;i<n;i++) {
        char *path=g_file_get_path(files[i]);
        open_path(path);
        g_free(path);
    }
}
int main(int argc,char **argv) {
    g_set_application_name("wrrite");
    e.app=gtk_application_new("io.github.wrrite.Editor",G_APPLICATION_HANDLES_OPEN);
    CONNECT(e.app,"activate",activate,NULL);
    CONNECT(e.app,"open",open_files,NULL);
    int status=g_application_run(G_APPLICATION(e.app),argc,argv);
    g_object_unref(e.app);
    return status;
}
