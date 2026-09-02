#include <stdio.h>
#include <string.h>
#include <X11/Xatom.h>
#include "wintitle.h"

void noco_get_window_title(Display *dpy, Window win, char *buf, size_t buflen) {
    Atom net_wm_name = XInternAtom(dpy, "_NET_WM_NAME", False);
    Atom utf8_string = XInternAtom(dpy, "UTF8_STRING", False);

    Atom actual_type;
    int actual_format;
    unsigned long nitems, bytes_after;
    unsigned char *data = NULL;

    if (XGetWindowProperty(dpy, win, net_wm_name, 0, 1024, False, utf8_string,
            &actual_type, &actual_format, &nitems, &bytes_after,
            &data) == Success && data && nitems > 0) {
        snprintf(buf, buflen, "%.*s", (int)nitems, (char *)data);
        XFree(data);
        return;
    }
    if (data) XFree(data);

    char *name = NULL;
    if (XFetchName(dpy, win, &name) && name) {
        snprintf(buf, buflen, "%s", name);
        XFree(name);
        return;
    }

    snprintf(buf, buflen, "Untitled");
}
