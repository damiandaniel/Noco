#include <gtk/gtk.h>
#include <gdk/gdkx.h>
#include <X11/Xatom.h>
#include <gio/gio.h>
#include <gio/gdesktopappinfo.h>
#include <string.h>
#include <time.h>
#include "wallpaper.h"
#include "config.h"
#include "render.h"
#include "theme_css.h"
#include "wintitle.h"
#include "singleton.h"

typedef struct {
    NocoConfig cfg;
    GtkWidget *window;
    GtkWidget *drawing_area;
    GtkWidget *clock_label;
    GtkWidget *ws_box;
    GtkWidget *ws_buttons[9];
    GtkWidget *task_box;
    GtkWidget *pinned_box;
    GtkWidget *start_btn;
    WallpaperCache wc;
    Display *dpy;
    Window root;
    int panel_x, panel_y, panel_w, panel_h;
    int active_workspace;
    Atom net_current_desktop;
    Atom net_wm_strut_partial;
    Atom net_wm_window_type;
    Atom net_wm_window_type_dock;
    Atom net_client_list;
    Atom net_active_window;
    Atom net_wm_desktop;
    Atom net_wm_state;
    Atom net_wm_state_hidden;
    Atom net_wm_name;
} Panel;

static void set_dock_hints(Panel *p) {
    Window win = gdk_x11_window_get_xid(gtk_widget_get_window(p->window));

    Atom dock = p->net_wm_window_type_dock;
    XChangeProperty(p->dpy, win, p->net_wm_window_type, XA_ATOM, 32,
        PropModeReplace, (unsigned char *)&dock, 1);

    long strut[4] = {0, 0, 0, 0};
    long strut_partial[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

    if (p->cfg.panel_position == NOCO_PANEL_TOP) {
        strut[2] = p->panel_h;
        strut_partial[2] = p->panel_h;
        strut_partial[8] = 0;
        strut_partial[9] = p->panel_w;
    } else {
        strut[3] = p->panel_h;
        strut_partial[3] = p->panel_h;
        strut_partial[10] = 0;
        strut_partial[11] = p->panel_w;
    }

    XChangeProperty(p->dpy, p->root, XInternAtom(p->dpy, "_NET_WM_STRUT", False),
        XA_CARDINAL, 32, PropModeReplace, (unsigned char *)strut, 4);
    XChangeProperty(p->dpy, win, p->net_wm_strut_partial, XA_CARDINAL, 32,
        PropModeReplace, (unsigned char *)strut_partial, 12);
}

static gboolean on_draw(GtkWidget *widget, cairo_t *cr, gpointer data) {
    Panel *p = (Panel *)data;
    (void)widget;

    NocoConfig glass_cfg = p->cfg;
    glass_cfg.tint_alpha = p->cfg.panel_tint_alpha;
    glass_cfg.blur_downscale = p->cfg.panel_blur_downscale;

    noco_draw_pseudo_transparent(cr, &p->wc, &glass_cfg,
        p->panel_x, p->panel_y, p->panel_w, p->panel_h, 0, NOCO_CORNER_NONE);

    int border_y = (p->cfg.panel_position == NOCO_PANEL_TOP) ? 0 : p->panel_h - 1;
    cairo_set_source_rgba(cr, 0, 0, 0, p->cfg.border_alpha);
    cairo_rectangle(cr, 0, border_y, p->panel_w, 1);
    cairo_fill(cr);

    return FALSE;
}

static gboolean update_clock(gpointer data) {
    Panel *p = (Panel *)data;
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    char buf[32];
    strftime(buf, sizeof(buf), "%H:%M", tm);
    gtk_label_set_text(GTK_LABEL(p->clock_label), buf);
    return G_SOURCE_CONTINUE;
}

static void refresh_ws_buttons(Panel *p) {
    for (int i = 0; i < 9; i++) {
        GtkStyleContext *ctx = gtk_widget_get_style_context(p->ws_buttons[i]);
        if (i == p->active_workspace) {
            gtk_style_context_add_class(ctx, "noco-accent");
        } else {
            gtk_style_context_remove_class(ctx, "noco-accent");
        }
    }
}

static void on_ws_button_clicked(GtkButton *btn, gpointer data) {
    Panel *p = (Panel *)data;
    int ws = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "ws-index"));

    XEvent ev = {0};
    ev.xclient.type = ClientMessage;
    ev.xclient.window = p->root;
    ev.xclient.message_type = p->net_current_desktop;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = ws;
    ev.xclient.data.l[1] = CurrentTime;
    XSendEvent(p->dpy, p->root, False,
        SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    XFlush(p->dpy);

    p->active_workspace = ws;
    refresh_ws_buttons(p);
}

