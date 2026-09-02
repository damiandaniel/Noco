#include "wm.h"

static void draw_outline_rect(WmState *wm, int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) return;
    XDrawRectangle(wm->dpy, wm->root, wm->outline_gc, x, y, w - 1, h - 1);
}

void outline_begin(WmState *wm, int x, int y, int w, int h) {
    wm->outline_x = x;
    wm->outline_y = y;
    wm->outline_w = w;
    wm->outline_h = h;
    wm->outline_active = 1;
    draw_outline_rect(wm, x, y, w, h);
}

void outline_update(WmState *wm, int x, int y, int w, int h) {
    if (!wm->outline_active) return;
    if (x == wm->outline_x && y == wm->outline_y && w == wm->outline_w && h == wm->outline_h) {
        return;
    }
    draw_outline_rect(wm, wm->outline_x, wm->outline_y, wm->outline_w, wm->outline_h);
    wm->outline_x = x;
    wm->outline_y = y;
    wm->outline_w = w;
    wm->outline_h = h;
    draw_outline_rect(wm, x, y, w, h);
}

void outline_end(WmState *wm) {
    if (!wm->outline_active) return;
    draw_outline_rect(wm, wm->outline_x, wm->outline_y, wm->outline_w, wm->outline_h);
    wm->outline_active = 0;
}
