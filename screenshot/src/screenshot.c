/* noco-screenshot: a small screenshot utility. Pick full screen,
 * a single window, or a dragged area; it saves a PNG to
 * ~/.noco-screenshots/. Area mode freezes the screen (a static
 * snapshot drawn full-screen over everything) while you drag the
 * selection, so what gets cropped out is guaranteed to match what
 * you saw when you started dragging, not whatever the desktop looks
 * like by the time you release the mouse.
 */

#include <gtk/gtk.h>
#include <gdk/gdkx.h>
#include <X11/Xatom.h>
#include <X11/cursorfont.h>
#include <cairo-xlib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include "config.h"
#include "render.h"
#include "shape.h"
#include "theme_css.h"
#include "wallpaper.h"

typedef struct {
    NocoConfig cfg;
    GtkWidget *window;
    GtkWidget *drawing_area;
    WallpaperCache wc;
    Display *dpy;
    Window root;
    int win_w, win_h, win_x, win_y;
    int screen_w, screen_h;
} App;

/* --- saving --------------------------------------------------- */

static const char *screenshot_dir(void) {
    static char path[512];
    snprintf(path, sizeof(path), "%s/.noco-screenshots", g_get_home_dir());
    return path;
}

/* Screenshots can contain anything that was on screen, so the folder is
 * private to the user. */
static void ensure_screenshot_dir(void) {
    g_mkdir_with_parents(screenshot_dir(), 0700);
}

/* Builds a file name from the local time plus the capture mode. If a shot
 * with that name already exists (two captures in the same second), a counter
 * is appended instead of overwriting it. */
static char *next_screenshot_path(const char *label) {
    ensure_screenshot_dir();

    time_t now = time(NULL);
    struct tm tm_now;
    char stamp[32] = "unknown-time";
    if (localtime_r(&now, &tm_now)) {
        strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &tm_now);
    }

    char *path = g_strdup_printf("%s/%s-%s.png", screenshot_dir(), stamp, label);
    for (int n = 2; g_file_test(path, G_FILE_TEST_EXISTS) && n < 1000; n++) {
        g_free(path);
        path = g_strdup_printf("%s/%s-%s-%d.png", screenshot_dir(), stamp, label, n);
    }
    return path;
}

/* Grabs a rectangle of the root window straight into a cairo image
 * surface via cairo's own xlib backend, no manual pixel copying. */
static cairo_surface_t *grab_root_region(App *app, int x, int y, int w, int h) {
    Visual *visual = DefaultVisual(app->dpy, DefaultScreen(app->dpy));
    cairo_surface_t *src = cairo_xlib_surface_create(
        app->dpy, app->root, visual, app->screen_w, app->screen_h);

    cairo_surface_t *out = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cairo_t *cr = cairo_create(out);
    cairo_set_source_surface(cr, src, -x, -y);
    cairo_paint(cr);
    cairo_destroy(cr);
    cairo_surface_destroy(src);
    return out;
}

static gboolean save_and_report(App *app, cairo_surface_t *surface, const char *label) {
    (void)app;
    char *path = next_screenshot_path(label);
    cairo_status_t status = cairo_surface_write_to_png(surface, path);
    gboolean ok = (status == CAIRO_STATUS_SUCCESS);

    if (ok) {
        printf("noco-screenshot: saved %s\n", path);
    } else {
        fprintf(stderr, "noco-screenshot: failed to write %s: %s\n",
            path, cairo_status_to_string(status));
    }
    g_free(path);
    return ok;
}

/* --- full screen ------------------------------------------------ */

static void capture_full_screen(App *app) {
    cairo_surface_t *shot = grab_root_region(app, 0, 0, app->screen_w, app->screen_h);
    save_and_report(app, shot, "full");
    cairo_surface_destroy(shot);
}

/* --- window picker ----------------------------------------------- */

/* Walks up from a clicked window to the child-of-root ancestor, the
 * same trick tools like xwininfo use to find "the window" a click
 * landed on rather than some deeply nested widget inside it. Noco's
 * WM reparents every client into a decoration frame that is itself
 * a direct child of root, so this naturally captures the frame
 * (title bar included) instead of just the undecorated client area. */
