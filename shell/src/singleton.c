#include <X11/Xatom.h>
#include "singleton.h"
#include "spawn.h"
#include "xprop.h"

static int ignore_x_error(Display *dpy, XErrorEvent *ev) {
    (void)dpy;
    (void)ev;
    return 0;
}

/* Probes the window with errors temporarily swallowed. Without this, asking
 * about a window that has just vanished would trigger the program's X error
 * handler, which for many programs means exiting. */
static int window_still_valid(Display *dpy, Window win) {
    XWindowAttributes attr;

    XSync(dpy, False);
    XErrorHandler previous = XSetErrorHandler(ignore_x_error);
    Status ok = XGetWindowAttributes(dpy, win, &attr);
    XSync(dpy, False);
    XSetErrorHandler(previous);

    return ok != 0;
}

static void request_close(Display *dpy, Window win) {
    XEvent ev = {0};
    ev.xclient.type = ClientMessage;
    ev.xclient.window = win;
    ev.xclient.message_type = XInternAtom(dpy, "WM_PROTOCOLS", False);
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = (long)XInternAtom(dpy, "WM_DELETE_WINDOW", False);
    ev.xclient.data.l[1] = CurrentTime;
    XSendEvent(dpy, win, False, NoEventMask, &ev);
    XFlush(dpy);
}

int noco_toggle_singleton(Display *dpy, Window root, const char *atom_name,
        const char *spawn_cmd) {
    Atom atom = XInternAtom(dpy, atom_name, False);
    unsigned long existing = None;

    if (noco_get_single32(dpy, root, atom, XA_WINDOW, &existing) &&
            window_still_valid(dpy, (Window)existing)) {
        request_close(dpy, (Window)existing);
        return 1;
    }

    /* Either nothing is registered, or the registered window is already
     * gone. Clear any stale marker and start a fresh instance. */
    if (existing != None) XDeleteProperty(dpy, root, atom);

    noco_spawn(spawn_cmd);
    return 0;
}
