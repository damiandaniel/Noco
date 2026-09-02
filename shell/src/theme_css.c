#include <stdio.h>
#include <stdlib.h>
#include <glib.h>
#include "theme_css.h"

static void rgb_from_ulong(unsigned long v, int *r, int *g, int *b) {
    *r = (v >> 16) & 0xFF;
    *g = (v >> 8) & 0xFF;
    *b = v & 0xFF;
}

char *noco_generate_base_css(const NocoConfig *cfg) {
    int ar, ag, ab;
    rgb_from_ulong(cfg->focus_color, &ar, &ag, &ab);
    int tr, tg, tb;
    rgb_from_ulong(cfg->titlebar_text_color, &tr, &tg, &tb);
    int radius = cfg->small_radius;

    return g_strdup_printf(
        "* {"
        "  font-family: 'Inter', 'Segoe UI', 'Noto Sans', sans-serif;"
        "}"
        "window, .background {"
        "  background: transparent;"
        "}"
        ".noco-text-primary {"
        "  color: rgba(%d,%d,%d,0.95);"
        "  font-size: 13px;"
        "}"
        ".noco-text-secondary {"
        "  color: rgba(%d,%d,%d,0.60);"
        "  font-size: 12px;"
        "}"
        ".noco-heading {"
        "  color: rgba(%d,%d,%d,0.95);"
        "  font-weight: 700;"
        "  font-size: 12px;"
        "  letter-spacing: 0.3px;"
        "}"
        "entry {"
        "  background: rgba(255,255,255,0.09);"
        "  border: none;"
        "  border-radius: %dpx;"
        "  color: rgba(%d,%d,%d,0.95);"
        "  padding: 7px 12px;"
        "  font-size: 13px;"
        "  transition: background 150ms ease;"
        "}"
        "entry:focus { background: rgba(255,255,255,0.14); }"
        "button {"
        "  background: rgba(255,255,255,0.08);"
        "  color: rgba(%d,%d,%d,0.88);"
        "  border: none;"
        "  border-radius: %dpx;"
        "  padding: 6px 14px;"
        "  font-size: 12px;"
        "  min-height: 18px;"
        "  transition: background 120ms ease;"
        "}"
        "button:hover { background: rgba(255,255,255,0.16); }"
        "button:active { background: rgba(255,255,255,0.22); }"
        "button.noco-accent {"
        "  background: rgba(%d,%d,%d,0.88);"
        "  color: white;"
        "  font-weight: 600;"
        "}"
        "button.noco-accent:hover { background: rgba(%d,%d,%d,0.98); }"
        "button.noco-danger:hover { background: rgba(214,64,64,0.85); color: white; }"
        "list, list.view, .view {"
        "  background: transparent;"
        "  color: rgba(%d,%d,%d,0.9);"
        "}"
        "row {"
        "  background: transparent;"
        "  border-radius: %dpx;"
        "  transition: background 120ms ease;"
        "}"
        "row:hover { background: rgba(255,255,255,0.08); }"
        "row:selected, row.noco-active, button.noco-active {"
        "  background: rgba(%d,%d,%d,0.30);"
        "  color: white;"
        "}"
        "scrolledwindow, viewport { background: transparent; }"
        "spinbutton, combobox button, colorbutton {"
        "  background: rgba(255,255,255,0.08);"
        "  color: rgba(%d,%d,%d,0.9);"
        "  border: none;"
        "  border-radius: %dpx;"
        "}",
        tr, tg, tb,
        tr, tg, tb,
        tr, tg, tb,
        radius, tr, tg, tb,
        tr, tg, tb, radius,
        ar, ag, ab,
        ar, ag, ab,
        tr, tg, tb,
        radius,
        ar, ag, ab,
        tr, tg, tb, radius
    );
}
