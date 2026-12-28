#include <gtk/gtk.h>
#include <gdk/gdkx.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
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
#include "monitor.h"
#include "xprop.h"
#include "appmatch.h"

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

    XChangeProperty(p->dpy, win, XInternAtom(p->dpy, "_NET_WM_STRUT", False),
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
    unsigned long active = None;
    noco_get_single32(p->dpy, p->root, p->net_active_window, XA_WINDOW, &active);
    return (Window)active;
}

static int window_is_hidden(Panel *p, Window w) {
    unsigned long n;
    unsigned long *states = noco_get_property32(p->dpy, w, p->net_wm_state,
        XA_ATOM, 16, &n);
    if (!states) return 0;

    int hidden = 0;
    for (unsigned long i = 0; i < n; i++) {
        if (states[i] == p->net_wm_state_hidden) hidden = 1;
    }
    XFree(states);
    return hidden;
}

/* Returns the workspace a window lives on, or -1 if it has none (which
 * also covers windows that show up on every workspace). */
static long window_desktop(Panel *p, Window w) {
    unsigned long desktop;
    if (!noco_get_single32(p->dpy, w, p->net_wm_desktop, XA_CARDINAL, &desktop) ||
            desktop > 1000) {
        return -1;
    }
    return (long)desktop;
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

/* Upper bounds for _NET_WM_ICON. The property is supplied by the application,
 * so neither the amount of data we fetch nor the size of a single icon is
 * taken on trust. 4 million 32-bit values is enough for a 1024x1024 icon
 * plus a few smaller ones. */
#define ICON_MAX_ITEMS (4L * 1024 * 1024)
#define ICON_MAX_SIDE 1024

/* Picks the icon closest to target_size out of the sizes an application
 * offers and returns it as a pixbuf scaled to exactly that size. The data is
 * a sequence of (width, height, width*height ARGB pixels) records. */
static GdkPixbuf *get_window_icon(Display *dpy, Window win, int target_size) {
    Atom net_wm_icon = XInternAtom(dpy, "_NET_WM_ICON", False);
    unsigned long nitems;
    unsigned long *data = noco_get_property32(dpy, win, net_wm_icon,
        XA_CARDINAL, ICON_MAX_ITEMS, &nitems);
    if (!data || nitems < 2) {
        if (data) XFree(data);
        return NULL;
    }

    unsigned long idx = 0;
    unsigned long best_w = 0, best_h = 0, best_off = 0;
    long best_score = 0;
    int have_best = 0;

    while (idx + 2 <= nitems) {
        unsigned long w = data[idx] & 0xFFFFFFFFUL;
        unsigned long h = data[idx + 1] & 0xFFFFFFFFUL;
        if (w == 0 || h == 0 || w > ICON_MAX_SIDE || h > ICON_MAX_SIDE) break;

        unsigned long pixel_count = w * h;
        if (pixel_count > nitems - idx - 2) break;

        /* Prefer the smallest icon that is at least target_size; fall back
         * to the largest one below it. */
        long score = ((long)w >= target_size)
            ? -((long)w - target_size)
            : -(target_size - (long)w) - 100000;
        if (!have_best || score > best_score) {
            have_best = 1;
            best_score = score;
            best_w = w;
            best_h = h;
            best_off = idx + 2;
        }
        idx += 2 + pixel_count;
    }

    if (!have_best) {
        XFree(data);
        return NULL;
    }

    GdkPixbuf *pixbuf = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, (int)best_w, (int)best_h);
    if (!pixbuf) {
        XFree(data);
        return NULL;
    }

    guchar *pixels = gdk_pixbuf_get_pixels(pixbuf);
    int rowstride = gdk_pixbuf_get_rowstride(pixbuf);

    for (unsigned long y = 0; y < best_h; y++) {
        for (unsigned long x = 0; x < best_w; x++) {
            unsigned long argb = data[best_off + y * best_w + x] & 0xFFFFFFFFUL;
            guchar *px = pixels + y * rowstride + x * 4;
            px[0] = (argb >> 16) & 0xFF;
            px[1] = (argb >> 8) & 0xFF;
            px[2] = argb & 0xFF;
            px[3] = (argb >> 24) & 0xFF;
        }
    }

    XFree(data);

    if ((int)best_w == target_size && (int)best_h == target_size) return pixbuf;

    GdkPixbuf *scaled = gdk_pixbuf_scale_simple(pixbuf, target_size, target_size, GDK_INTERP_BILINEAR);
    g_object_unref(pixbuf);
    return scaled;
}

