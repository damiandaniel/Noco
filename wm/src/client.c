#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include "wm.h"
#include "shape.h"

Client *client_find(WmState *wm, Window w) {
    for (Client *c = wm->clients; c; c = c->next)
        if (c->win == w) return c;
    return NULL;
}

Client *client_find_by_frame(WmState *wm, Window frame) {
    for (Client *c = wm->clients; c; c = c->next)
        if (c->frame == frame) return c;
    return NULL;
}

/* content_geometry / outer_geometry both start from c->x/y/w/h, the "visual"
 * rectangle: the glass you actually see. The real X window (the frame) is
 * padded by resize_padding on every side, so the resize grab zone can
 * straddle the true edge instead of sitting entirely inside it, without
 * changing what is drawn. */
static void content_geometry(WmState *wm, Client *c, int *cx, int *cy, int *cw, int *ch) {
    int m = wm->cfg.frame_margin;
    int tb = wm->cfg.titlebar_height;
    int pad = wm->cfg.resize_padding;
    *cx = pad + m;
    *cy = pad + tb;
    *cw = c->w - 2 * m;
    if (*cw < 1) *cw = 1;
    *ch = c->h - tb - m;
    if (*ch < 1) *ch = 1;
}

static void outer_geometry(WmState *wm, Client *c, int *ox, int *oy, int *ow, int *oh) {
    int pad = wm->cfg.resize_padding;
    *ox = c->x - pad;
    *oy = c->y - pad;
    *ow = c->w + 2 * pad;
    *oh = c->h + 2 * pad;
}

Client *client_find_by_handle(WmState *wm, Window handle) {
    for (Client *c = wm->clients; c; c = c->next)
        for (int i = 0; i < 4; i++)
            if (c->handle[i] == handle) return c;
    return NULL;
}

/* The frame is only drawn inside its visible shape, and the X server only
 * delivers clicks inside that shape too, so the invisible padding around a
 * window cannot catch them. Four input-only windows (top, bottom, left,
 * right) are laid over the resize zones instead. They draw nothing, sit
 * directly above their frame in the stacking order, and make the edges and
 * corners easy to grab from both sides of the border. */
static void place_handles(WmState *wm, Client *c) {
    int pad = wm->cfg.resize_padding;
    int side, top;
    frame_grab_sizes(wm, &side, &top);

    int fx = c->x - pad, fy = c->y - pad;
    int ow = c->w + 2 * pad, oh = c->h + 2 * pad;
    int mid = oh - top - side;
    if (mid < 1) mid = 1;

    int rects[4][4] = {
        { fx,            fy,            ow,   top },
        { fx,            fy + oh - side, ow,   side },
        { fx,            fy + top,      side, mid },
        { fx + ow - side, fy + top,      side, mid },
    };

    for (int i = 0; i < 4; i++) {
        XWindowChanges ch;
        ch.x = rects[i][0];
        ch.y = rects[i][1];
        ch.width = rects[i][2];
        ch.height = rects[i][3];
        ch.sibling = c->frame;
        ch.stack_mode = Above;
        XConfigureWindow(wm->dpy, c->handle[i],
            CWX | CWY | CWWidth | CWHeight | CWSibling | CWStackMode, &ch);
    }
}

static void create_handles(WmState *wm, Client *c) {
    XSetWindowAttributes attr;
    attr.override_redirect = True;
    attr.event_mask = ButtonPressMask | PointerMotionMask;

    for (int i = 0; i < 4; i++) {
        c->handle[i] = XCreateWindow(wm->dpy, wm->root, 0, 0, 1, 1, 0, 0,
            InputOnly, CopyFromParent, CWOverrideRedirect | CWEventMask, &attr);
    }
}

/* Frames and their resize handles always appear, disappear and move
 * together. */
void client_show_frame(WmState *wm, Client *c) {
    XMapWindow(wm->dpy, c->frame);
    place_handles(wm, c);
    for (int i = 0; i < 4; i++) XMapWindow(wm->dpy, c->handle[i]);
}

void client_hide_frame(WmState *wm, Client *c) {
    for (int i = 0; i < 4; i++) XUnmapWindow(wm->dpy, c->handle[i]);
    XUnmapWindow(wm->dpy, c->frame);
}

/* Decides the size and position a new window starts with.
 *
 * Applications often ask for more room than is comfortable, so the size is
 * capped at initial_max_percent of the work area, never below the minimum
 * size the application declares for itself. A window that asks for a
 * position keeps it. Anything else is centered: dialogs over the window they
 * belong to, all other windows in the middle of the work area. */
