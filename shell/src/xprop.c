#include "xprop.h"

unsigned long *noco_get_property32(Display *dpy, Window win, Atom property,
        Atom type, long max_items, unsigned long *n_items) {
    Atom actual_type;
    int actual_format;
    unsigned long nitems, bytes_after;
    unsigned char *data = NULL;

    *n_items = 0;

    if (XGetWindowProperty(dpy, win, property, 0, max_items, False, type,
            &actual_type, &actual_format, &nitems, &bytes_after,
            &data) != Success || !data) {
        return NULL;
    }

    if (actual_type != type || actual_format != 32 || nitems == 0) {
        XFree(data);
        return NULL;
    }

    *n_items = nitems;
    return (unsigned long *)data;
}

int noco_get_single32(Display *dpy, Window win, Atom property, Atom type,
        unsigned long *out) {
    unsigned long n;
    unsigned long *values = noco_get_property32(dpy, win, property, type, 1, &n);
    if (!values) return 0;

    *out = values[0];
    XFree(values);
    return 1;
}
