#include <math.h>
#include <glib.h>
#include "render.h"

void noco_rounded_rect_path(cairo_t *cr, double w, double h, double r, int corners) {
    /* A radius beyond half the shorter side would make the arcs overlap. */
    double max_r = fmin(w, h) / 2.0;
    if (r > max_r) r = max_r;
    if (r < 0) r = 0;

    double tl = (corners & NOCO_CORNER_TOP_LEFT) ? r : 0;
    double tr = (corners & NOCO_CORNER_TOP_RIGHT) ? r : 0;
    double br = (corners & NOCO_CORNER_BOTTOM_RIGHT) ? r : 0;
    double bl = (corners & NOCO_CORNER_BOTTOM_LEFT) ? r : 0;

    cairo_new_sub_path(cr);
    cairo_move_to(cr, tl, 0);
    cairo_line_to(cr, w - tr, 0);
    if (tr > 0) cairo_arc(cr, w - tr, tr, tr, -G_PI_2, 0);
    cairo_line_to(cr, w, h - br);
    if (br > 0) cairo_arc(cr, w - br, h - br, br, 0, G_PI_2);
    cairo_line_to(cr, bl, h);
    if (bl > 0) cairo_arc(cr, bl, h - bl, bl, G_PI_2, G_PI);
    cairo_line_to(cr, 0, tl);
    if (tl > 0) cairo_arc(cr, tl, tl, tl, G_PI, 3 * G_PI_2);
    cairo_close_path(cr);
}

/* Stage 1: the blurred wallpaper sample behind this surface, or a flat
 * fallback if no wallpaper is available yet. */
static void draw_backdrop(cairo_t *cr, WallpaperCache *wc, const NocoConfig *cfg,
        int screen_x, int screen_y, int w, int h) {
    cairo_surface_t *sample = wallpaper_sample_blurred(
        wc, screen_x, screen_y, w, h, cfg->blur_downscale);

    if (sample) {
        cairo_set_source_surface(cr, sample, 0, 0);
        cairo_paint(cr);
        cairo_surface_destroy(sample);
    } else {
        cairo_set_source_rgb(cr, 0.07, 0.08, 0.10);
        cairo_paint(cr);
    }
}

/* Stage 2: the colored glass tint over the blurred backdrop. */
static void draw_tint(cairo_t *cr, const NocoConfig *cfg) {
    cairo_set_source_rgba(cr, cfg->tint_r, cfg->tint_g, cfg->tint_b, cfg->tint_alpha);
    cairo_paint(cr);
}

/* Stage 3: Aero-style gloss — a soft white highlight band across the
 * upper portion of the surface, as if light were catching the glass. */
static void draw_gloss(cairo_t *cr, const NocoConfig *cfg, int h) {
    if (cfg->gloss_alpha <= 0.0) return;

    double gloss_h = h * 0.45;
    if (gloss_h > 70) gloss_h = 70;

    cairo_pattern_t *gloss = cairo_pattern_create_linear(0, 0, 0, gloss_h);
    cairo_pattern_add_color_stop_rgba(gloss, 0.0, 1, 1, 1, cfg->gloss_alpha);
    cairo_pattern_add_color_stop_rgba(gloss, 1.0, 1, 1, 1, 0.0);
    cairo_set_source(cr, gloss);
    cairo_paint(cr);
    cairo_pattern_destroy(gloss);
}

/* Stage 4: a radial vignette, darkening toward the edges for depth. */
static void draw_vignette(cairo_t *cr, int w, int h) {
    double diag = sqrt((double)w * w + (double)h * h) / 2.0;
    cairo_pattern_t *vignette = cairo_pattern_create_radial(
        w / 2.0, h / 2.0, diag * 0.5, w / 2.0, h / 2.0, diag);
    cairo_pattern_add_color_stop_rgba(vignette, 0.0, 0, 0, 0, 0.0);
    cairo_pattern_add_color_stop_rgba(vignette, 1.0, 0, 0, 0, 0.22);
    cairo_set_source(cr, vignette);
    cairo_paint(cr);
    cairo_pattern_destroy(vignette);
}

void noco_draw_pseudo_transparent(
    cairo_t *cr, WallpaperCache *wc, const NocoConfig *cfg,
    int screen_x, int screen_y, int w, int h,
    double corner_radius, int corners) {

    cairo_save(cr);
    noco_rounded_rect_path(cr, w, h, corner_radius, corners);
    cairo_clip(cr);

    draw_backdrop(cr, wc, cfg, screen_x, screen_y, w, h);
    draw_tint(cr, cfg);
    draw_gloss(cr, cfg, h);
    draw_vignette(cr, w, h);

    cairo_restore(cr);
}
