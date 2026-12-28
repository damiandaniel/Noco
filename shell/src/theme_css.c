#include <stdio.h>
#include <stdlib.h>
#include <gtk/gtk.h>
#include "theme_css.h"

static void rgb_from_ulong(unsigned long v, int *r, int *g, int *b) {
    *r = (v >> 16) & 0xFF;
    *g = (v >> 8) & 0xFF;
    *b = v & 0xFF;
}

static gboolean icon_theme_installed(const char *name) {
    const char *const *dirs = g_get_system_data_dirs();
    char *path = g_build_filename(g_get_home_dir(), ".icons", name, "index.theme", NULL);
    gboolean found = g_file_test(path, G_FILE_TEST_EXISTS);
    g_free(path);

    path = g_build_filename(g_get_user_data_dir(), "icons", name, "index.theme", NULL);
    found = found || g_file_test(path, G_FILE_TEST_EXISTS);
    g_free(path);

    for (int i = 0; !found && dirs[i]; i++) {
        path = g_build_filename(dirs[i], "icons", name, "index.theme", NULL);
        found = g_file_test(path, G_FILE_TEST_EXISTS);
        g_free(path);
    }
    return found;
}

void noco_apply_icon_theme(const NocoConfig *cfg) {
    if (!cfg->icon_theme[0] || !icon_theme_installed(cfg->icon_theme)) return;
    g_object_set(gtk_settings_get_default(),
        "gtk-icon-theme-name", cfg->icon_theme, NULL);
}

char *noco_generate_base_css(const NocoConfig *cfg) {
    int ar, ag, ab;
    rgb_from_ulong(cfg->focus_color, &ar, &ag, &ab);
    int tr, tg, tb;
    rgb_from_ulong(cfg->titlebar_text_color, &tr, &tg, &tb);
    int radius = cfg->small_radius;

    /* The name goes inside a quoted CSS string. */
    char font[sizeof(cfg->font)];
    g_strlcpy(font, cfg->font, sizeof(font));
    g_strdelimit(font, "'\"\\\n\r", ' ');

    return g_strdup_printf(
        "* {"
        "  font-family: '%s', monospace, sans-serif;"
        "}"
        "window, .background {"
        "  background: transparent;"
        "}"
        /* Popup menus have no wallpaper drawn behind them. */
        "menu {"
        "  background: #1c2333;"
        "  border: 1px solid rgba(255,255,255,0.18);"
        "  padding: 4px;"
        "}"
        "menuitem { color: #f0f0f0; padding: 6px 12px; }"
        "menuitem:hover { background: rgba(255,255,255,0.14); }"
        "menuitem:disabled { color: rgba(255,255,255,0.4); }"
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
        font,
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
