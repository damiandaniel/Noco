#ifndef NOCO_WINTITLE_H
#define NOCO_WINTITLE_H

#include <X11/Xlib.h>
#include <stddef.h>

void noco_get_window_title(Display *dpy, Window win, char *buf, size_t buflen);

#endif