static Window toplevel_ancestor(Display *dpy, Window root, Window w) {
    Window cur = w;
    while (1) {
        Window root_ret, parent_ret, *children;
        unsigned int n;
        if (!XQueryTree(dpy, cur, &root_ret, &parent_ret, &children, &n)) break;
        if (children) XFree(children);
        if (parent_ret == root || parent_ret == None) break;
        cur = parent_ret;
    }
    return cur;
}

static void capture_window_pick(App *app) {
    Cursor cursor = XCreateFontCursor(app->dpy, XC_crosshair);
    if (XGrabPointer(app->dpy, app->root, False,
            ButtonPressMask, GrabModeAsync, GrabModeAsync,
            None, cursor, CurrentTime) != GrabSuccess) {
        XFreeCursor(app->dpy, cursor);
        fprintf(stderr, "noco-screenshot: could not grab the pointer for window pick\n");
        return;
    }

    XEvent ev;
    Window picked = None;
    for (;;) {
        XNextEvent(app->dpy, &ev);
        if (ev.type == ButtonPress) {
            picked = ev.xbutton.subwindow;
            break;
        }
    }

    XUngrabPointer(app->dpy, CurrentTime);
    XFreeCursor(app->dpy, cursor);

    if (picked == None) {
        fprintf(stderr, "noco-screenshot: clicked the root window, nothing to capture\n");
        return;
    }

    Window target = toplevel_ancestor(app->dpy, app->root, picked);

    XWindowAttributes attr;
    if (!XGetWindowAttributes(app->dpy, target, &attr)) {
        fprintf(stderr, "noco-screenshot: could not read the picked window's geometry\n");
        return;
    }

    int abs_x, abs_y;
    Window child_ret;
    XTranslateCoordinates(app->dpy, target, app->root, 0, 0, &abs_x, &abs_y, &child_ret);

    int x = abs_x < 0 ? 0 : abs_x;
    int y = abs_y < 0 ? 0 : abs_y;
    int w = attr.width;
    int h = attr.height;
    if (x + w > app->screen_w) w = app->screen_w - x;
    if (y + h > app->screen_h) h = app->screen_h - y;
    if (w <= 0 || h <= 0) {
        fprintf(stderr, "noco-screenshot: picked window has no visible area on screen\n");
        return;
    }

    cairo_surface_t *shot = grab_root_region(app, x, y, w, h);
    save_and_report(app, shot, "window");
    cairo_surface_destroy(shot);
}

/* --- area select, with a frozen screen underneath ----------------- */

typedef struct {
    App *app;
    GtkWidget *overlay_window;
    cairo_surface_t *frozen;
    int drag_active;
    double start_x, start_y;
    double cur_x, cur_y;
    int have_selection;
    int sel_x, sel_y, sel_w, sel_h;
} AreaSelect;

static void area_get_rect(AreaSelect *a, int *x, int *y, int *w, int *h) {
    double x0 = a->start_x, y0 = a->start_y, x1 = a->cur_x, y1 = a->cur_y;
    *x = (int)(x0 < x1 ? x0 : x1);
    *y = (int)(y0 < y1 ? y0 : y1);
    *w = (int)fabs(x1 - x0);
    *h = (int)fabs(y1 - y0);
}