static void place_new_client(WmState *wm, Client *c, Window w) {
    XSizeHints hints;
    long supplied;
    memset(&hints, 0, sizeof(hints));
    int have_hints = XGetWMNormalHints(wm->dpy, w, &hints, &supplied);

    int max_w = wm->work_w * wm->cfg.initial_max_percent / 100;
    int max_h = wm->work_h * wm->cfg.initial_max_percent / 100;
    if (have_hints && (hints.flags & PMinSize)) {
        int min_w = hints.min_width + 2 * wm->cfg.frame_margin;
        int min_h = hints.min_height + wm->cfg.titlebar_height + wm->cfg.frame_margin;
        if (max_w < min_w) max_w = min_w;
        if (max_h < min_h) max_h = min_h;
    }
    if (c->w > max_w) c->w = max_w;
    if (c->h > max_h) c->h = max_h;

    if (have_hints && (hints.flags & (USPosition | PPosition))) return;

    int area_x = wm->work_x, area_y = wm->work_y;
    int area_w = wm->work_w, area_h = wm->work_h;

    Window parent_win;
    if (XGetTransientForHint(wm->dpy, w, &parent_win)) {
        Client *parent = client_find(wm, parent_win);
        if (parent) {
            area_x = parent->x;
            area_y = parent->y;
            area_w = parent->w;
            area_h = parent->h;
        }
    }

    c->x = area_x + (area_w - c->w) / 2;
    c->y = area_y + (area_h - c->h) / 2;
}

Client *client_create(WmState *wm, Window w, int is_new) {
    XWindowAttributes attr;
    if (!XGetWindowAttributes(wm->dpy, w, &attr)) return NULL;

    int m = wm->cfg.frame_margin;
    int tb = wm->cfg.titlebar_height;

    Client *c = calloc(1, sizeof(Client));
    if (!c) return NULL;
    c->win = w;
    c->x = attr.x;
    c->y = attr.y;
    c->w = attr.width + 2 * m;
    c->h = attr.height + tb + m;
    c->workspace = wm->active_workspace;
    c->snap = SNAP_NONE;

    if (is_new) place_new_client(wm, c, w);
    client_clamp_geometry(wm, &c->x, &c->y, &c->w, &c->h);

    int pad = wm->cfg.resize_padding;
    int ox, oy, ow, oh;
    outer_geometry(wm, c, &ox, &oy, &ow, &oh);

    XSetWindowAttributes fattr;
    fattr.background_pixel = wm->cfg.border_color;
    fattr.event_mask = SubstructureRedirectMask | SubstructureNotifyMask |
                        ButtonPressMask | ButtonReleaseMask | PointerMotionMask |
                        EnterWindowMask | LeaveWindowMask | ExposureMask;

    c->frame = XCreateWindow(wm->dpy, wm->root,
        ox, oy, ow, oh, 0,
        CopyFromParent, InputOutput, CopyFromParent,
        CWBackPixel | CWEventMask, &fattr);

    create_handles(wm, c);

    int cx, cy, cw, ch;
    content_geometry(wm, c, &cx, &cy, &cw, &ch);

    XAddToSaveSet(wm->dpy, w);
    XReparentWindow(wm->dpy, w, c->frame, cx, cy);
    XResizeWindow(wm->dpy, w, cw, ch);
    XSelectInput(wm->dpy, w, PropertyChangeMask);
    XMapWindow(wm->dpy, w);
    client_show_frame(wm, c);

    grab_buttons(wm, w);

    c->next = wm->clients;
    wm->clients = c;

    thumbnail_path_for(c->win, c->thumb_path, sizeof(c->thumb_path));
    c->has_thumb = 0;

    noco_apply_rounded_shape_offset(wm->dpy, c->frame, ow, oh,
        cx - m, pad, c->w, c->h, wm->cfg.corner_radius, NOCO_CORNER_ALL);
    redraw_decorations(wm, c);

    return c;
}

static void client_unlink(WmState *wm, Client *c) {
    if (wm->clients == c) {
        wm->clients = c->next;
    } else {
        for (Client *p = wm->clients; p; p = p->next) {
            if (p->next == c) {
                p->next = c->next;
                break;
            }
        }
    }
    if (wm->focused == c) wm->focused = NULL;
}