static int window_matches_app(Panel *p, Window w, GDesktopAppInfo *info) {
    XClassHint hint = {0};
    GdkDisplay *display = gdk_display_get_default();

    /* The window may be gone by now, which must not take the panel down. */
    gdk_x11_display_error_trap_push(display);
    Status ok = XGetClassHint(p->dpy, w, &hint);
    gdk_x11_display_error_trap_pop_ignored(display);
    if (!ok) return 0;

    int match = noco_app_matches_class(info, hint.res_name, hint.res_class);
    if (hint.res_name) XFree(hint.res_name);
    if (hint.res_class) XFree(hint.res_class);
    return match;
}

/* Returns the window to switch to for a pinned application, or None if it has
 * no window. If one of its windows is already active, this is the next one, so
 * that repeated clicks go through all of them. Otherwise windows on the
 * current workspace come first. */
static Window find_app_window(Panel *p, GDesktopAppInfo *info) {
    unsigned long nitems;
    unsigned long *wins = noco_get_property32(p->dpy, p->root,
        p->net_client_list, XA_WINDOW, 256, &nitems);
    if (!wins) return None;

    Window active = get_active_window(p);
    Window first = None, after_active = None, newest = None, newest_here = None;
    int seen_active = 0;

    for (unsigned long i = 0; i < nitems; i++) {
        Window w = wins[i];
        if (!window_matches_app(p, w, info)) continue;

        if (first == None) first = w;
        if (seen_active && after_active == None) after_active = w;
        if (w == active) seen_active = 1;
        newest = w;
        long desktop = window_desktop(p, w);
        if (desktop < 0 || desktop == p->active_workspace) newest_here = w;
    }
    XFree(wins);

    if (seen_active) return after_active != None ? after_active : first;
    return newest_here != None ? newest_here : newest;
}

static void refresh_pinned(Panel *p);

/* Returns the desktop file ID of the application a window belongs to, or NULL
 * if no entry matches. An entry that names the window class itself wins. */
static char *find_window_app_id(Panel *p, Window w) {
    GList *apps = g_app_info_get_all();
    const char *found = NULL;

    for (GList *it = apps; it; it = it->next) {
        GAppInfo *info = it->data;
        if (!G_IS_DESKTOP_APP_INFO(info) || !g_app_info_should_show(info)) continue;
        GDesktopAppInfo *desktop = G_DESKTOP_APP_INFO(info);
        if (!window_matches_app(p, w, desktop)) continue;

        if (!found) found = g_app_info_get_id(info);
        if (g_desktop_app_info_get_startup_wm_class(desktop)) {
            found = g_app_info_get_id(info);
            break;
        }
    }

    char *id = g_strdup(found);
    g_list_free_full(apps, g_object_unref);
    return id;
}

/* The menu items carry their own copy of the application ID, because the
 * panel rebuilds its buttons while a menu is open. */
static void on_pin_item(GtkMenuItem *item, gpointer data) {
    Panel *p = (Panel *)data;
    noco_config_toggle_pinned(&p->cfg, g_object_get_data(G_OBJECT(item), "app-id"));
    refresh_pinned(p);
}

static void on_new_window_item(GtkMenuItem *item, gpointer data) {
    (void)data;
    GDesktopAppInfo *info = g_desktop_app_info_new(
        g_object_get_data(G_OBJECT(item), "app-id"));
    if (!info) return;
    g_app_info_launch(G_APP_INFO(info), NULL, NULL, NULL);
    g_object_unref(info);
}

static GtkWidget *add_menu_item(GtkWidget *menu, const char *label,
        const char *app_id, GCallback activate, Panel *p) {
    GtkWidget *item = gtk_menu_item_new_with_label(label);
    g_object_set_data_full(G_OBJECT(item), "app-id", g_strdup(app_id), g_free);
    if (activate) g_signal_connect(item, "activate", activate, p);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
    return item;
}

static void popup_app_menu(Panel *p, const char *app_id, int new_window,
        GdkEventButton *event) {
    GtkWidget *menu = gtk_menu_new();
    if (!app_id) {
        GtkWidget *item = add_menu_item(menu, "Cannot pin this window",
            NULL, NULL, p);
        gtk_widget_set_sensitive(item, FALSE);
    } else {
        if (new_window) {
            add_menu_item(menu, "Open new window", app_id,
                G_CALLBACK(on_new_window_item), p);
        }
        add_menu_item(menu, noco_config_is_pinned(&p->cfg, app_id)
            ? "Unpin from taskbar" : "Pin to taskbar",
            app_id, G_CALLBACK(on_pin_item), p);
    }
    gtk_widget_show_all(menu);
    gtk_menu_popup_at_pointer(GTK_MENU(menu), (GdkEvent *)event);
}

