#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <cairo.h>
#include <cairo-xlib.h>
#include <X11/Xatom.h>
#include "wm.h"
#include "render.h"
#include "wintitle.h"

#define BTN_SIZE 20
#define BTN_PAD 5

static void button_rects(WmState *wm, Client *c, int rects[3][4]) {
    int tb = wm->cfg.titlebar_height;
    int y = (tb - BTN_SIZE) / 2;
    int right = c->w - BTN_PAD - BTN_SIZE;

    rects[0][0] = right; rects[0][1] = y; rects[0][2] = BTN_SIZE; rects[0][3] = BTN_SIZE;
    right -= BTN_SIZE + BTN_PAD;
    rects[1][0] = right; rects[1][1] = y; rects[1][2] = BTN_SIZE; rects[1][3] = BTN_SIZE;
    right -= BTN_SIZE + BTN_PAD;
    rects[2][0] = right; rects[2][1] = y; rects[2][2] = BTN_SIZE; rects[2][3] = BTN_SIZE;
}

/* Resize zones, in pixels. The grab area on the sides is as wide as the
 * visible frame border plus the invisible padding. The top edge only gets a
 * thin strip so it does not swallow the title bar buttons. Corners are
 * L-shaped: a stretch along both neighbouring edges counts as the corner,
 * which makes them far easier to hit than a square. */
#define MIN_SIDE_GRAB 8
#define TOP_GRAB 4
#define CORNER_ARM_EXTRA 14

/* Width of the resize zone along the left, right and bottom edges, and
 * its height along the top edge. Both are measured from the outer edge of
 * the padded frame. */
void frame_grab_sizes(WmState *wm, int *side, int *top) {
    int pad = wm->cfg.resize_padding;
    *side = pad + wm->cfg.frame_margin;
    if (*side < MIN_SIDE_GRAB) *side = MIN_SIDE_GRAB;
    *top = pad + TOP_GRAB;
}

/* lx and ly are relative to the top left corner of the padded frame. */
int hit_test_frame(WmState *wm, Client *c, int lx, int ly, int *out_edges) {
    int tb = wm->cfg.titlebar_height;
    int pad = wm->cfg.resize_padding;
    int side, top;
    frame_grab_sizes(wm, &side, &top);
    int arm = side + CORNER_ARM_EXTRA;
    int outer_w = c->w + 2 * pad;
    int outer_h = c->h + 2 * pad;

    int on_w = lx < side;
    int on_e = lx >= outer_w - side;
    int on_n = ly < top;
    int on_s = ly >= outer_h - side;

    int edges = EDGE_NONE;
    if (on_w || on_e || on_n || on_s) {
        int along_x = on_n || on_s;
        int along_y = on_w || on_e;
        if (on_w || (along_x && lx < arm)) edges |= EDGE_W;
        if (on_e || (along_x && lx >= outer_w - arm)) edges |= EDGE_E;
        if (on_n || (along_y && ly < arm)) edges |= EDGE_N;
        if (on_s || (along_y && ly >= outer_h - arm)) edges |= EDGE_S;
    }

    *out_edges = edges;
    if (edges != EDGE_NONE) return HIT_RESIZE;

    int visual_lx = lx - pad;
    int visual_ly = ly - pad;
    if (visual_ly >= 0 && visual_ly < tb) {
        int rects[3][4];
        button_rects(wm, c, rects);
        if (visual_lx >= rects[0][0] && visual_lx < rects[0][0] + rects[0][2]) return HIT_CLOSE;
        if (visual_lx >= rects[1][0] && visual_lx < rects[1][0] + rects[1][2]) return HIT_MAXIMIZE;
        if (visual_lx >= rects[2][0] && visual_lx < rects[2][0] + rects[2][2]) return HIT_MINIMIZE;
        return HIT_TITLEBAR;
    }

    return HIT_NONE;
}

static void draw_button_glyph(cairo_t *cr, int type, double cx, double cy, double s) {
    cairo_set_line_width(cr, 1.3);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.9);

    if (type == HIT_CLOSE) {
        cairo_move_to(cr, cx - s, cy - s);
        cairo_line_to(cr, cx + s, cy + s);
        cairo_move_to(cr, cx + s, cy - s);
        cairo_line_to(cr, cx - s, cy + s);
        cairo_stroke(cr);
    } else if (type == HIT_MAXIMIZE) {
        cairo_rectangle(cr, cx - s, cy - s, s * 2, s * 2);
        cairo_stroke(cr);
    } else if (type == HIT_MINIMIZE) {
        cairo_move_to(cr, cx - s, cy + s);
        cairo_line_to(cr, cx + s, cy + s);
        cairo_stroke(cr);
    }
}

/* The frame is drawn into an off-screen pixmap and then copied to the
 * window. The pixmap is also what repairs the window when something that
 * was on top of it, such as the drag outline, moves away. Without it every
 * exposure would have to run the full (and slow) glass drawing again, and
 * exposures during a drag could not be repaired at all. */