/* Drops every pointer the window manager keeps to a client that is about to
 * be freed. An application can close its window at any moment, including
 * halfway through a drag or while the Alt-Tab switcher is open, and a stale
 * pointer in either place would be used after free. */
static void release_references(WmState *wm, Client *c) {
    if (wm->drag_client == c) {
        outline_end(wm);
        XUngrabPointer(wm->dpy, CurrentTime);
        wm->drag_active = 0;
        wm->drag_mode = DRAG_NONE;
        wm->drag_edges = EDGE_NONE;
        wm->drag_client = NULL;
    }
    if (wm->last_titlebar_click_client == c) wm->last_titlebar_click_client = NULL;
    switcher_forget_client(wm, c);
}

void client_destroy(WmState *wm, Client *c) {
    release_references(wm, c);
    client_unlink(wm, c);
    if (c->has_thumb) unlink(c->thumb_path);
    client_hide_frame(wm, c);
    XReparentWindow(wm->dpy, c->win, wm->root, c->x, c->y);
    for (int i = 0; i < 4; i++) XDestroyWindow(wm->dpy, c->handle[i]);
    XDestroyWindow(wm->dpy, c->frame);
    if (c->back) XFreePixmap(wm->dpy, c->back);
    free(c);
}

void client_focus(WmState *wm, Client *c) {
    Client *prev = wm->focused;
    wm->focused = c;

    if (prev && prev != c) redraw_decorations(wm, prev);
    if (!c) return;

    redraw_decorations(wm, c);
    XSetInputFocus(wm->dpy, c->win, RevertToPointerRoot, CurrentTime);
    XRaiseWindow(wm->dpy, c->frame);
    place_handles(wm, c);

    XChangeProperty(wm->dpy, wm->root, wm->net_active_window, XA_WINDOW, 32,
        PropModeReplace, (unsigned char *)&c->win, 1);
}

void client_close(WmState *wm, Client *c) {
    int has_proto = 0;
    Atom *protocols;
    int n;
    if (XGetWMProtocols(wm->dpy, c->win, &protocols, &n)) {
        for (int i = 0; i < n; i++) {
            if (protocols[i] == wm->wm_delete_window) has_proto = 1;
        }
        XFree(protocols);
    }
    if (has_proto) {
        XEvent ev = {0};
        ev.xclient.type = ClientMessage;
        ev.xclient.window = c->win;
        ev.xclient.message_type = wm->wm_protocols;
        ev.xclient.format = 32;
        ev.xclient.data.l[0] = wm->wm_delete_window;
        ev.xclient.data.l[1] = CurrentTime;
        XSendEvent(wm->dpy, c->win, False, NoEventMask, &ev);
    } else {
        XKillClient(wm->dpy, c->win);
    }
}

/* Smallest frame size that still leaves a usable content area. */
void client_min_size(WmState *wm, int *min_w, int *min_h) {
    *min_w = 120 + 2 * wm->cfg.frame_margin;
    *min_h = 80 + wm->cfg.titlebar_height + wm->cfg.frame_margin;
}

void client_clamp_geometry(WmState *wm, int *x, int *y, int *w, int *h) {
    int min_w, min_h;
    client_min_size(wm, &min_w, &min_h);
    if (*w < min_w) *w = min_w;
    if (*h < min_h) *h = min_h;

    int max_w = wm->screen_w - 2 * wm->cfg.gap;
    int max_h = wm->screen_h - 2 * wm->cfg.gap;
    if (max_w < min_w) max_w = min_w;
    if (max_h < min_h) max_h = min_h;
    if (*w > max_w) *w = max_w;
    if (*h > max_h) *h = max_h;

    if (*x + *w > wm->screen_w) *x = wm->screen_w - *w;
    if (*y + *h > wm->screen_h) *y = wm->screen_h - *h;
    if (*x < 0) *x = 0;
    if (*y < 0) *y = 0;
}

void client_move_resize(WmState *wm, Client *c, int x, int y, int w, int h) {
    client_clamp_geometry(wm, &x, &y, &w, &h);

    c->x = x;
    c->y = y;
    c->w = w;
    c->h = h;
    c->snap = SNAP_NONE;

    int ox, oy, ow, oh;
    outer_geometry(wm, c, &ox, &oy, &ow, &oh);
    XMoveResizeWindow(wm->dpy, c->frame, ox, oy, ow, oh);
    place_handles(wm, c);

    int cx, cy, cw, ch;
    content_geometry(wm, c, &cx, &cy, &cw, &ch);
    XMoveResizeWindow(wm->dpy, c->win, cx, cy, cw, ch);

    int m = wm->cfg.frame_margin;
    int pad = wm->cfg.resize_padding;
    noco_apply_rounded_shape_offset(wm->dpy, c->frame, ow, oh,
        cx - m, pad, c->w, c->h, wm->cfg.corner_radius, NOCO_CORNER_ALL);
    redraw_decorations(wm, c);
}

