#include "wm.h"

/* The drag outline is four thin override-redirect windows, one per side.
 *
 * It used to be drawn straight onto the root window with an XOR pen. That
 * only looks right while nothing underneath changes: any window that
 * repainted mid-drag left a ghost behind, and erasing the old outline
 * could not be trusted. Real windows are mapped, moved and unmapped
 * cleanly, so nothing can be left over. */

#define OUTLINE_THICKNESS 2

void outline_init(WmState *wm) {
    XSetWindowAttributes attr;
    attr.override_redirect = True;
    attr.background_pixel = wm->cfg.focus_color;

    for (int i = 0; i < 4; i++) {
        wm->outline_win[i] = XCreateWindow(wm->dpy, wm->root, -10, -10, 1, 1, 0,
            CopyFromParent, InputOutput, CopyFromParent,
            CWOverrideRedirect | CWBackPixel, &attr);
    }
}

static void place_outline(WmState *wm, int x, int y, int w, int h) {
    int t = OUTLINE_THICKNESS;
    if (w < 2 * t) w = 2 * t;
    if (h < 2 * t) h = 2 * t;

    XMoveResizeWindow(wm->dpy, wm->outline_win[0], x, y, w, t);
    XMoveResizeWindow(wm->dpy, wm->outline_win[1], x, y + h - t, w, t);
    XMoveResizeWindow(wm->dpy, wm->outline_win[2], x, y, t, h);
    XMoveResizeWindow(wm->dpy, wm->outline_win[3], x + w - t, y, t, h);
}

void outline_begin(WmState *wm, int x, int y, int w, int h) {
    wm->outline_x = x;
    wm->outline_y = y;
    wm->outline_w = w;
    wm->outline_h = h;
    wm->outline_active = 1;

    place_outline(wm, x, y, w, h);
    for (int i = 0; i < 4; i++) XMapRaised(wm->dpy, wm->outline_win[i]);
}

void outline_update(WmState *wm, int x, int y, int w, int h) {
    if (!wm->outline_active) return;
    if (x == wm->outline_x && y == wm->outline_y && w == wm->outline_w && h == wm->outline_h) {
        return;
    }

    wm->outline_x = x;
    wm->outline_y = y;
    wm->outline_w = w;
    wm->outline_h = h;
    place_outline(wm, x, y, w, h);
}

void outline_end(WmState *wm) {
    if (!wm->outline_active) return;

    for (int i = 0; i < 4; i++) XUnmapWindow(wm->dpy, wm->outline_win[i]);
    wm->outline_active = 0;
}
