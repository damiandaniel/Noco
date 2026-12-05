/* A minimal X client for the window manager tests.
 *
 *   test-client [-b] [-n] [-s WxH] [-c FILE] X Y SECONDS
 *
 * Opens a window at X,Y, prints its id, and stays alive for SECONDS. The
 * window is 200x150 unless -s gives a size. It asks for its position with a
 * size hint, as programs that want a specific place do; -n leaves the hint
 * out, so the window manager chooses. With -b it sets a _NET_WM_WINDOW_TYPE property whose format does not match
 * its type, the way a buggy or hostile program might. With -c every click on
 * the window rewrites FILE with the number of clicks so far. */
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

int main(int argc, char **argv) {
    int bad_type = 0, ask_position = 1;
    int width = 200, height = 150;
    const char *click_file = NULL;
    int opt;

    while ((opt = getopt(argc, argv, "bnc:s:")) != -1) {
        if (opt == 'b') bad_type = 1;
        else if (opt == 'n') ask_position = 0;
        else if (opt == 'c') click_file = optarg;
        else if (opt == 's') {
            if (sscanf(optarg, "%dx%d", &width, &height) != 2) return 2;
        } else return 2;
    }
    if (argc - optind != 3) return 2;

    int x = atoi(argv[optind]);
    int y = atoi(argv[optind + 1]);
    int seconds = atoi(argv[optind + 2]);

    Display *dpy = XOpenDisplay(NULL);
    if (!dpy) return 1;

    Window win = XCreateSimpleWindow(dpy, DefaultRootWindow(dpy), x, y, width, height,
        0, 0, 0x336699);
    XSelectInput(dpy, win, ButtonPressMask);

    if (ask_position) {
        XSizeHints hints;
        memset(&hints, 0, sizeof(hints));
        hints.flags = USPosition;
        hints.x = x;
        hints.y = y;
        XSetWMNormalHints(dpy, win, &hints);
    }

    if (bad_type) {
        unsigned char bytes[64];
        memset(bytes, 0x41, sizeof(bytes));
        XChangeProperty(dpy, win, XInternAtom(dpy, "_NET_WM_WINDOW_TYPE", False),
            XA_ATOM, 8, PropModeReplace, bytes, sizeof(bytes));
    }

    XMapWindow(dpy, win);
    XSync(dpy, False);
    printf("%lu\n", win);
    fflush(stdout);

    int clicks = 0;
    time_t end = time(NULL) + seconds;
    while (time(NULL) < end) {
        while (XPending(dpy)) {
            XEvent ev;
            XNextEvent(dpy, &ev);
            if (ev.type == ButtonPress && click_file) {
                FILE *f = fopen(click_file, "w");
                if (f) {
                    fprintf(f, "%d\n", ++clicks);
                    fclose(f);
                }
            }
        }
        usleep(20000);
    }
    return 0;
}