void client_snap(WmState *wm, Client *c, SnapState snap) {
    int wx = wm->work_x, wy = wm->work_y, ww = wm->work_w, wh = wm->work_h;
    int gap = wm->cfg.gap;
    int x, y, w, h;

    switch (snap) {
        case SNAP_LEFT:
            x = wx + gap; y = wy + gap; w = ww / 2 - gap - gap / 2; h = wh - 2 * gap;
            break;
        case SNAP_RIGHT:
            x = wx + ww / 2 + gap / 2; y = wy + gap; w = ww / 2 - gap - gap / 2; h = wh - 2 * gap;
            break;
        case SNAP_TOP:
            x = wx + gap; y = wy + gap; w = ww - 2 * gap; h = wh / 2 - gap - gap / 2;
            break;
        case SNAP_BOTTOM:
            x = wx + gap; y = wy + wh / 2 + gap / 2; w = ww - 2 * gap; h = wh / 2 - gap - gap / 2;
            break;
        case SNAP_MAXIMIZED:
            x = wx + gap; y = wy + gap; w = ww - 2 * gap; h = wh - 2 * gap;
            break;
        default:
            return;
    }

    client_move_resize(wm, c, x, y, w, h);
    c->snap = snap;
}

void client_toggle_maximize(WmState *wm, Client *c) {
    if (c->snap == SNAP_MAXIMIZED) {
        client_move_resize(wm, c, c->saved_x, c->saved_y, c->saved_w, c->saved_h);
        c->snap = SNAP_NONE;
    } else {
        c->saved_x = c->x;
        c->saved_y = c->y;
        c->saved_w = c->w;
        c->saved_h = c->h;
        client_snap(wm, c, SNAP_MAXIMIZED);
    }
}

static void set_hidden_state(WmState *wm, Client *c, int hidden) {
    if (hidden) {
        XChangeProperty(wm->dpy, c->win, wm->net_wm_state, XA_ATOM, 32,
            PropModeReplace, (unsigned char *)&wm->net_wm_state_hidden, 1);
    } else {
        XDeleteProperty(wm->dpy, c->win, wm->net_wm_state);
    }
}

void client_minimize(WmState *wm, Client *c) {
    if (c->minimized) return;
    capture_client_thumbnail(wm, c);
    c->minimized = 1;
    client_hide_frame(wm, c);
    if (wm->focused == c) wm->focused = NULL;
    set_hidden_state(wm, c, 1);
}

void client_restore(WmState *wm, Client *c) {
    if (!c->minimized) return;
    c->minimized = 0;
    client_show_frame(wm, c);
    set_hidden_state(wm, c, 0);
    client_focus(wm, c);
}

static void set_client_desktop_prop(WmState *wm, Client *c) {
    long ws = c->workspace;
    XChangeProperty(wm->dpy, c->win, wm->net_wm_desktop, XA_CARDINAL, 32,
        PropModeReplace, (unsigned char *)&ws, 1);
}

void client_set_workspace(WmState *wm, Client *c, int workspace) {
    c->workspace = workspace;
    set_client_desktop_prop(wm, c);
    if (workspace == wm->active_workspace) {
        if (!c->minimized) client_show_frame(wm, c);
    } else {
        if (!c->minimized) capture_client_thumbnail(wm, c);
        client_hide_frame(wm, c);
    }
}

void workspace_switch(WmState *wm, int workspace) {
    if (workspace < 0 || workspace >= wm->cfg.workspace_count) return;
    if (workspace == wm->active_workspace) return;

    for (Client *c = wm->clients; c; c = c->next) {
        if (c->workspace == wm->active_workspace && !c->minimized) {
            capture_client_thumbnail(wm, c);
        }
    }

    wm->active_workspace = workspace;
    wm->focused = NULL;

    for (Client *c = wm->clients; c; c = c->next) {
        if (c->workspace == workspace) {
            if (!c->minimized) client_show_frame(wm, c);
        } else {
            client_hide_frame(wm, c);
        }
    }

    set_current_desktop_property(wm);
}