static gboolean on_pinned_pressed(GtkWidget *btn, GdkEventButton *event, gpointer data) {
    if (!gdk_event_triggers_context_menu((GdkEvent *)event)) return FALSE;
    GAppInfo *info = g_object_get_data(G_OBJECT(btn), "pinned-app-info");
    popup_app_menu((Panel *)data, g_app_info_get_id(info), 1, event);
    return TRUE;
}

static gboolean on_task_pressed(GtkWidget *btn, GdkEventButton *event, gpointer data) {
    if (!gdk_event_triggers_context_menu((GdkEvent *)event)) return FALSE;
    Panel *p = (Panel *)data;
    Window w = (Window)(intptr_t)g_object_get_data(G_OBJECT(btn), "task-window");
    char *app_id = find_window_app_id(p, w);
    popup_app_menu(p, app_id, 0, event);
    g_free(app_id);
    return TRUE;
}

static void launch_pinned(GtkWidget *btn) {
    GAppInfo *info = g_object_get_data(G_OBJECT(btn), "pinned-app-info");
    if (!info) return;
    GError *err = NULL;
    g_app_info_launch(info, NULL, NULL, &err);
    if (err) g_error_free(err);
}

static void on_pinned_clicked(GtkButton *btn, gpointer data) {
    Panel *p = (Panel *)data;
    GDesktopAppInfo *info = g_object_get_data(G_OBJECT(btn), "pinned-app-info");
    if (!info) return;

    GdkModifierType state = 0;
    gtk_get_current_event_state(&state);

    Window w = (state & GDK_SHIFT_MASK) ? None : find_app_window(p, info);
    if (w == None) {
        launch_pinned(GTK_WIDGET(btn));
    } else {
        send_active_window_request(p, w);
    }
}

/* A middle click always starts a new instance. */
static gboolean on_pinned_released(GtkWidget *btn, GdkEventButton *event, gpointer data) {
    (void)data;
    if (event->button != GDK_BUTTON_MIDDLE) return FALSE;
    launch_pinned(btn);
    return TRUE;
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
        g_signal_connect(btn, "button-press-event",
            G_CALLBACK(on_pinned_pressed), p);
        g_signal_connect(btn, "button-release-event",
            G_CALLBACK(on_pinned_released), p);

        gtk_box_pack_start(GTK_BOX(p->pinned_box), btn, FALSE, FALSE, 0);
    }
    g_strfreev(ids);
    gtk_widget_show_all(p->pinned_box);
}

static void refresh_tasks(Panel *p) {
    GList *children = gtk_container_get_children(GTK_CONTAINER(p->task_box));
    for (GList *it = children; it; it = it->next) gtk_widget_destroy(GTK_WIDGET(it->data));
    g_list_free(children);

    unsigned long nitems;
    unsigned long *wins = noco_get_property32(p->dpy, p->root,
        p->net_client_list, XA_WINDOW, 256, &nitems);
    if (!wins) return;

    Window active = get_active_window(p);

    for (unsigned long i = 0; i < nitems; i++) {
        Window w = wins[i];
        long desktop = window_desktop(p, w);
        if (desktop >= 0 && desktop != p->active_workspace) continue;

        char title[128];
        noco_get_window_title(p->dpy, w, title, sizeof(title));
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
        g_signal_connect(btn, "button-press-event",
            G_CALLBACK(on_task_pressed), p);

        gtk_box_pack_start(GTK_BOX(p->task_box), btn, FALSE, FALSE, 0);
    }

    XFree(wins);
    gtk_widget_show_all(p->task_box);
}

static gboolean on_periodic_refresh(gpointer data) {
    Panel *p = (Panel *)data;
    NocoConfig fresh;
    noco_config_load(&fresh);
    if (strcmp(fresh.pinned_apps, p->cfg.pinned_apps) != 0) {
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
            unsigned long desktop;
            if (noco_get_single32(p->dpy, p->root, cur_desktop, XA_CARDINAL, &desktop)) {
                p->active_workspace = (long)desktop;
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
    noco_apply_icon_theme(cfg);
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
    noco_primary_monitor_geometry(&geom);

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
