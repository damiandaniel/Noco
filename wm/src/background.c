#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <cairo.h>
#include <cairo-xlib.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include "wm.h"
#include "xprop.h"

/* Paints the built-in wallpaper: a dark gradient with soft coloured glows
 * and a scatter of faint dots. The dots are what makes the glass blur
 * visible. A smooth gradient looks nearly the same blurred or sharp, but
 * fine detail visibly melts together under blur.
 *
 * Every shape is filled as a circle rather than painted over the whole
 * screen, so each one only touches the pixels it actually covers. */
static void draw_default_wallpaper(cairo_t *cr, int width, int height) {
    cairo_pattern_t *grad = cairo_pattern_create_linear(0, 0, width, height);
    cairo_pattern_add_color_stop_rgb(grad, 0.0, 0.09, 0.10, 0.16);
    cairo_pattern_add_color_stop_rgb(grad, 0.5, 0.06, 0.07, 0.12);
    cairo_pattern_add_color_stop_rgb(grad, 1.0, 0.04, 0.05, 0.09);
    cairo_set_source(cr, grad);
    cairo_paint(cr);
    cairo_pattern_destroy(grad);

    struct { double x, y, r, red, green, blue, alpha; } glows[] = {
        {0.18, 0.22, 0.42, 0.35, 0.25, 0.75, 0.55},
        {0.82, 0.15, 0.38, 0.85, 0.35, 0.55, 0.45},
        {0.65, 0.75, 0.48, 0.20, 0.55, 0.85, 0.50},
        {0.15, 0.80, 0.35, 0.90, 0.55, 0.30, 0.35},
    };

    for (size_t i = 0; i < sizeof(glows) / sizeof(glows[0]); i++) {
        double cx = glows[i].x * width;
        double cy = glows[i].y * height;
        double r = glows[i].r * width;

        cairo_pattern_t *radial = cairo_pattern_create_radial(cx, cy, 0, cx, cy, r);
        cairo_pattern_add_color_stop_rgba(radial, 0.0,
            glows[i].red, glows[i].green, glows[i].blue, glows[i].alpha);
        cairo_pattern_add_color_stop_rgba(radial, 1.0,
            glows[i].red, glows[i].green, glows[i].blue, 0.0);
        cairo_set_source(cr, radial);
        cairo_arc(cr, cx, cy, r, 0, 2 * G_PI);
        cairo_fill(cr);
        cairo_pattern_destroy(radial);
    }

    /* A fixed seed keeps the pattern identical on every start. */
    unsigned int seed = 20260826;
    for (int i = 0; i < 90; i++) {
        seed = seed * 1103515245u + 12345u;
        double dx = (double)((seed >> 8) % 10000) / 10000.0;
        seed = seed * 1103515245u + 12345u;
        double dy = (double)((seed >> 8) % 10000) / 10000.0;
        seed = seed * 1103515245u + 12345u;
        double radius = 8.0 + (double)((seed >> 8) % 26);
        seed = seed * 1103515245u + 12345u;
        double tone = (double)((seed >> 8) % 100) / 100.0;

        double cx = dx * width;
        double cy = dy * height;
        double shade = 0.55 + tone * 0.4;

        cairo_pattern_t *dot = cairo_pattern_create_radial(cx, cy, 0, cx, cy, radius);
        cairo_pattern_add_color_stop_rgba(dot, 0.0, shade, shade, shade * 1.1, 0.10);
        cairo_pattern_add_color_stop_rgba(dot, 1.0, shade, shade, shade * 1.1, 0.0);
        cairo_set_source(cr, dot);
        cairo_arc(cr, cx, cy, radius, 0, 2 * G_PI);
        cairo_fill(cr);
        cairo_pattern_destroy(dot);
    }
}

/* Expands a leading "~/" to the user's home folder. The caller frees the
 * result with g_free(). */
static char *expand_home(const char *path) {
    if (path[0] == '~' && (path[1] == '/' || path[1] == '\0')) {
        return g_build_filename(g_get_home_dir(), path + 1, NULL);
    }
    return g_strdup(path);
}

/* Loads an image and scales it to cover the whole screen, cropping the
 * overflow evenly on both sides so the middle of the picture stays in view.
 * Returns an image surface of exactly width x height, or NULL on failure. */
