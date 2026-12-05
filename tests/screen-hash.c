/* Prints a checksum of a rectangle of the screen, so the tests can tell
 * whether anything on screen changed.
 *
 *   screen-hash X Y WIDTH HEIGHT */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc != 5) return 2;

    Display *dpy = XOpenDisplay(NULL);
    if (!dpy) return 1;

    XImage *image = XGetImage(dpy, DefaultRootWindow(dpy), atoi(argv[1]), atoi(argv[2]),
        (unsigned)atoi(argv[3]), (unsigned)atoi(argv[4]), AllPlanes, ZPixmap);
    if (!image) return 1;

    uint64_t hash = 14695981039346656037ULL;
    for (int y = 0; y < image->height; y++) {
        for (int x = 0; x < image->width; x++) {
            hash = (hash ^ (uint64_t)XGetPixel(image, x, y)) * 1099511628211ULL;
        }
    }
    printf("%016llx\n", (unsigned long long)hash);
    return 0;
}
