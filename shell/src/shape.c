#include <stdlib.h>
#include <string.h>
#include <X11/extensions/shape.h>
#include "shape.h"

static int shape_extension_available(Display *dpy) {
    int event_base, error_base;
    static int checked = 0, available = 0;
    if (!checked) {
        available = XShapeQueryExtension(dpy, &event_base, &error_base);
        checked = 1;
    }
    return available;
}

static int inside_rounded_rect(int x, int y, int w, int h, int r, int corners) {
    if (x < 0 || y < 0 || x >= w || y >= h) return 0;
    if (r <= 0) return 1;

    int in_tl_box = (x < r && y < r);
    int in_tr_box = (x >= w - r && y < r);
    int in_bl_box = (x < r && y >= h - r);
    int in_br_box = (x >= w - r && y >= h - r);

    if (in_tl_box && (corners & NOCO_CORNER_TOP_LEFT)) {
        int dx = r - x, dy = r - y;
        return (dx * dx + dy * dy) <= r * r;
    }
    if (in_tr_box && (corners & NOCO_CORNER_TOP_RIGHT)) {
        int dx = x - (w - r - 1), dy = r - y;
        return (dx * dx + dy * dy) <= r * r;
    }
    if (in_bl_box && (corners & NOCO_CORNER_BOTTOM_LEFT)) {
        int dx = r - x, dy = y - (h - r - 1);
        return (dx * dx + dy * dy) <= r * r;
    }
    if (in_br_box && (corners & NOCO_CORNER_BOTTOM_RIGHT)) {
        int dx = x - (w - r - 1), dy = y - (h - r - 1);
        return (dx * dx + dy * dy) <= r * r;
    }

    return 1;
}

void noco_apply_rounded_shape(Display *dpy, Window win, int w, int h, int radius, int corners) {
    noco_apply_rounded_shape_offset(dpy, win, w, h, 0, 0, w, h, radius, corners);
}

void noco_apply_rounded_shape_offset(Display *dpy, Window win, int total_w, int total_h,
        int visual_x, int visual_y, int visual_w, int visual_h, int radius, int corners) {
    if (!shape_extension_available(dpy)) return;
    if (total_w <= 0 || total_h <= 0) return;

    if (visual_w <= 0 || visual_h <= 0) {
        noco_clear_shape(dpy, win);
        return;
    }

    int stride = (total_w + 7) / 8;
    unsigned char *buf = calloc((size_t)stride * total_h, 1);
    if (!buf) return;

    for (int y = 0; y < total_h; y++) {
        for (int x = 0; x < total_w; x++) {
            int lx = x - visual_x;
            int ly = y - visual_y;
            if (lx < 0 || ly < 0 || lx >= visual_w || ly >= visual_h) continue;
            if (inside_rounded_rect(lx, ly, visual_w, visual_h, radius, corners)) {
                buf[y * stride + x / 8] |= (1 << (x % 8));
            }
        }
    }

    Pixmap mask = XCreateBitmapFromData(dpy, win, (char *)buf, total_w, total_h);
    free(buf);
    if (mask == None) return;

    XShapeCombineMask(dpy, win, ShapeBounding, 0, 0, mask, ShapeSet);
    XFreePixmap(dpy, mask);

    XShapeCombineMask(dpy, win, ShapeInput, 0, 0, None, ShapeSet);
}

void noco_clear_shape(Display *dpy, Window win) {
    if (!shape_extension_available(dpy)) return;
    XShapeCombineMask(dpy, win, ShapeBounding, 0, 0, None, ShapeSet);
}
