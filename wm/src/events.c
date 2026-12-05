#include <stdio.h>
#include <string.h>
#include <X11/keysym.h>
#include <X11/cursorfont.h>
#include <X11/XKBlib.h>
#include <X11/Xatom.h>
#include "wm.h"
#include "singleton.h"
#include "spawn.h"
#include "xprop.h"

void handle_map_request(WmState *wm, XMapRequestEvent *ev) {
    if (client_find(wm, ev->window)) return;

    int is_dock = 0, is_utility = 0, is_notification = 0;
    Atom utility = XInternAtom(wm->dpy, "_NET_WM_WINDOW_TYPE_UTILITY", False);
    Atom notification = XInternAtom(wm->dpy, "_NET_WM_WINDOW_TYPE_NOTIFICATION", False);

    unsigned long n;
    unsigned long *types = noco_get_property32(wm->dpy, ev->window,
        wm->net_wm_window_type, XA_ATOM, 16, &n);
    if (types) {
        for (unsigned long i = 0; i < n; i++) {
            if (types[i] == wm->net_wm_window_type_dock) is_dock = 1;
            if (types[i] == utility) is_utility = 1;
            if (types[i] == notification) is_notification = 1;
        }
        XFree(types);
    }

    /* Docks, utility windows and notifications are shown as they are,
     * without a frame. */
    if (is_dock || is_utility || is_notification) {
        XMapWindow(wm->dpy, ev->window);
        if (is_dock) update_work_area(wm);
        if (is_utility) {
            XSetInputFocus(wm->dpy, ev->window, RevertToPointerRoot, CurrentTime);
        }
        return;
    }

    Client *c = client_create(wm, ev->window, 1);
    if (c) {
        client_focus(wm, c);
        update_net_client_list(wm);
    }
}

void handle_configure_request(WmState *wm, XConfigureRequestEvent *ev) {
    Client *c = client_find(wm, ev->window);
    XWindowChanges wc;
    wc.x = ev->x;
    wc.y = ev->y;
    wc.width = ev->width;
    wc.height = ev->height;
    wc.border_width = ev->border_width;
    wc.sibling = ev->above;
    wc.stack_mode = ev->detail;

    if (!c) {
        XConfigureWindow(wm->dpy, ev->window, ev->value_mask, &wc);
        return;
    }

    if (ev->value_mask & (CWWidth | CWHeight)) {
        int content_w = (ev->value_mask & CWWidth) ? ev->width : c->w - 2 * wm->cfg.frame_margin;
        int content_h = (ev->value_mask & CWHeight) ? ev->height
            : c->h - wm->cfg.titlebar_height - wm->cfg.frame_margin;
        int frame_w = content_w + 2 * wm->cfg.frame_margin;
        int frame_h = content_h + wm->cfg.titlebar_height + wm->cfg.frame_margin;
        client_move_resize(wm, c, c->x, c->y, frame_w, frame_h);
    }
}

void handle_unmap_notify(WmState *wm, XUnmapEvent *ev) {
    Client *c = client_find(wm, ev->window);
    if (c && !c->minimized) {
        client_destroy(wm, c);
        update_net_client_list(wm);
    }
    update_work_area(wm);
}

void handle_destroy_notify(WmState *wm, XDestroyWindowEvent *ev) {
    Client *c = client_find(wm, ev->window);
    if (c) {
        client_destroy(wm, c);
        update_net_client_list(wm);
    }
    update_work_area(wm);
}

void handle_property_notify(WmState *wm, XPropertyEvent *ev) {
    if (ev->window == wm->root) {
        if (ev->atom == wm->net_wm_strut || ev->atom == wm->net_wm_strut_partial) {
            update_work_area(wm);
        } else {
            Atom rootpmap = XInternAtom(wm->dpy, "_XROOTPMAP_ID", False);
            if (ev->atom == rootpmap) {
                wallpaper_cache_refresh(&wm->wc);
                for (Client *c = wm->clients; c; c = c->next) redraw_decorations(wm, c);
            }
        }
        return;
    }

    Client *c = client_find(wm, ev->window);
    if (!c) return;

    Atom wm_name = XInternAtom(wm->dpy, "WM_NAME", False);
    Atom net_wm_name = XInternAtom(wm->dpy, "_NET_WM_NAME", False);
    if (ev->atom == wm_name || ev->atom == net_wm_name) {
        redraw_decorations(wm, c);
    }
}

