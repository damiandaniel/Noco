#include <stdlib.h>
#include <string.h>
#include <X11/Xatom.h>
#include "wallpaper.h"
#include "xprop.h"

/* Wallpaper tools (feh, nitrogen, xsetroot) publish their pixmap under one
 * of two conventional root properties; ESETROOT_PMAP_ID is the older name. */
static Pixmap get_root_pixmap(Display *dpy, Window root) {
    const char *names[] = { "_XROOTPMAP_ID", "ESETROOT_PMAP_ID" };

    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        unsigned long pixmap;
        if (noco_get_single32(dpy, root, XInternAtom(dpy, names[i], False),
                XA_PIXMAP, &pixmap) && pixmap != None) {
            return (Pixmap)pixmap;
        }
    }
    return None;
}

static int x_error_seen;

static int note_x_error(Display *dpy, XErrorEvent *ev) {
    (void)dpy;
    (void)ev;
    x_error_seen = 1;
    return 0;
}

void wallpaper_cache_init(WallpaperCache *wc, Display *dpy, Window root) {
    memset(wc, 0, sizeof(*wc));
    wc->dpy = dpy;
    wc->root = root;
    Screen *scr = DefaultScreenOfDisplay(dpy);
    wc->screen_w = WidthOfScreen(scr);
    wc->screen_h = HeightOfScreen(scr);
    wallpaper_cache_refresh(wc);
}

/* Copies the current wallpaper into an image surface we own, so drawing
 * never touches the live pixmap. Wallpaper tools free the old pixmap right
 * after publishing a new one, so a refresh can race with that. X errors are
 * swallowed for the duration of the copy and treated as "no wallpaper". */
int wallpaper_cache_refresh(WallpaperCache *wc) {
    Pixmap p = get_root_pixmap(wc->dpy, wc->root);

    if (wc->full_snapshot) {
        cairo_surface_destroy(wc->full_snapshot);
        wc->full_snapshot = NULL;
    }

    wc->root_pixmap = p;
    if (p == None) return 0;

    Visual *visual = DefaultVisual(wc->dpy, DefaultScreen(wc->dpy));
    cairo_surface_t *snapshot = cairo_image_surface_create(
        CAIRO_FORMAT_ARGB32, wc->screen_w, wc->screen_h);

    XSync(wc->dpy, False);
    x_error_seen = 0;
    XErrorHandler previous = XSetErrorHandler(note_x_error);

    cairo_surface_t *src = cairo_xlib_surface_create(
        wc->dpy, p, visual, wc->screen_w, wc->screen_h);
    cairo_t *cr = cairo_create(snapshot);
    cairo_set_source_surface(cr, src, 0, 0);
    cairo_paint(cr);
    cairo_destroy(cr);
    cairo_surface_destroy(src);

    XSync(wc->dpy, False);
    XSetErrorHandler(previous);

    if (x_error_seen || cairo_surface_status(snapshot) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(snapshot);
        wc->root_pixmap = None;
        return 0;
    }

    wc->full_snapshot = snapshot;
    return 1;
}

/* Cheap fake blur: downsample then upsample with bilinear filtering.
 * A fixed minimum intermediate size ("floor") keeps thin surfaces like
 * a titlebar strip from losing all wallpaper texture and collapsing
 * into a flat wash -- without it, a small region divided by a large
 * downscale factor rounds down to just 1-2px, which upsamples into
 * an almost solid gradient rather than a genuinely blurred image. */
#define BLUR_MIN_SAMPLE 6

cairo_surface_t *wallpaper_sample_blurred(WallpaperCache *wc, int x, int y, int w, int h, int downscale) {
    if (!wc->full_snapshot || w <= 0 || h <= 0) return NULL;
    if (downscale < 1) downscale = 1;

    int small_w = w / downscale;
    int small_h = h / downscale;
    if (small_w < BLUR_MIN_SAMPLE) small_w = (w < BLUR_MIN_SAMPLE) ? w : BLUR_MIN_SAMPLE;
    if (small_h < BLUR_MIN_SAMPLE) small_h = (h < BLUR_MIN_SAMPLE) ? h : BLUR_MIN_SAMPLE;
    if (small_w < 1) small_w = 1;
    if (small_h < 1) small_h = 1;

    cairo_surface_t *small = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, small_w, small_h);
    cairo_t *cr = cairo_create(small);
    cairo_scale(cr, (double)small_w / w, (double)small_h / h);
    cairo_set_source_surface(cr, wc->full_snapshot, -x, -y);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
    cairo_paint(cr);
    cairo_destroy(cr);

    cairo_surface_t *result = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cr = cairo_create(result);
    cairo_scale(cr, (double)w / small_w, (double)h / small_h);
    cairo_set_source_surface(cr, small, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
    cairo_paint(cr);
    cairo_destroy(cr);
    cairo_surface_destroy(small);

    return result;
}

void wallpaper_cache_free(WallpaperCache *wc) {
    if (wc->full_snapshot) cairo_surface_destroy(wc->full_snapshot);
    wc->full_snapshot = NULL;
}