static Pixmap frame_pixmap(WmState *wm, Client *c, int outer_w, int outer_h) {
    if (c->back && (c->back_w != outer_w || c->back_h != outer_h)) {
        XFreePixmap(wm->dpy, c->back);
        c->back = None;
    }
    if (!c->back) {
        c->back = XCreatePixmap(wm->dpy, c->frame, outer_w, outer_h,
            DefaultDepth(wm->dpy, wm->screen));
        c->back_w = outer_w;
        c->back_h = outer_h;
    }
    return c->back;
}

/* Repairs the exposed part of a frame from the saved drawing. */
void decoration_expose(WmState *wm, Client *c, XExposeEvent *ev) {
    int pad = wm->cfg.resize_padding;
    int outer_w = c->w + 2 * pad;
    int outer_h = c->h + 2 * pad;

    if (c->back && c->back_w == outer_w && c->back_h == outer_h) {
        XCopyArea(wm->dpy, c->back, c->frame, DefaultGC(wm->dpy, wm->screen),
            ev->x, ev->y, ev->width, ev->height, ev->x, ev->y);
    } else if (ev->count == 0) {
        redraw_decorations(wm, c);
    }
}

void redraw_decorations(WmState *wm, Client *c) {
    int pad = wm->cfg.resize_padding;
    int outer_w = c->w + 2 * pad;
    int outer_h = c->h + 2 * pad;

    Pixmap back = frame_pixmap(wm, c, outer_w, outer_h);
    cairo_surface_t *surface = cairo_xlib_surface_create(
        wm->dpy, back, DefaultVisual(wm->dpy, wm->screen), outer_w, outer_h);
    cairo_t *cr = cairo_create(surface);

    cairo_save(cr);
    cairo_translate(cr, pad, pad);

    int focused = (wm->focused == c);

    noco_draw_pseudo_transparent(cr, &wm->wc, &wm->cfg,
        c->x, c->y, c->w, c->h,
        wm->cfg.corner_radius, NOCO_CORNER_ALL);

    unsigned long accent = wm->cfg.focus_color;
    cairo_set_source_rgba(cr,
        ((accent >> 16) & 0xFF) / 255.0,
        ((accent >> 8) & 0xFF) / 255.0,
        (accent & 0xFF) / 255.0,
        focused ? 0.9 : 0.0);
    cairo_rectangle(cr, 0, wm->cfg.titlebar_height - 2, c->w, 2);
    cairo_fill(cr);

    char title[128];
    noco_get_window_title(wm->dpy, c->win, title, sizeof(title));
    cairo_select_font_face(cr, wm->cfg.font, CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, 12);
    cairo_set_source_rgba(cr,
        ((wm->cfg.titlebar_text_color >> 16) & 0xFF) / 255.0,
        ((wm->cfg.titlebar_text_color >> 8) & 0xFF) / 255.0,
        (wm->cfg.titlebar_text_color & 0xFF) / 255.0,
        focused ? 0.95 : 0.5);

    cairo_text_extents_t ext;
    cairo_text_extents(cr, title, &ext);
    double text_y = wm->cfg.titlebar_height / 2.0 - ext.height / 2.0 - ext.y_bearing;
    int rects[3][4];
    button_rects(wm, c, rects);

    /* Long titles stop short of the buttons. */
    int buttons_left = rects[0][0];
    for (int i = 1; i < 3; i++) {
        if (rects[i][0] < buttons_left) buttons_left = rects[i][0];
    }
    cairo_save(cr);
    cairo_rectangle(cr, 0, 0, buttons_left > 6 ? buttons_left - 6 : 0,
        wm->cfg.titlebar_height);
    cairo_clip(cr);
    cairo_move_to(cr, 10, text_y);
    cairo_show_text(cr, title);
    cairo_restore(cr);

    int types[3] = {HIT_CLOSE, HIT_MAXIMIZE, HIT_MINIMIZE};
    for (int i = 0; i < 3; i++) {
        double bx = rects[i][0], by = rects[i][1], bw = rects[i][2], bh = rects[i][3];
        int is_hovered = (c->hovered_button == types[i]);

        cairo_save(cr);
        cairo_translate(cr, bx, by);

        if (types[i] == HIT_CLOSE) {
            cairo_set_source_rgba(cr, 0.85, 0.25, 0.25, is_hovered ? 1.0 : 0.78);
        } else {
            cairo_set_source_rgba(cr, 1, 1, 1, is_hovered ? 0.22 : 0.10);
        }
        noco_rounded_rect_path(cr, bw, bh, wm->cfg.small_radius, NOCO_CORNER_ALL);
        cairo_fill(cr);

        draw_button_glyph(cr, types[i], bw / 2.0, bh / 2.0, 3.2);
        cairo_restore(cr);
    }

    cairo_restore(cr);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    cairo_surface_destroy(surface);

    XCopyArea(wm->dpy, back, c->frame, DefaultGC(wm->dpy, wm->screen),
        0, 0, outer_w, outer_h, 0, 0);
}