void handle_client_message(WmState *wm, XClientMessageEvent *ev) {
    if (ev->message_type == wm->net_current_desktop) {
        workspace_switch(wm, (int)ev->data.l[0]);
        return;
    }

    if (ev->message_type == wm->net_active_window) {
        Client *c = client_find(wm, ev->window);
        if (!c) return;
        if (c->workspace != wm->active_workspace) workspace_switch(wm, c->workspace);
        if (c->minimized) client_restore(wm, c);
        else client_focus(wm, c);
        return;
    }

    if (ev->message_type == wm->net_wm_state) {
        Client *c = client_find(wm, ev->window);
        if (!c) return;
        Atom prop = (Atom)ev->data.l[1];
        if (prop != wm->net_wm_state_hidden) return;

        long action = ev->data.l[0];
        if (action == 1) {
            client_minimize(wm, c);
        } else if (action == 0) {
            client_restore(wm, c);
        } else {
            if (c->minimized) client_restore(wm, c);
            else client_minimize(wm, c);
        }
    }
}

void handle_enter_notify(WmState *wm, XCrossingEvent *ev) {
    (void)wm;
    (void)ev;
}

void handle_leave_notify(WmState *wm, XCrossingEvent *ev) {
    Client *c = client_find_by_frame(wm, ev->window);
    if (c && c->hovered_button != HIT_NONE) {
        c->hovered_button = HIT_NONE;
        redraw_decorations(wm, c);
    }
}

/* Picks the cursor that matches the edges being grabbed. */
static Cursor cursor_for_edges(WmState *wm, int edges) {
    switch (edges) {
        case EDGE_N:            return wm->cursor_resize_n;
        case EDGE_S:            return wm->cursor_resize_s;
        case EDGE_W:            return wm->cursor_resize_w;
        case EDGE_E:            return wm->cursor_resize_e;
        case EDGE_N | EDGE_W:   return wm->cursor_resize_nw;
        case EDGE_N | EDGE_E:   return wm->cursor_resize_ne;
        case EDGE_S | EDGE_W:   return wm->cursor_resize_sw;
        case EDGE_S | EDGE_E:   return wm->cursor_resize_se;
        default:                return wm->cursor_default;
    }
}

/* Starts a move or resize. The pointer is grabbed on the root window, so
 * every motion and the final button release reach us no matter where the
 * pointer goes or what happens to the window being dragged. If the grab is
 * refused (another program holds the pointer), no drag starts at all rather
 * than leaving an outline on screen that nothing will ever remove. */
static void begin_drag(WmState *wm, Client *c, int mode, int edges,
        int root_x, int root_y, Cursor cursor) {
    if (wm->drag_active) return;

    if (XGrabPointer(wm->dpy, wm->root, False,
            ButtonReleaseMask | PointerMotionMask,
            GrabModeAsync, GrabModeAsync, None, cursor, CurrentTime) != GrabSuccess) {
        return;
    }

    wm->drag_active = 1;
    wm->drag_mode = mode;
    wm->drag_edges = edges;
    wm->drag_client = c;
    wm->drag_start_x = root_x;
    wm->drag_start_y = root_y;
    wm->drag_orig_x = c->x;
    wm->drag_orig_y = c->y;
    wm->drag_orig_w = c->w;
    wm->drag_orig_h = c->h;
    outline_begin(wm, c->x, c->y, c->w, c->h);
}

/* Moves the outline to where the window would end up. The geometry goes
 * through the same clamping as the final move, so what you see during the
 * drag is exactly what you get on release. */
static void update_drag(WmState *wm, int root_x, int root_y) {
    int dx = root_x - wm->drag_start_x;
    int dy = root_y - wm->drag_start_y;
    int x = wm->drag_orig_x, y = wm->drag_orig_y;
    int w = wm->drag_orig_w, h = wm->drag_orig_h;
    int edges = wm->drag_edges;

    if (wm->drag_mode == DRAG_MOVE) {
        x += dx;
        y += dy;
    } else {
        int min_w, min_h;
        client_min_size(wm, &min_w, &min_h);

        if (edges & EDGE_E) w = wm->drag_orig_w + dx;
        if (edges & EDGE_S) h = wm->drag_orig_h + dy;
        if (edges & EDGE_W) w = wm->drag_orig_w - dx;
        if (edges & EDGE_N) h = wm->drag_orig_h - dy;
        if (w < min_w) w = min_w;
        if (h < min_h) h = min_h;

        /* Keep the opposite edge fixed, so the window stops at its minimum
         * size instead of sliding away from the pointer. */
        if (edges & EDGE_W) x = wm->drag_orig_x + wm->drag_orig_w - w;
        if (edges & EDGE_N) y = wm->drag_orig_y + wm->drag_orig_h - h;
    }

    client_clamp_geometry(wm, &x, &y, &w, &h);
    outline_update(wm, x, y, w, h);
}

