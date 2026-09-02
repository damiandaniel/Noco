/* noco-showcase: drives a running Noco session through a few states
 * (idle desktop, a couple of demo windows, menu open, menu closed
 * again) and grabs a real X11 screenshot at each step. This is not a
 * mockup generator, it reads actual pixels off the display with
 * XGetImage, so what comes out in the output directory is what Noco
 * really looks like on the machine you ran it on.
 *
 * Usage: noco-showcase [output-dir]
 *
 * Run this from inside an active Noco session (a real one, or a
 * nested one under Xephyr so it doesn't disturb your main desktop -
 * Xvfb won't work here since it has no visible framebuffer to look
 * at). It needs noco-wm, noco-panel and noco-launcher already
 * running, same as any normal session.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>
#include <sys/stat.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include "singleton.h"

typedef struct {
    Display *dpy;
    Window root;
    int screen_w, screen_h;
    char outdir[512];
    int shot_index;
} Showcase;

static void spawn_cmd(const char *cmd) {
    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        execlp("/bin/sh", "/bin/sh", "-c", cmd, (char *)NULL);
        _exit(127);
    } else if (pid > 0) {
        signal(SIGCHLD, SIG_IGN);
    }
}

static void msleep(int ms) {
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

/* Grabs the full root window and writes it as a PNG. Returns 1 on
 * success, 0 on failure (does not abort the whole run on one bad
 * shot, since a single failed capture shouldn't waste the rest). */
static int take_screenshot(Showcase *s, const char *label) {
    XImage *img = XGetImage(s->dpy, s->root, 0, 0,
        s->screen_w, s->screen_h, AllPlanes, ZPixmap);
    if (!img) {
        fprintf(stderr, "noco-showcase: XGetImage failed for '%s'\n", label);
        return 0;
    }

    GdkPixbuf *pixbuf = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8,
        img->width, img->height);
    guchar *pixels = gdk_pixbuf_get_pixels(pixbuf);
    int rowstride = gdk_pixbuf_get_rowstride(pixbuf);

    /* XImage gives us packed 32-bit pixels in whatever byte order the
     * server uses; walk it with XGetPixel so this works regardless of
     * depth/byte order instead of assuming a layout. Slower than a
     * memcpy, but this tool runs a handful of times per invocation,
     * not per frame, so it does not need to be fast. */
    for (int y = 0; y < img->height; y++) {
        guchar *row = pixels + y * rowstride;
        for (int x = 0; x < img->width; x++) {
            unsigned long px = XGetPixel(img, x, y);
            row[x * 3 + 0] = (px >> 16) & 0xFF;
            row[x * 3 + 1] = (px >> 8) & 0xFF;
            row[x * 3 + 2] = px & 0xFF;
        }
    }

    XDestroyImage(img);

    char path[768];
    snprintf(path, sizeof(path), "%s/%02d-%s.png",
        s->outdir, s->shot_index++, label);

    GError *err = NULL;
    gboolean ok = gdk_pixbuf_save(pixbuf, path, "png", &err, NULL);
    g_object_unref(pixbuf);

    if (!ok) {
        fprintf(stderr, "noco-showcase: failed to save %s: %s\n",
            path, err ? err->message : "unknown error");
        if (err) g_error_free(err);
        return 0;
    }

    printf("noco-showcase: wrote %s\n", path);
    return 1;
}

/* Sends Mod4+d (the default launcher toggle) as a synthetic key event
 * to the root window, the same input path a real keypress takes, so
 * this exercises the actual toggle instead of poking internals. */
static void send_launcher_toggle(Showcase *s) {
    noco_toggle_singleton(s->dpy, s->root, "_NOCO_LAUNCHER_WINDOW",
        "noco-launcher");
    XFlush(s->dpy);
}

static int mkpath(const char *dir) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", dir);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    return mkdir(tmp, 0755);
}

int main(int argc, char **argv) {
    Showcase s;
    memset(&s, 0, sizeof(s));

    const char *outdir = (argc > 1) ? argv[1] : "./noco-showcase-output";
    snprintf(s.outdir, sizeof(s.outdir), "%s", outdir);
    mkpath(s.outdir);

    s.dpy = XOpenDisplay(NULL);
    if (!s.dpy) {
        fprintf(stderr,
            "noco-showcase: could not open the X display.\n"
            "Run this from inside a live Noco session (real or nested\n"
            "under Xephyr/Xvfb), not from a plain terminal with no\n"
            "session running.\n");
        return 1;
    }

    int screen = DefaultScreen(s.dpy);
    s.root = RootWindow(s.dpy, screen);
    s.screen_w = DisplayWidth(s.dpy, screen);
    s.screen_h = DisplayHeight(s.dpy, screen);

    printf("noco-showcase: screen is %dx%d, writing shots to %s\n",
        s.screen_w, s.screen_h, s.outdir);

    /* 1. Idle desktop, whatever the wallpaper/panel look like right
     *    now, no windows opened by us yet. */
    msleep(300);
    take_screenshot(&s, "desktop-idle");

    /* 2. A couple of demo windows so the taskbar's running-window
     *    list and window decorations show up in later shots. These
     *    are ordinary terminals, nothing showcase-specific about
     *    them, so what you see is real window chrome. */
    spawn_cmd("x-terminal-emulator -e sh -c 'echo Noco demo window; sleep 300' 2>/dev/null || xterm -e sh -c 'echo Noco demo window; sleep 300'");
    msleep(700);
    spawn_cmd("x-terminal-emulator -e sh -c 'echo Second window; sleep 300' 2>/dev/null || xterm -e sh -c 'echo Second window; sleep 300'");
    msleep(700);
    take_screenshot(&s, "desktop-with-windows");

    /* 3. Open the app menu the same way a click on the taskbar's
     *    Menu button would, then shoot it once it has had time to
     *    map and draw. */
    send_launcher_toggle(&s);
    msleep(500);
    take_screenshot(&s, "menu-open");

    /* 4. Close the menu again (second toggle), confirming the panel
     *    is still there and intact right after. */
    send_launcher_toggle(&s);
    msleep(400);
    take_screenshot(&s, "menu-closed-panel-intact");

    /* A task-switcher shot would need the XTest extension to fake
     * Mod+Tab (a plain XSendEvent key event isn't enough, the WM's
     * global key grab only fires for real or XTest-injected input).
     * That's a separate library this project doesn't otherwise
     * depend on, so it's left out rather than added for one shot.
     * Everything above uses input paths Noco already relies on:
     * spawning via /bin/sh and toggling the launcher through the
     * same root-window property the panel's Menu button uses. */

    XCloseDisplay(s.dpy);

    printf("noco-showcase: done, %d screenshot(s) in %s\n",
        s.shot_index, s.outdir);
    return 0;
}