static cairo_surface_t *load_wallpaper_image(const char *path, int width, int height) {
    GError *err = NULL;
    GdkPixbuf *source = gdk_pixbuf_new_from_file(path, &err);
    if (!source) {
        fprintf(stderr, "noco-wm: cannot load wallpaper %s: %s\n", path, err->message);
        g_error_free(err);
        return NULL;
    }

    double scale = fmax((double)width / gdk_pixbuf_get_width(source),
                        (double)height / gdk_pixbuf_get_height(source));
    int scaled_w = (int)ceil(gdk_pixbuf_get_width(source) * scale);
    int scaled_h = (int)ceil(gdk_pixbuf_get_height(source) * scale);
    if (scaled_w < width) scaled_w = width;
    if (scaled_h < height) scaled_h = height;

    GdkPixbuf *scaled = gdk_pixbuf_scale_simple(source, scaled_w, scaled_h, GDK_INTERP_BILINEAR);
    g_object_unref(source);
    if (!scaled) return NULL;

    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, width, height);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(surface);
        g_object_unref(scaled);
        return NULL;
    }

    int crop_x = (scaled_w - width) / 2;
    int crop_y = (scaled_h - height) / 2;
    int channels = gdk_pixbuf_get_n_channels(scaled);
    int src_stride = gdk_pixbuf_get_rowstride(scaled);
    const guchar *src = gdk_pixbuf_get_pixels(scaled);

    cairo_surface_flush(surface);
    unsigned char *dst = cairo_image_surface_get_data(surface);
    int dst_stride = cairo_image_surface_get_stride(surface);

    for (int y = 0; y < height; y++) {
        const guchar *in = src + (size_t)(y + crop_y) * src_stride + (size_t)crop_x * channels;
        uint32_t *out = (uint32_t *)(dst + (size_t)y * dst_stride);
        for (int x = 0; x < width; x++, in += channels) {
            out[x] = ((uint32_t)in[0] << 16) | ((uint32_t)in[1] << 8) | in[2];
        }
    }
    cairo_surface_mark_dirty(surface);

    g_object_unref(scaled);
    return surface;
}

/* Makes pm the wallpaper and advertises it under the two conventional root
 * properties, which is how the panel, launcher and the other pieces find
 * the picture to blur. */
static void publish_wallpaper(WmState *wm, Pixmap pm) {
    XSetWindowBackgroundPixmap(wm->dpy, wm->root, pm);
    XClearWindow(wm->dpy, wm->root);

    const char *names[] = { "_XROOTPMAP_ID", "ESETROOT_PMAP_ID" };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        XChangeProperty(wm->dpy, wm->root, XInternAtom(wm->dpy, names[i], False),
            XA_PIXMAP, 32, PropModeReplace, (unsigned char *)&pm, 1);
    }
}

/* Uploads a finished image to a new server-side pixmap in one go. */
static Pixmap create_wallpaper_pixmap(WmState *wm, cairo_surface_t *image) {
    Pixmap pm = XCreatePixmap(wm->dpy, wm->root, wm->screen_w, wm->screen_h,
        DefaultDepth(wm->dpy, wm->screen));

    cairo_surface_t *target = cairo_xlib_surface_create(wm->dpy, pm,
        DefaultVisual(wm->dpy, wm->screen), wm->screen_w, wm->screen_h);
    cairo_t *cr = cairo_create(target);

    cairo_set_source_surface(cr, image, 0, 0);
    cairo_paint(cr);

    cairo_destroy(cr);
    cairo_surface_flush(target);
    cairo_surface_destroy(target);
    return pm;
}

/* Chooses the wallpaper at startup, in this order:
 *   1. the image named by "wallpaper" in the config, if it loads;
 *   2. a wallpaper another tool has already set;
 *   3. the built-in gradient. */
void background_setup(WmState *wm) {
    if (wm->cfg.wallpaper[0]) {
        char *path = expand_home(wm->cfg.wallpaper);
        cairo_surface_t *image = load_wallpaper_image(path, wm->screen_w, wm->screen_h);
        g_free(path);

        if (image) {
            Pixmap pm = create_wallpaper_pixmap(wm, image);
            cairo_surface_destroy(image);
            publish_wallpaper(wm, pm);
            return;
        }
    }

    unsigned long existing;
    if (noco_get_single32(wm->dpy, wm->root, XInternAtom(wm->dpy, "_XROOTPMAP_ID", False),
            XA_PIXMAP, &existing) && existing != None) {
        return;
    }

    /* The gradient is drawn in this process and uploaded once. Asking the X
     * server to draw it instead means it renders ninety-odd gradients
     * itself, which takes seconds on software-rendered servers. */
    cairo_surface_t *image = cairo_image_surface_create(CAIRO_FORMAT_RGB24,
        wm->screen_w, wm->screen_h);
    cairo_t *cr = cairo_create(image);
    draw_default_wallpaper(cr, wm->screen_w, wm->screen_h);
    cairo_destroy(cr);

    publish_wallpaper(wm, create_wallpaper_pixmap(wm, image));
    cairo_surface_destroy(image);
}