static void on_start_clicked(GtkButton *btn, gpointer data) {
    (void)btn;
    Panel *p = (Panel *)data;
    noco_toggle_singleton(p->dpy, p->root, "_NOCO_LAUNCHER_WINDOW", p->cfg.launcher_cmd);
}

static Window get_active_window(Panel *p) {
    Atom actual_type;
    int actual_format;
    unsigned long nitems, bytes_after;
    unsigned char *data = NULL;
    Window active = None;

    if (XGetWindowProperty(p->dpy, p->root, p->net_active_window, 0, 1, False,
            XA_WINDOW, &actual_type, &actual_format, &nitems, &bytes_after,
            &data) == Success && data) {
        active = *(Window *)data;
        XFree(data);
    }
    return active;
}

static int window_is_hidden(Panel *p, Window w) {
    Atom actual_type;
    int actual_format;
    unsigned long nitems, bytes_after;
    unsigned char *data = NULL;
    int hidden = 0;

    if (XGetWindowProperty(p->dpy, w, p->net_wm_state, 0, 16, False,
            XA_ATOM, &actual_type, &actual_format, &nitems, &bytes_after,
            &data) == Success && data) {
        Atom *atoms = (Atom *)data;
        for (unsigned long i = 0; i < nitems; i++) {
            if (atoms[i] == p->net_wm_state_hidden) hidden = 1;
        }
        XFree(data);
    }
    return hidden;
}

static long window_desktop(Panel *p, Window w) {
    Atom actual_type;
    int actual_format;
    unsigned long nitems, bytes_after;
    unsigned char *data = NULL;
    long desktop = -1;

    if (XGetWindowProperty(p->dpy, w, p->net_wm_desktop, 0, 1, False,
            XA_CARDINAL, &actual_type, &actual_format, &nitems, &bytes_after,
            &data) == Success && data) {
        desktop = *(long *)data;
        XFree(data);
    }
    return desktop;
}

static void get_window_title(Panel *p, Window w, char *buf, size_t buflen) {
    noco_get_window_title(p->dpy, w, buf, buflen);
}

