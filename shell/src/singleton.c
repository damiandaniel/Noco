#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <X11/Xatom.h>
#include "singleton.h"

static int window_still_valid(Display *dpy, Window win) {
    XWindowAttributes attr;
    return XGetWindowAttributes(dpy, win, &attr) != 0;
}

int noco_toggle_singleton(Display *dpy, Window root, const char *atom_name,
        const char *spawn_cmd) {
    Atom atom = XInternAtom(dpy, atom_name, False);
    Atom actual_type;
    int actual_format;
    unsigned long nitems, bytes_after;
    unsigned char *data = NULL;
    Window existing = None;

    if (XGetWindowProperty(dpy, root, atom, 0, 1, False, XA_WINDOW,
            &actual_type, &actual_format, &nitems, &bytes_after,
            &data) == Success && data) {
        existing = *(Window *)data;
        XFree(data);
    }

    if (existing != None && window_still_valid(dpy, existing)) {
        Atom wm_protocols = XInternAtom(dpy, "WM_PROTOCOLS", False);
        Atom wm_delete_window = XInternAtom(dpy, "WM_DELETE_WINDOW", False);

        XEvent ev = {0};
        ev.xclient.type = ClientMessage;
        ev.xclient.window = existing;
        ev.xclient.message_type = wm_protocols;
        ev.xclient.format = 32;
        ev.xclient.data.l[0] = (long)wm_delete_window;
        ev.xclient.data.l[1] = CurrentTime;
        XSendEvent(dpy, existing, False, NoEventMask, &ev);
        XFlush(dpy);
        return 1;
    }

    /* The property pointed at a window that's already gone (closed via
     * some other path, or mid-teardown). Clear the stale marker so we
     * don't keep tripping this branch, then fall through and spawn. */
    if (existing != None) {
        XDeleteProperty(dpy, root, atom);
    }

    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        execlp("/bin/sh", "/bin/sh", "-c", spawn_cmd, (char *)NULL);
        _exit(127);
    } else if (pid > 0) {
        signal(SIGCHLD, SIG_IGN);
    }
    return 0;
}
