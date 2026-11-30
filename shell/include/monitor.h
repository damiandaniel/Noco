#ifndef NOCO_MONITOR_H
#define NOCO_MONITOR_H

#include <gdk/gdk.h>

/* Fills geom with the primary monitor's rectangle.
 *
 * Some X setups report no primary output at all, in which case the first
 * monitor is used. If GDK knows of no monitors either, a conservative
 * default keeps the caller from dereferencing a null monitor. */
static inline void noco_primary_monitor_geometry(GdkRectangle *geom) {
    GdkDisplay *display = gdk_display_get_default();
    GdkMonitor *monitor = gdk_display_get_primary_monitor(display);

    if (!monitor && gdk_display_get_n_monitors(display) > 0) {
        monitor = gdk_display_get_monitor(display, 0);
    }

    if (monitor) {
        gdk_monitor_get_geometry(monitor, geom);
    } else {
        geom->x = 0;
        geom->y = 0;
        geom->width = 1024;
        geom->height = 768;
    }
}

#endif
