#include <stdlib.h>
#include <string.h>
#include <X11/Xatom.h>
#include "wm.h"
#include "xprop.h"

void init_ewmh(WmState *wm) {
    wm->net_wm_strut = XInternAtom(wm->dpy, "_NET_WM_STRUT", False);
    wm->net_wm_strut_partial = XInternAtom(wm->dpy, "_NET_WM_STRUT_PARTIAL", False);
    wm->net_wm_window_type = XInternAtom(wm->dpy, "_NET_WM_WINDOW_TYPE", False);
    wm->net_wm_window_type_dock = XInternAtom(wm->dpy, "_NET_WM_WINDOW_TYPE_DOCK", False);
    wm->net_current_desktop = XInternAtom(wm->dpy, "_NET_CURRENT_DESKTOP", False);
    wm->net_number_of_desktops = XInternAtom(wm->dpy, "_NET_NUMBER_OF_DESKTOPS", False);
    wm->net_active_window = XInternAtom(wm->dpy, "_NET_ACTIVE_WINDOW", False);
    wm->net_client_list = XInternAtom(wm->dpy, "_NET_CLIENT_LIST", False);
    wm->net_wm_state = XInternAtom(wm->dpy, "_NET_WM_STATE", False);
    wm->net_wm_state_hidden = XInternAtom(wm->dpy, "_NET_WM_STATE_HIDDEN", False);
    wm->net_supported = XInternAtom(wm->dpy, "_NET_SUPPORTED", False);
    wm->net_wm_desktop = XInternAtom(wm->dpy, "_NET_WM_DESKTOP", False);

    Atom supported[] = {
        wm->net_wm_strut, wm->net_wm_strut_partial,
        wm->net_wm_window_type, wm->net_wm_window_type_dock,
        wm->net_current_desktop, wm->net_number_of_desktops,
        wm->net_active_window, wm->net_client_list,
        wm->net_wm_state, wm->net_wm_state_hidden
    };
    XChangeProperty(wm->dpy, wm->root, wm->net_supported, XA_ATOM, 32,
        PropModeReplace, (unsigned char *)supported,
        sizeof(supported) / sizeof(Atom));

    long ndesktops = NOCO_MAX_WORKSPACES;
    XChangeProperty(wm->dpy, wm->root, wm->net_number_of_desktops, XA_CARDINAL, 32,
        PropModeReplace, (unsigned char *)&ndesktops, 1);

    long cur = wm->active_workspace;
    XChangeProperty(wm->dpy, wm->root, wm->net_current_desktop, XA_CARDINAL, 32,
        PropModeReplace, (unsigned char *)&cur, 1);
}

void update_net_client_list(WmState *wm) {
    int count = 0;
    for (Client *c = wm->clients; c; c = c->next) count++;

    Window *wins = malloc(sizeof(Window) * (count > 0 ? count : 1));
    if (!wins) return;

    int i = 0;
    for (Client *c = wm->clients; c; c = c->next) wins[i++] = c->win;

    XChangeProperty(wm->dpy, wm->root, wm->net_client_list, XA_WINDOW, 32,
        PropModeReplace, (unsigned char *)wins, count);
    free(wins);
}

void set_current_desktop_property(WmState *wm) {
    long cur = wm->active_workspace;
    XChangeProperty(wm->dpy, wm->root, wm->net_current_desktop, XA_CARDINAL, 32,
        PropModeReplace, (unsigned char *)&cur, 1);
}

static int window_is_dock(WmState *wm, Window w) {
    unsigned long n;
    unsigned long *types = noco_get_property32(wm->dpy, w,
        wm->net_wm_window_type, XA_ATOM, 16, &n);
    if (!types) return 0;

    int is_dock = 0;
    for (unsigned long i = 0; i < n; i++) {
        if (types[i] == wm->net_wm_window_type_dock) is_dock = 1;
    }
    XFree(types);
    return is_dock;
}

/* Reads the space a dock wants reserved, as {left, right, top, bottom}.
 * The newer _NET_WM_STRUT_PARTIAL wins over the plain _NET_WM_STRUT. */
static int read_strut(WmState *wm, Window w, unsigned long strut[4]) {
    Atom props[] = { wm->net_wm_strut_partial, wm->net_wm_strut };

    for (size_t i = 0; i < sizeof(props) / sizeof(props[0]); i++) {
        unsigned long n;
        unsigned long *values = noco_get_property32(wm->dpy, w, props[i],
            XA_CARDINAL, 12, &n);
        if (!values) continue;

        int ok = (n >= 4);
        if (ok) memcpy(strut, values, 4 * sizeof(unsigned long));
        XFree(values);
        if (ok) return 1;
    }
    return 0;
}

/* A dock is untrusted input like any other client, so its reservation is
 * capped at half the screen. That keeps the work area from ever collapsing. */
static int cap_strut(unsigned long value, int screen_extent) {
    unsigned long limit = (unsigned long)(screen_extent / 2);
    return (int)(value > limit ? limit : value);
}

void update_work_area(WmState *wm) {
    int top = 0, bottom = 0, left = 0, right = 0;

    Window root_ret, parent_ret, *children;
    unsigned int n;
    if (XQueryTree(wm->dpy, wm->root, &root_ret, &parent_ret, &children, &n)) {
        for (unsigned int i = 0; i < n; i++) {
            unsigned long strut[4];
            if (!window_is_dock(wm, children[i])) continue;
            if (!read_strut(wm, children[i], strut)) continue;

            int l = cap_strut(strut[0], wm->screen_w);
            int r = cap_strut(strut[1], wm->screen_w);
            int t = cap_strut(strut[2], wm->screen_h);
            int b = cap_strut(strut[3], wm->screen_h);
            if (l > left) left = l;
            if (r > right) right = r;
            if (t > top) top = t;
            if (b > bottom) bottom = b;
        }
        if (children) XFree(children);
    }

    wm->work_x = left;
    wm->work_y = top;
    wm->work_w = wm->screen_w - left - right;
    wm->work_h = wm->screen_h - top - bottom;
}