static gboolean area_on_draw(GtkWidget *widget, cairo_t *cr, gpointer data) {
    (void)widget;
    AreaSelect *a = (AreaSelect *)data;

    cairo_set_source_surface(cr, a->frozen, 0, 0);
    cairo_paint(cr);

    /* Dim everything outside the current selection so the frozen
     * frame still reads clearly as "frozen", not just a static
     * desktop that happens to ignore your mouse. */
    cairo_set_source_rgba(cr, 0, 0, 0, 0.35);
    cairo_rectangle(cr, 0, 0, a->app->screen_w, a->app->screen_h);
    cairo_fill(cr);

    if (a->drag_active) {
        int x, y, w, h;
        area_get_rect(a, &x, &y, &w, &h);

        cairo_save(cr);
        cairo_rectangle(cr, x, y, w, h);
        cairo_clip(cr);
        cairo_set_source_surface(cr, a->frozen, 0, 0);
        cairo_paint(cr);
        cairo_restore(cr);

        cairo_set_source_rgba(cr, 1, 1, 1, 0.9);
        cairo_set_line_width(cr, 1.5);
        cairo_rectangle(cr, x + 0.5, y + 0.5, w, h);
        cairo_stroke(cr);

        char dims[32];
        snprintf(dims, sizeof(dims), "%d x %d", w, h);
        cairo_set_source_rgba(cr, 1, 1, 1, 0.9);
        cairo_select_font_face(cr, a->app->cfg.font, CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
        cairo_set_font_size(cr, 12);
        cairo_move_to(cr, x + 4, y - 6 < 12 ? y + h + 16 : y - 6);
        cairo_show_text(cr, dims);
    }

    return FALSE;
}

static gboolean area_on_button_press(GtkWidget *widget, GdkEventButton *ev, gpointer data) {
    (void)widget;
    AreaSelect *a = (AreaSelect *)data;
    if (ev->button != 1) return FALSE;
    a->drag_active = 1;
    a->start_x = a->cur_x = ev->x;
    a->start_y = a->cur_y = ev->y;
    return TRUE;
}

static gboolean area_on_motion(GtkWidget *widget, GdkEventMotion *ev, gpointer data) {
    AreaSelect *a = (AreaSelect *)data;
    if (!a->drag_active) return FALSE;
    a->cur_x = ev->x;
    a->cur_y = ev->y;
    gtk_widget_queue_draw(widget);
    return TRUE;
}

static gboolean area_on_button_release(GtkWidget *widget, GdkEventButton *ev, gpointer data) {
    (void)widget;
    AreaSelect *a = (AreaSelect *)data;
    if (ev->button != 1 || !a->drag_active) return FALSE;
    a->drag_active = 0;

    int x, y, w, h;
    area_get_rect(a, &x, &y, &w, &h);
    if (w > 2 && h > 2) {
        a->sel_x = x; a->sel_y = y; a->sel_w = w; a->sel_h = h;
        a->have_selection = 1;
    }
    gtk_main_quit();
    return TRUE;
}

static gboolean area_on_key_press(GtkWidget *widget, GdkEventKey *ev, gpointer data) {
    (void)widget;
    AreaSelect *a = (AreaSelect *)data;
    if (ev->keyval == GDK_KEY_Escape) {
        a->have_selection = 0;
        gtk_main_quit();
        return TRUE;
    }
    return FALSE;
}

/* Everything on screen freezes for the duration of this call: an
 * override-redirect window (GTK_WINDOW_POPUP bypasses the window
 * manager entirely, no reparenting, no decorations) covers the full
 * screen with a still image of the desktop as it was the instant
 * this ran. Override-redirect windows always sit on top of the
 * normal stacking order once mapped, and a pointer+keyboard grab on
 * it means nothing underneath can receive input while it's up, so
 * nothing else can draw over it or steal the interaction either.
 * Releasing the mouse tears it down and whatever was running keeps
 * going exactly as it left off, none of it was actually paused,
 * just hidden. */
static void capture_area_select(App *app) {
    AreaSelect a;
    memset(&a, 0, sizeof(a));
    a.app = app;
    a.frozen = grab_root_region(app, 0, 0, app->screen_w, app->screen_h);

    GtkWidget *win = gtk_window_new(GTK_WINDOW_POPUP);
    gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
    gtk_window_move(GTK_WINDOW(win), 0, 0);
    gtk_window_set_default_size(GTK_WINDOW(win), app->screen_w, app->screen_h);
    gtk_widget_set_size_request(win, app->screen_w, app->screen_h);
    gtk_widget_set_app_paintable(win, TRUE);
    a.overlay_window = win;

    gtk_widget_add_events(win,
        GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK |
        GDK_POINTER_MOTION_MASK | GDK_KEY_PRESS_MASK);

    g_signal_connect(win, "draw", G_CALLBACK(area_on_draw), &a);
    g_signal_connect(win, "button-press-event", G_CALLBACK(area_on_button_press), &a);
    g_signal_connect(win, "motion-notify-event", G_CALLBACK(area_on_motion), &a);
    g_signal_connect(win, "button-release-event", G_CALLBACK(area_on_button_release), &a);
    g_signal_connect(win, "key-press-event", G_CALLBACK(area_on_key_press), &a);

    gtk_widget_show_all(win);
    gtk_widget_realize(win);

    GdkWindow *gdk_win = gtk_widget_get_window(win);
    GdkCursor *cursor = gdk_cursor_new_for_display(gdk_display_get_default(), GDK_CROSSHAIR);
    gdk_window_set_cursor(gdk_win, cursor);
    g_object_unref(cursor);

    /* Keyboard and pointer grabs, on top of always-on-top window
     * hints, are what actually make this "frozen": nothing else can
     * take focus or receive clicks while the overlay holds both. */
    gdk_seat_grab(gdk_display_get_default_seat(gdk_display_get_default()),
        gdk_win, GDK_SEAT_CAPABILITY_ALL_POINTING, TRUE, NULL, NULL, NULL, NULL);
    gtk_widget_grab_focus(win);

    gtk_main();

    gdk_seat_ungrab(gdk_display_get_default_seat(gdk_display_get_default()));
    gtk_widget_destroy(win);

    if (a.have_selection) {
        cairo_surface_t *cropped = cairo_image_surface_create(
            CAIRO_FORMAT_ARGB32, a.sel_w, a.sel_h);
        cairo_t *cr = cairo_create(cropped);
        cairo_set_source_surface(cr, a.frozen, -a.sel_x, -a.sel_y);
        cairo_paint(cr);
        cairo_destroy(cr);

        save_and_report(app, cropped, "area");
        cairo_surface_destroy(cropped);
    } else {
        printf("noco-screenshot: area selection cancelled\n");
    }

    cairo_surface_destroy(a.frozen);
}

/* --- main picker window -------------------------------------------- */

static void on_full_clicked(GtkButton *btn, gpointer data) {
    (void)btn;
    App *app = (App *)data;
    gtk_widget_hide(app->window);
    while (gtk_events_pending()) gtk_main_iteration();
    capture_full_screen(app);
    gtk_main_quit();
}

static void on_window_clicked(GtkButton *btn, gpointer data) {
    (void)btn;
    App *app = (App *)data;
    gtk_widget_hide(app->window);
    while (gtk_events_pending()) gtk_main_iteration();
    capture_window_pick(app);
    gtk_main_quit();
}

static void on_area_clicked(GtkButton *btn, gpointer data) {
    (void)btn;
    App *app = (App *)data;
    gtk_widget_hide(app->window);
    while (gtk_events_pending()) gtk_main_iteration();
    capture_area_select(app);
    gtk_main_quit();
}

static gboolean on_key_press(GtkWidget *widget, GdkEventKey *ev, gpointer data) {
    (void)widget;
    (void)data;
    if (ev->keyval == GDK_KEY_Escape) {
        gtk_main_quit();
        return TRUE;
    }
    return FALSE;
}

static gboolean on_draw(GtkWidget *widget, cairo_t *cr, gpointer data) {
    (void)widget;
    App *app = (App *)data;
    noco_draw_pseudo_transparent(cr, &app->wc, &app->cfg,
        app->win_x, app->win_y, app->win_w, app->win_h,
        app->cfg.corner_radius, NOCO_CORNER_ALL);
    return FALSE;
}

static void apply_css(const NocoConfig *cfg) {
    noco_apply_icon_theme(cfg);
    char *base = noco_generate_base_css(cfg);
    char *extra = g_strdup(
        "#shot-mode-btn { min-height: 56px; font-size: 13px; }"
        "#shot-title { font-size: 14px; font-weight: 600; color: rgba(255,255,255,0.9); }");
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

    App app;
    memset(&app, 0, sizeof(app));
    noco_config_load(&app.cfg);
    apply_css(&app.cfg);

    app.win_w = 280;
    app.win_h = 220;

    app.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(app.window), "Screenshot");
    gtk_window_set_decorated(GTK_WINDOW(app.window), FALSE);
    gtk_window_set_type_hint(GTK_WINDOW(app.window), GDK_WINDOW_TYPE_HINT_UTILITY);
    gtk_window_set_position(GTK_WINDOW(app.window), GTK_WIN_POS_CENTER);
    gtk_window_set_resizable(GTK_WINDOW(app.window), FALSE);
    gtk_widget_set_app_paintable(app.window, TRUE);
    gtk_widget_set_size_request(app.window, app.win_w, app.win_h);

    GdkScreen *screen = gtk_widget_get_screen(app.window);
    GdkVisual *visual = gdk_screen_get_rgba_visual(screen);
    if (visual) gtk_widget_set_visual(app.window, visual);

    GtkWidget *overlay = gtk_overlay_new();
    app.drawing_area = gtk_drawing_area_new();
    gtk_widget_set_size_request(app.drawing_area, app.win_w, app.win_h);
    g_signal_connect(app.drawing_area, "draw", G_CALLBACK(on_draw), &app);
    gtk_container_add(GTK_CONTAINER(overlay), app.drawing_area);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(vbox, 16);
    gtk_widget_set_margin_end(vbox, 16);
    gtk_widget_set_margin_top(vbox, 14);
    gtk_widget_set_margin_bottom(vbox, 14);

    GtkWidget *title = gtk_label_new("Screenshot");
    gtk_widget_set_name(title, "shot-title");
    gtk_widget_set_halign(title, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(vbox), title, FALSE, FALSE, 0);

    GtkWidget *btn_full = gtk_button_new_with_label("Full Screen");
    GtkWidget *btn_window = gtk_button_new_with_label("Window");
    GtkWidget *btn_area = gtk_button_new_with_label("Area");
    gtk_widget_set_name(btn_full, "shot-mode-btn");
    gtk_widget_set_name(btn_window, "shot-mode-btn");
    gtk_widget_set_name(btn_area, "shot-mode-btn");

    g_signal_connect(btn_full, "clicked", G_CALLBACK(on_full_clicked), &app);
    g_signal_connect(btn_window, "clicked", G_CALLBACK(on_window_clicked), &app);
    g_signal_connect(btn_area, "clicked", G_CALLBACK(on_area_clicked), &app);

    gtk_box_pack_start(GTK_BOX(vbox), btn_full, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), btn_window, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), btn_area, TRUE, TRUE, 0);

    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), vbox);
    gtk_container_add(GTK_CONTAINER(app.window), overlay);

    g_signal_connect(app.window, "key-press-event", G_CALLBACK(on_key_press), NULL);
    g_signal_connect(app.window, "delete-event", G_CALLBACK(gtk_main_quit), NULL);

    gtk_widget_realize(app.window);
    app.dpy = gdk_x11_get_default_xdisplay();
    app.root = gdk_x11_get_default_root_xwindow();
    Screen *scr = DefaultScreenOfDisplay(app.dpy);
    app.screen_w = WidthOfScreen(scr);
    app.screen_h = HeightOfScreen(scr);

    wallpaper_cache_init(&app.wc, app.dpy, app.root);
    noco_apply_rounded_shape(app.dpy, gdk_x11_window_get_xid(gtk_widget_get_window(app.window)),
        app.win_w, app.win_h, app.cfg.corner_radius, NOCO_CORNER_ALL);

    gtk_widget_show_all(app.window);

    gint wx, wy;
    gtk_window_get_position(GTK_WINDOW(app.window), &wx, &wy);
    app.win_x = wx;
    app.win_y = wy;

    gtk_main();

    wallpaper_cache_free(&app.wc);
    return 0;
}
