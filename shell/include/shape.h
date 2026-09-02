#ifndef NOCO_SHAPE_H
#define NOCO_SHAPE_H

#include <X11/Xlib.h>
#include "render.h"

void noco_apply_rounded_shape(Display *dpy, Window win, int w, int h, int radius, int corners);
void noco_apply_rounded_shape_offset(Display *dpy, Window win, int total_w, int total_h,
    int visual_x, int visual_y, int visual_w, int visual_h, int radius, int corners);
void noco_clear_shape(Display *dpy, Window win);

#endif