static void send_active_window_request(Panel *p, Window target) {
    XEvent ev = {0};
    ev.xclient.type = ClientMessage;
    ev.xclient.window = target;
    ev.xclient.message_type = p->net_active_window;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = 2;
    XSendEvent(p->dpy, p->root, False,
        SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    XFlush(p->dpy);
}

static void send_toggle_hidden(Panel *p, Window target) {
    XEvent ev = {0};
    ev.xclient.type = ClientMessage;
    ev.xclient.window = target;
    ev.xclient.message_type = p->net_wm_state;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = 2;
    ev.xclient.data.l[1] = (long)p->net_wm_state_hidden;
    XSendEvent(p->dpy, p->root, False,
        SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    XFlush(p->dpy);
}

static void on_task_clicked(GtkButton *btn, gpointer data) {
    Panel *p = (Panel *)data;
    Window w = (Window)(intptr_t)g_object_get_data(G_OBJECT(btn), "task-window");
    Window active = get_active_window(p);

    if (w == active && !window_is_hidden(p, w)) {
        send_toggle_hidden(p, w);
    } else {
        send_active_window_request(p, w);
    }
}

static GdkPixbuf *get_window_icon(Display *dpy, Window win, int target_size) {
    Atom net_wm_icon = XInternAtom(dpy, "_NET_WM_ICON", False);
    Atom actual_type;
    int actual_format;
    unsigned long nitems, bytes_after;
    unsigned char *raw = NULL;

    if (XGetWindowProperty(dpy, win, net_wm_icon, 0, 0x7FFFFFFF, False,
            XA_CARDINAL, &actual_type, &actual_format, &nitems, &bytes_after,
            &raw) != Success || !raw || nitems < 2) {
        if (raw) XFree(raw);
        return NULL;
    }

    long *data = (long *)raw;
    unsigned long idx = 0;
    long best_w = 0, best_h = 0;
    unsigned long best_off = 0;
    long best_score = -1;

    while (idx + 2 <= nitems) {
        long w = data[idx] & 0xFFFFFFFFL;
        long h = data[idx + 1] & 0xFFFFFFFFL;
        unsigned long pixel_count = (unsigned long)w * (unsigned long)h;
        if (w <= 0 || h <= 0 || idx + 2 + pixel_count > nitems) break;

        long score = (w >= target_size) ? -(w - target_size) : -(target_size - w) - 100000;
        if (best_score == -1 || score > best_score) {
            best_score = score;
            best_w = w;
            best_h = h;
            best_off = idx + 2;
        }
        idx += 2 + pixel_count;
    }

    if (best_score == -1) {
        XFree(raw);
        return NULL;
    }

    GdkPixbuf *pixbuf = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, best_w, best_h);
    guchar *pixels = gdk_pixbuf_get_pixels(pixbuf);
    int rowstride = gdk_pixbuf_get_rowstride(pixbuf);

    for (long y = 0; y < best_h; y++) {
        for (long x = 0; x < best_w; x++) {
            unsigned long argb = (unsigned long)data[best_off + y * best_w + x] & 0xFFFFFFFFUL;
            guchar a = (argb >> 24) & 0xFF;
            guchar r = (argb >> 16) & 0xFF;
            guchar g = (argb >> 8) & 0xFF;
            guchar b = argb & 0xFF;
            guchar *px = pixels + y * rowstride + x * 4;
            px[0] = r; px[1] = g; px[2] = b; px[3] = a;
        }
    }

    XFree(raw);

    if (best_w != target_size || best_h != target_size) {
        GdkPixbuf *scaled = gdk_pixbuf_scale_simple(pixbuf, target_size, target_size, GDK_INTERP_BILINEAR);
        g_object_unref(pixbuf);
        return scaled;
    }
    return pixbuf;
}

static void on_pinned_clicked(GtkButton *btn, gpointer data) {
    (void)data;
    GAppInfo *info = g_object_get_data(G_OBJECT(btn), "pinned-app-info");
    if (!info) return;
    GError *err = NULL;
    g_app_info_launch(info, NULL, NULL, &err);
    if (err) g_error_free(err);
}

static void refresh_pinned(Panel *p) {
    GList *children = gtk_container_get_children(GTK_CONTAINER(p->pinned_box));
    for (GList *it = children; it; it = it->next) gtk_widget_destroy(GTK_WIDGET(it->data));
    g_list_free(children);

    if (!p->cfg.pinned_apps[0]) return;

    char **ids = g_strsplit(p->cfg.pinned_apps, ";", -1);
    for (int i = 0; ids[i]; i++) {
        if (!*ids[i]) continue;
        GDesktopAppInfo *info = g_desktop_app_info_new(ids[i]);
        if (!info) continue;

        GtkWidget *btn = gtk_button_new();
        gtk_widget_set_name(btn, "pinned-button");
        gtk_widget_set_tooltip_text(btn, g_app_info_get_display_name(G_APP_INFO(info)));

        GIcon *icon = g_app_info_get_icon(G_APP_INFO(info));
        GtkWidget *image = icon
            ? gtk_image_new_from_gicon(icon, GTK_ICON_SIZE_LARGE_TOOLBAR)
            : gtk_image_new_from_icon_name("application-x-executable", GTK_ICON_SIZE_LARGE_TOOLBAR);
        gtk_image_set_pixel_size(GTK_IMAGE(image), 18);
        gtk_container_add(GTK_CONTAINER(btn), image);

        g_object_set_data_full(G_OBJECT(btn), "pinned-app-info", info, g_object_unref);
        g_signal_connect(btn, "clicked", G_CALLBACK(on_pinned_clicked), p);

        gtk_box_pack_start(GTK_BOX(p->pinned_box), btn, FALSE, FALSE, 0);
    }
    g_strfreev(ids);
    gtk_widget_show_all(p->pinned_box);
}

static void refresh_tasks(Panel *p) {
    GList *children = gtk_container_get_children(GTK_CONTAINER(p->task_box));
    for (GList *it = children; it; it = it->next) gtk_widget_destroy(GTK_WIDGET(it->data));
    g_list_free(children);

    Atom actual_type;
    int actual_format;
    unsigned long nitems, bytes_after;
    unsigned char *data = NULL;

    if (XGetWindowProperty(p->dpy, p->root, p->net_client_list, 0, 256, False,
            XA_WINDOW, &actual_type, &actual_format, &nitems, &bytes_after,
            &data) != Success || !data) {
        return;
    }

    Window *wins = (Window *)data;
    Window active = get_active_window(p);

    for (unsigned long i = 0; i < nitems; i++) {
        Window w = wins[i];
        long desktop = window_desktop(p, w);
        if (desktop >= 0 && desktop != p->active_workspace) continue;

        char title[128];
        get_window_title(p, w, title, sizeof(title));
        int hidden = window_is_hidden(p, w);

        GtkWidget *btn = gtk_button_new();
        gtk_widget_set_name(btn, "task-button");

        GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        GdkPixbuf *icon_pixbuf = get_window_icon(p->dpy, w, 18);
        if (icon_pixbuf) {
            GtkWidget *icon = gtk_image_new_from_pixbuf(icon_pixbuf);
            g_object_unref(icon_pixbuf);
            gtk_box_pack_start(GTK_BOX(hbox), icon, FALSE, FALSE, 0);
        }

        GtkWidget *label = gtk_label_new(title);
        gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(label), 16);
        gtk_box_pack_start(GTK_BOX(hbox), label, TRUE, TRUE, 0);
        gtk_container_add(GTK_CONTAINER(btn), hbox);

        GtkStyleContext *ctx = gtk_widget_get_style_context(btn);
        if (w == active && !hidden) gtk_style_context_add_class(ctx, "noco-active");
        if (hidden) gtk_style_context_add_class(ctx, "task-hidden");

        g_object_set_data(G_OBJECT(btn), "task-window", (gpointer)(intptr_t)w);
        g_signal_connect(btn, "clicked", G_CALLBACK(on_task_clicked), p);

        gtk_box_pack_start(GTK_BOX(p->task_box), btn, FALSE, FALSE, 0);
    }

    XFree(data);
    gtk_widget_show_all(p->task_box);
}

