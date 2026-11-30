#ifndef NOCO_XPROP_H
#define NOCO_XPROP_H

#include <X11/Xlib.h>

/* Reads up to max_items values of a 32-bit property.
 *
 * Properties are written by arbitrary clients, so the type and format are
 * verified before the data is handed back. On any mismatch, or if the
 * property is missing or empty, NULL is returned and *n_items is 0.
 * Otherwise the caller owns the array and must release it with XFree().
 * Values are unsigned long because that is how Xlib stores 32-bit items
 * on 64-bit platforms. */
unsigned long *noco_get_property32(Display *dpy, Window win, Atom property,
    Atom type, long max_items, unsigned long *n_items);

/* Convenience wrapper for single-valued properties. Returns 1 and stores
 * the value in *out on success, 0 otherwise. */
int noco_get_single32(Display *dpy, Window win, Atom property, Atom type,
    unsigned long *out);

#endif
