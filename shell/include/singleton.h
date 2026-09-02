#ifndef NOCO_SINGLETON_H
#define NOCO_SINGLETON_H

#include <X11/Xlib.h>

/* Checks a well-known root property for an existing window (set by that
 * window itself on startup, cleared on exit). If found and still valid,
 * sends it a standard WM_DELETE_WINDOW close request and returns 1. If
 * not found, spawns spawn_cmd via /bin/sh and returns 0. This gives a
 * simple toggle-to-close behavior for windows like the launcher, which
 * are otherwise just spawned fresh every time with no way to tell an
 * existing instance to close instead of stacking duplicates. */
int noco_toggle_singleton(Display *dpy, Window root, const char *atom_name,
    const char *spawn_cmd);

#endif