static gboolean on_periodic_refresh(gpointer data) {
    Panel *p = (Panel *)data;
    char prev_pinned[1024];
    g_strlcpy(prev_pinned, p->cfg.pinned_apps, sizeof(prev_pinned));

    NocoConfig fresh;
    noco_config_load(&fresh);
    if (strcmp(fresh.pinned_apps, prev_pinned) != 0) {
        g_strlcpy(p->cfg.pinned_apps, fresh.pinned_apps, sizeof(p->cfg.pinned_apps));
        refresh_pinned(p);
    }

    refresh_tasks(p);
    return G_SOURCE_CONTINUE;
}

static GdkFilterReturn root_event_filter(GdkXEvent *xevent, GdkEvent *event, gpointer data) {
    Panel *p = (Panel *)data;
    (void)event;
    XEvent *ev = (XEvent *)xevent;

    if (ev->type == PropertyNotify) {
        Atom root_pmap = XInternAtom(p->dpy, "_XROOTPMAP_ID", False);
        Atom cur_desktop = p->net_current_desktop;

        if (ev->xproperty.atom == root_pmap) {
            wallpaper_cache_refresh(&p->wc);
            gtk_widget_queue_draw(p->drawing_area);
        } else if (ev->xproperty.atom == cur_desktop) {
            Atom actual_type;
            int actual_format;
            unsigned long nitems, bytes_after;
            unsigned char *data_ptr = NULL;
            if (XGetWindowProperty(p->dpy, p->root, cur_desktop, 0, 1, False,
                    XA_CARDINAL, &actual_type, &actual_format, &nitems,
                    &bytes_after, &data_ptr) == Success && data_ptr) {
                p->active_workspace = *(long *)data_ptr;
                XFree(data_ptr);
                refresh_ws_buttons(p);
                refresh_tasks(p);
            }
        } else if (ev->xproperty.atom == p->net_client_list ||
                   ev->xproperty.atom == p->net_active_window) {
            refresh_tasks(p);
        }
    }
    return GDK_FILTER_CONTINUE;
}