static void end_drag(WmState *wm) {
    if (!wm->drag_active) return;

    Client *c = wm->drag_client;
    int x = wm->outline_x, y = wm->outline_y, w = wm->outline_w, h = wm->outline_h;

    outline_end(wm);
    XUngrabPointer(wm->dpy, CurrentTime);
    wm->drag_active = 0;
    wm->drag_mode = DRAG_NONE;
    wm->drag_edges = EDGE_NONE;
    wm->drag_client = NULL;

    if (c) client_move_resize(wm, c, x, y, w, h);
}

/* Finds the client a frame or resize handle event belongs to, and converts
 * the pointer position to frame-relative coordinates. Handles are separate
 * windows, so for them the position is derived from the root coordinates. */
static Client *client_for_frame_event(WmState *wm, Window win, int x, int y,
        int x_root, int y_root, int *lx, int *ly) {
    Client *c = client_find_by_frame(wm, win);
    *lx = x;
    *ly = y;
    if (c) return c;

    c = client_find_by_handle(wm, win);
    if (c) {
        *lx = x_root - (c->x - wm->cfg.resize_padding);
        *ly = y_root - (c->y - wm->cfg.resize_padding);
    }
    return c;
}

void handle_button_press(WmState *wm, XButtonEvent *ev) {
    int lx, ly;
    Client *c = client_for_frame_event(wm, ev->window, ev->x, ev->y,
        ev->x_root, ev->y_root, &lx, &ly);
    if (c) {
        client_focus(wm, c);

        int edges;
        int hit = hit_test_frame(wm, c, lx, ly, &edges);

        if (hit == HIT_CLOSE) {
            client_close(wm, c);
        } else if (hit == HIT_MINIMIZE) {
            client_minimize(wm, c);
        } else if (hit == HIT_MAXIMIZE) {
            client_toggle_maximize(wm, c);
        } else if (hit == HIT_TITLEBAR) {
            if (wm->last_titlebar_click_client == c &&
                    ev->time - wm->last_titlebar_click_time < 400) {
                client_toggle_maximize(wm, c);
                wm->last_titlebar_click_client = NULL;
                return;
            }
            wm->last_titlebar_click_client = c;
            wm->last_titlebar_click_time = ev->time;
            begin_drag(wm, c, DRAG_MOVE, EDGE_NONE, ev->x_root, ev->y_root, wm->cursor_move);
        } else if (hit == HIT_RESIZE) {
            begin_drag(wm, c, DRAG_RESIZE, edges, ev->x_root, ev->y_root,
                cursor_for_edges(wm, edges));
        }
        return;
    }

    /* A click inside a client window. Left clicks on clients are grabbed in
     * synchronous mode (see grab_buttons), which freezes the pointer until
     * we say what to do with the click. */
    c = client_find(wm, ev->window);
    if (!c) return;

    client_focus(wm, c);

    int with_mod = (ev->state & wm->cfg.mod_mask) != 0;
    if (with_mod) {
        XAllowEvents(wm->dpy, AsyncPointer, ev->time);
        int resize = (ev->button == Button3);
        begin_drag(wm, c, resize ? DRAG_RESIZE : DRAG_MOVE, EDGE_E | EDGE_S,
            ev->x_root, ev->y_root, resize ? wm->cursor_resize : wm->cursor_move);
    } else {
        /* Plain click: focus and raise were all we wanted, so hand the
         * click on to the application as if it had never been intercepted. */
        XAllowEvents(wm->dpy, ReplayPointer, ev->time);
    }
}

void handle_button_release(WmState *wm, XButtonEvent *ev) {
    (void)ev;
    end_drag(wm);
}

void handle_motion_notify(WmState *wm, XMotionEvent *ev) {
    if (wm->drag_active) {
        /* If the release was somehow missed, stop as soon as we see motion
         * with no button held. */
        if (!(ev->state & (Button1Mask | Button3Mask))) {
            end_drag(wm);
            return;
        }
        update_drag(wm, ev->x_root, ev->y_root);
        return;
    }

    int lx, ly;
    Client *c = client_for_frame_event(wm, ev->window, ev->x, ev->y,
        ev->x_root, ev->y_root, &lx, &ly);
    if (!c) return;

    int edges;
    int hit = hit_test_frame(wm, c, lx, ly, &edges);
    int hoverable = (hit == HIT_CLOSE || hit == HIT_MAXIMIZE || hit == HIT_MINIMIZE)
        ? hit : HIT_NONE;
    if (hoverable != c->hovered_button) {
        c->hovered_button = hoverable;
        redraw_decorations(wm, c);
    }

    if (edges != c->hovered_edges || ev->window != c->hovered_win) {
        c->hovered_edges = edges;
        c->hovered_win = ev->window;
        XDefineCursor(wm->dpy, ev->window, cursor_for_edges(wm, edges));
    }
}

