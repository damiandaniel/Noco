#include <string.h>
#include <glib.h>
#include <X11/Xatom.h>
#include "wintitle.h"

/* Copies a UTF-8 string into buf, replacing invalid sequences and cutting on
 * a character boundary. Window titles come from other programs, and a title
 * that is cut in the middle of a character would make cairo refuse to draw
 * the rest of the title bar. */
static void copy_title(char *buf, size_t buflen, const char *text, gssize len) {
    char *valid = g_utf8_make_valid(text, len);
    size_t n = strlen(valid);

    if (n >= buflen) {
        n = buflen - 1;
        while (n > 0 && ((unsigned char)valid[n] & 0xC0) == 0x80) n--;
    }

    memcpy(buf, valid, n);
    buf[n] = '\0';
    g_free(valid);
}

void noco_get_window_title(Display *dpy, Window win, char *buf, size_t buflen) {
    if (buflen == 0) return;

    Atom net_wm_name = XInternAtom(dpy, "_NET_WM_NAME", False);
    Atom utf8_string = XInternAtom(dpy, "UTF8_STRING", False);

    Atom actual_type;
    int actual_format;
    unsigned long nitems, bytes_after;
    unsigned char *data = NULL;

    if (XGetWindowProperty(dpy, win, net_wm_name, 0, 256, False, utf8_string,
            &actual_type, &actual_format, &nitems, &bytes_after,
            &data) == Success && data) {
        if (actual_type == utf8_string && actual_format == 8 && nitems > 0) {
            copy_title(buf, buflen, (const char *)data, (gssize)nitems);
            XFree(data);
            return;
        }
        XFree(data);
    }

    /* Legacy WM_NAME is Latin-1 by convention (ICCCM), so convert it. */
    char *name = NULL;
    if (XFetchName(dpy, win, &name) && name) {
        char *utf8 = g_convert(name, -1, "UTF-8", "ISO-8859-1", NULL, NULL, NULL);
        XFree(name);
        if (utf8) {
            copy_title(buf, buflen, utf8, -1);
            g_free(utf8);
            return;
        }
    }

    g_strlcpy(buf, "Untitled", buflen);
}