static void build_workspace_switcher(Panel *p) {
    p->ws_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    for (int i = 0; i < 9; i++) {
        char label[4];
        snprintf(label, sizeof(label), "%d", i + 1);
        GtkWidget *btn = gtk_button_new_with_label(label);
        gtk_widget_set_name(btn, "ws-button");
        g_object_set_data(G_OBJECT(btn), "ws-index", GINT_TO_POINTER(i));
        g_signal_connect(btn, "clicked", G_CALLBACK(on_ws_button_clicked), p);
        gtk_box_pack_start(GTK_BOX(p->ws_box), btn, FALSE, FALSE, 0);
        p->ws_buttons[i] = btn;
    }
}

static void apply_css(const NocoConfig *cfg) {
    char *base = noco_generate_base_css(cfg);
    char *extra = g_strdup_printf(
        "#ws-button {"
        "  background: transparent;"
        "  border: none;"
        "  color: rgba(255,255,255,0.7);"
        "  min-width: 20px;"
        "  min-height: 20px;"
        "  padding: 0;"
        "  border-radius: %dpx;"
        "  font-size: 11px;"
        "}"
        "#clock-label {"
        "  color: rgba(255,255,255,0.85);"
        "  font-weight: 600;"
        "  font-size: 13px;"
        "}"
        "#task-button { min-width: 90px; }"
        "#pinned-button { min-width: 0; padding: 4px 8px; }"
        "#task-button.task-hidden { color: rgba(255,255,255,0.4); }",
        cfg->small_radius
    );
    char *full = g_strconcat(base, extra, NULL);

    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_data(provider, full, -1, NULL);
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(), GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);

    g_free(base);
    g_free(extra);
    g_free(full);
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);

    Panel p;
    memset(&p, 0, sizeof(p));
    noco_config_load(&p.cfg);
    apply_css(&p.cfg);

    p.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_decorated(GTK_WINDOW(p.window), FALSE);
    gtk_window_set_type_hint(GTK_WINDOW(p.window), GDK_WINDOW_TYPE_HINT_DOCK);
    gtk_window_set_resizable(GTK_WINDOW(p.window), FALSE);
    gtk_widget_set_app_paintable(p.window, TRUE);

    GdkScreen *screen = gtk_widget_get_screen(p.window);
    GdkVisual *visual = gdk_screen_get_rgba_visual(screen);
    if (visual) gtk_widget_set_visual(p.window, visual);

    GdkRectangle geom;
    gdk_monitor_get_geometry(
        gdk_display_get_primary_monitor(gdk_display_get_default()), &geom);

    p.panel_x = geom.x;
    p.panel_w = geom.width;
    p.panel_h = p.cfg.panel_height;
    p.panel_y = (p.cfg.panel_position == NOCO_PANEL_TOP)
        ? geom.y : geom.y + geom.height - p.panel_h;

    gtk_window_move(GTK_WINDOW(p.window), p.panel_x, p.panel_y);
    gtk_window_set_default_size(GTK_WINDOW(p.window), p.panel_w, p.panel_h);
    gtk_widget_set_size_request(p.window, p.panel_w, p.panel_h);

    p.drawing_area = gtk_drawing_area_new();
    gtk_widget_set_size_request(p.drawing_area, p.panel_w, p.panel_h);
    g_signal_connect(p.drawing_area, "draw", G_CALLBACK(on_draw), &p);

    GtkWidget *overlay = gtk_overlay_new();
    gtk_container_add(GTK_CONTAINER(overlay), p.drawing_area);

    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(hbox, 8);
    gtk_widget_set_margin_end(hbox, 8);
    gtk_widget_set_valign(hbox, GTK_ALIGN_CENTER);

    p.start_btn = gtk_button_new_with_label("Menu");
    gtk_widget_set_name(p.start_btn, "start-button");
    gtk_style_context_add_class(gtk_widget_get_style_context(p.start_btn), "noco-accent");
    gtk_widget_set_valign(p.start_btn, GTK_ALIGN_CENTER);
    g_signal_connect(p.start_btn, "clicked", G_CALLBACK(on_start_clicked), &p);
    gtk_box_pack_start(GTK_BOX(hbox), p.start_btn, FALSE, FALSE, 0);

    p.pinned_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_valign(p.pinned_box, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(hbox), p.pinned_box, FALSE, FALSE, 0);

    p.task_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_valign(p.task_box, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(hbox), p.task_box, TRUE, TRUE, 0);

    build_workspace_switcher(&p);
    gtk_widget_set_valign(p.ws_box, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(hbox), p.ws_box, FALSE, FALSE, 0);

    p.clock_label = gtk_label_new("--:--");
    gtk_widget_set_name(p.clock_label, "clock-label");
    gtk_widget_set_halign(p.clock_label, GTK_ALIGN_END);
    gtk_widget_set_valign(p.clock_label, GTK_ALIGN_CENTER);
    gtk_box_pack_end(GTK_BOX(hbox), p.clock_label, FALSE, FALSE, 0);

    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), hbox);
    gtk_container_add(GTK_CONTAINER(p.window), overlay);

    gtk_widget_realize(p.window);
    p.dpy = gdk_x11_get_default_xdisplay();
    p.root = gdk_x11_get_default_root_xwindow();
    p.net_current_desktop = XInternAtom(p.dpy, "_NET_CURRENT_DESKTOP", False);
    p.net_wm_strut_partial = XInternAtom(p.dpy, "_NET_WM_STRUT_PARTIAL", False);
    p.net_wm_window_type = XInternAtom(p.dpy, "_NET_WM_WINDOW_TYPE", False);
    p.net_wm_window_type_dock = XInternAtom(p.dpy, "_NET_WM_WINDOW_TYPE_DOCK", False);
    p.net_client_list = XInternAtom(p.dpy, "_NET_CLIENT_LIST", False);
    p.net_active_window = XInternAtom(p.dpy, "_NET_ACTIVE_WINDOW", False);
    p.net_wm_desktop = XInternAtom(p.dpy, "_NET_WM_DESKTOP", False);
    p.net_wm_state = XInternAtom(p.dpy, "_NET_WM_STATE", False);
    p.net_wm_state_hidden = XInternAtom(p.dpy, "_NET_WM_STATE_HIDDEN", False);
    p.net_wm_name = XInternAtom(p.dpy, "_NET_WM_NAME", False);

    wallpaper_cache_init(&p.wc, p.dpy, p.root);

    XSelectInput(p.dpy, p.root, PropertyChangeMask);
    gdk_window_add_filter(NULL, root_event_filter, &p);

    gtk_widget_show_all(p.window);
    set_dock_hints(&p);

    refresh_ws_buttons(&p);
    refresh_pinned(&p);
    refresh_tasks(&p);
    g_timeout_add_seconds(1, update_clock, &p);
    g_timeout_add_seconds(2, on_periodic_refresh, &p);
    update_clock(&p);

    gtk_main();

    wallpaper_cache_free(&p.wc);
    return 0;
}