void handle_key_press(WmState *wm, XKeyEvent *ev) {
    KeySym key = XkbKeycodeToKeysym(wm->dpy, ev->keycode, 0, 0);

    unsigned int ws_switch_mask = ControlMask | Mod1Mask;
    if ((ev->state & ws_switch_mask) == ws_switch_mask) {
        if (key == XK_Right || key == XK_Down) {
            workspace_switch(wm, wm->active_workspace + 1);
            return;
        }
        if (key == XK_Left || key == XK_Up) {
            workspace_switch(wm, wm->active_workspace - 1);
            return;
        }
    }

    if (!(ev->state & wm->cfg.mod_mask)) return;

    if (key >= XK_1 && key <= XK_9) {
        int ws = key - XK_1;
        if (ws >= wm->cfg.workspace_count) return;
        if (ev->state & ShiftMask) {
            if (wm->focused) client_set_workspace(wm, wm->focused, ws);
        } else {
            workspace_switch(wm, ws);
        }
        return;
    }

    switch (key) {
        case XK_q:
            if (wm->focused) client_close(wm, wm->focused);
            break;
        case XK_Tab: {
            switcher_begin(wm, !(ev->state & ShiftMask));
            break;
        }
        case XK_f:
            if (wm->focused) client_toggle_maximize(wm, wm->focused);
            break;
        case XK_m:
            if (wm->focused) client_minimize(wm, wm->focused);
            break;
        case XK_Left:
            if (wm->focused) client_snap(wm, wm->focused, SNAP_LEFT);
            break;
        case XK_Right:
            if (wm->focused) client_snap(wm, wm->focused, SNAP_RIGHT);
            break;
        case XK_Up:
            if (wm->focused) client_snap(wm, wm->focused, SNAP_TOP);
            break;
        case XK_Down:
            if (wm->focused) client_snap(wm, wm->focused, SNAP_BOTTOM);
            break;
        case XK_d:
            noco_toggle_singleton(wm->dpy, wm->root, "_NOCO_LAUNCHER_WINDOW", wm->cfg.launcher_cmd);
            break;
        case XK_Return:
            noco_spawn(wm->cfg.terminal_cmd);
            break;
        default:
            break;
    }
}

void grab_keys(WmState *wm) {
    XUngrabKey(wm->dpy, AnyKey, AnyModifier, wm->root);

    KeySym keys[] = {
        XK_1, XK_2, XK_3, XK_4, XK_5, XK_6, XK_7, XK_8, XK_9,
        XK_q, XK_Tab, XK_f, XK_m, XK_Left, XK_Right, XK_Up, XK_Down,
        XK_d, XK_Return
    };
    unsigned int mods[] = {0, ShiftMask, LockMask, ShiftMask | LockMask};

    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        KeyCode kc = XKeysymToKeycode(wm->dpy, keys[i]);
        for (size_t m = 0; m < sizeof(mods) / sizeof(mods[0]); m++) {
            XGrabKey(wm->dpy, kc, wm->cfg.mod_mask | mods[m], wm->root,
                True, GrabModeAsync, GrabModeAsync);
        }
    }

    KeySym ws_keys[] = { XK_Left, XK_Right, XK_Up, XK_Down };
    unsigned int ws_mods[] = {
        ControlMask | Mod1Mask,
        ControlMask | Mod1Mask | LockMask
    };
    for (size_t i = 0; i < sizeof(ws_keys) / sizeof(ws_keys[0]); i++) {
        KeyCode kc = XKeysymToKeycode(wm->dpy, ws_keys[i]);
        for (size_t m = 0; m < sizeof(ws_mods) / sizeof(ws_mods[0]); m++) {
            XGrabKey(wm->dpy, kc, ws_mods[m], wm->root,
                True, GrabModeAsync, GrabModeAsync);
        }
    }
}

/* Left clicks on a client are intercepted so a click anywhere in a window
 * focuses and raises it. The grab is synchronous: the click is held back
 * until the window manager has acted on it, then replayed to the
 * application. Right clicks are only grabbed together with the modifier
 * key, for modifier + right drag resizing. */
void grab_buttons(WmState *wm, Window win) {
    XGrabButton(wm->dpy, Button1, AnyModifier, win, True,
        ButtonPressMask, GrabModeSync, GrabModeAsync, None, None);

    unsigned int mods[] = {0, ShiftMask, LockMask, ShiftMask | LockMask};
    for (size_t m = 0; m < sizeof(mods) / sizeof(mods[0]); m++) {
        XGrabButton(wm->dpy, Button3, wm->cfg.mod_mask | mods[m], win, True,
            ButtonPressMask, GrabModeAsync, GrabModeAsync, None, None);
    }
}
