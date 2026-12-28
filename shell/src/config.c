#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <glib.h>
#include <X11/X.h>
#include "config.h"

static void set_defaults(NocoConfig *cfg) {
    cfg->mod_mask = Mod4Mask;
    cfg->gap = 4;
    cfg->border_color = 0x3a3a3a;
    cfg->focus_color = 0x5e9eff;

    cfg->titlebar_height = 28;
    cfg->frame_margin = 6;
    cfg->titlebar_text_color = 0xf0f0f0;
    cfg->titlebar_button_hover_color = 0xffffff;
    cfg->small_radius = 6;
    cfg->gloss_alpha = 0.16;
    cfg->resize_padding = 6;

    cfg->panel_tint_alpha = 0.32;
    cfg->panel_blur_downscale = 16;
    cfg->launcher_tint_alpha = 0.42;

    cfg->pinned_apps[0] = '\0';

    cfg->panel_height = 42;
    cfg->corner_radius = 10;
    cfg->tint_r = 0.05;
    cfg->tint_g = 0.12;
    cfg->tint_b = 0.24;
    cfg->tint_alpha = 0.60;
    cfg->border_alpha = 0.18;
    cfg->blur_downscale = 10;
    cfg->panel_position = NOCO_PANEL_BOTTOM;

    cfg->workspace_count = 9;
    cfg->initial_max_percent = 80;

    cfg->wallpaper[0] = '\0';

    g_strlcpy(cfg->font, "Roboto Mono", sizeof(cfg->font));
    g_strlcpy(cfg->icon_theme, "AdwaitaLegacy", sizeof(cfg->icon_theme));

    g_strlcpy(cfg->launcher_cmd, "noco-launcher", sizeof(cfg->launcher_cmd));
    g_strlcpy(cfg->terminal_cmd, "x-terminal-emulator", sizeof(cfg->terminal_cmd));

    cfg->notif_width = 320;
    cfg->notif_default_timeout_ms = 5000;
    cfg->notif_margin = 12;
    cfg->notif_spacing = 8;
    g_strlcpy(cfg->notif_position, "top-right", sizeof(cfg->notif_position));

    g_strlcpy(cfg->lock_cmd, "loginctl lock-session", sizeof(cfg->lock_cmd));
    g_strlcpy(cfg->power_cmd, "systemctl poweroff", sizeof(cfg->power_cmd));
}

static unsigned int parse_mod_key(const char *s) {
    if (g_ascii_strcasecmp(s, "alt") == 0 || g_ascii_strcasecmp(s, "mod1") == 0)
        return Mod1Mask;
    return Mod4Mask;
}

/* Accepts "#rrggbb", "0xrrggbb" or plain "rrggbb". Anything else, including
 * trailing junk or values wider than 24 bits, falls back to the default. */
static unsigned long parse_color(const char *s, unsigned long fallback) {
    if (!s || !*s) return fallback;
    if (s[0] == '#') s++;
    else if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;

    char *end;
    guint64 v = g_ascii_strtoull(s, &end, 16);
    if (end == s || *end != '\0' || v > 0xFFFFFF) return fallback;
    return (unsigned long)v;
}

/* The getters below return the fallback when a key is missing or malformed,
 * and clamp numbers into a range the rest of the desktop can safely handle.
 * A typo in the config should never be able to produce a zero-sized window
 * or a division by zero. */
static int get_int(GKeyFile *kf, const char *group, const char *key,
        int fallback, int min, int max) {
    GError *err = NULL;
    int v = g_key_file_get_integer(kf, group, key, &err);
    if (err) {
        g_error_free(err);
        return fallback;
    }
    return CLAMP(v, min, max);
}

static double get_double(GKeyFile *kf, const char *group, const char *key,
        double fallback, double min, double max) {
    GError *err = NULL;
    double v = g_key_file_get_double(kf, group, key, &err);
    if (err) {
        g_error_free(err);
        return fallback;
    }
    if (isnan(v)) return fallback;
    return CLAMP(v, min, max);
}

static unsigned long get_color(GKeyFile *kf, const char *group, const char *key,
        unsigned long fallback) {
    char *s = g_key_file_get_string(kf, group, key, NULL);
    unsigned long color = parse_color(s, fallback);
    g_free(s);
    return color;
}

/* Copies a string setting into a fixed buffer. Values that do not fit are
 * rejected outright: a silently truncated command line could run something
 * other than what the user wrote. */
static void get_string(GKeyFile *kf, const char *group, const char *key,
        char *dest, size_t dest_size) {
    char *s = g_key_file_get_string(kf, group, key, NULL);
    if (!s) return;

    if (strlen(s) < dest_size) {
        g_strlcpy(dest, s, dest_size);
    } else {
        g_printerr("noco: [%s] %s is too long (limit %zu characters), keeping the default\n",
            group, key, dest_size - 1);
    }
    g_free(s);
}

static char *find_config_path(void) {
    char *path = g_build_filename(g_get_user_config_dir(), "noco", "noco.conf", NULL);
    if (g_file_test(path, G_FILE_TEST_EXISTS)) return path;
    g_free(path);

    path = g_strdup("/etc/noco/noco.conf");
    if (g_file_test(path, G_FILE_TEST_EXISTS)) return path;
    g_free(path);

    return NULL;
}

void noco_config_load(NocoConfig *cfg) {
    set_defaults(cfg);

    char *path = find_config_path();
    if (!path) return;

    GKeyFile *kf = g_key_file_new();
    GError *err = NULL;
    if (!g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, &err)) {
        g_printerr("noco: ignoring %s: %s\n", path, err->message);
        g_error_free(err);
        g_key_file_free(kf);
        g_free(path);
        return;
    }

    char *mod_key = g_key_file_get_string(kf, "general", "mod_key", NULL);
    if (mod_key) cfg->mod_mask = parse_mod_key(mod_key);
    g_free(mod_key);

    cfg->gap             = get_int(kf, "general", "gap", cfg->gap, 0, 100);
    cfg->workspace_count = get_int(kf, "general", "workspace_count", cfg->workspace_count, 1, 9);
    cfg->initial_max_percent = get_int(kf, "general", "initial_max_percent", cfg->initial_max_percent, 20, 100);

    get_string(kf, "general", "wallpaper", cfg->wallpaper, sizeof(cfg->wallpaper));

    cfg->border_color        = get_color(kf, "theme", "border_color", cfg->border_color);
    cfg->focus_color         = get_color(kf, "theme", "focus_color", cfg->focus_color);
    cfg->titlebar_text_color = get_color(kf, "theme", "titlebar_text_color", cfg->titlebar_text_color);

    cfg->titlebar_height = get_int(kf, "theme", "titlebar_height", cfg->titlebar_height, 24, 100);
    cfg->frame_margin    = get_int(kf, "theme", "frame_margin", cfg->frame_margin, 0, 40);
    cfg->small_radius    = get_int(kf, "theme", "small_radius", cfg->small_radius, 0, 32);
    cfg->resize_padding  = get_int(kf, "theme", "resize_padding", cfg->resize_padding, 0, 40);
    cfg->panel_height    = get_int(kf, "theme", "panel_height", cfg->panel_height, 16, 200);
    cfg->corner_radius   = get_int(kf, "theme", "corner_radius", cfg->corner_radius, 0, 64);

    cfg->blur_downscale       = get_int(kf, "theme", "blur_downscale", cfg->blur_downscale, 1, 64);
    cfg->panel_blur_downscale = get_int(kf, "theme", "panel_blur_downscale", cfg->panel_blur_downscale, 1, 64);

    cfg->gloss_alpha         = get_double(kf, "theme", "gloss_alpha", cfg->gloss_alpha, 0.0, 1.0);
    cfg->panel_tint_alpha    = get_double(kf, "theme", "panel_tint_alpha", cfg->panel_tint_alpha, 0.0, 1.0);
    cfg->launcher_tint_alpha = get_double(kf, "theme", "launcher_tint_alpha", cfg->launcher_tint_alpha, 0.0, 1.0);
    cfg->tint_r              = get_double(kf, "theme", "tint_r", cfg->tint_r, 0.0, 1.0);
    cfg->tint_g              = get_double(kf, "theme", "tint_g", cfg->tint_g, 0.0, 1.0);
    cfg->tint_b              = get_double(kf, "theme", "tint_b", cfg->tint_b, 0.0, 1.0);
    cfg->tint_alpha          = get_double(kf, "theme", "tint_alpha", cfg->tint_alpha, 0.0, 1.0);
    cfg->border_alpha        = get_double(kf, "theme", "border_alpha", cfg->border_alpha, 0.0, 1.0);

    get_string(kf, "theme", "font", cfg->font, sizeof(cfg->font));
    get_string(kf, "theme", "icon_theme", cfg->icon_theme, sizeof(cfg->icon_theme));

    char *position = g_key_file_get_string(kf, "panel", "position", NULL);
    if (position) {
        cfg->panel_position = (g_ascii_strcasecmp(position, "bottom") == 0)
            ? NOCO_PANEL_BOTTOM : NOCO_PANEL_TOP;
    }
    g_free(position);

    get_string(kf, "bindings", "launcher_cmd", cfg->launcher_cmd, sizeof(cfg->launcher_cmd));
    get_string(kf, "bindings", "terminal_cmd", cfg->terminal_cmd, sizeof(cfg->terminal_cmd));
    get_string(kf, "bindings", "lock_cmd", cfg->lock_cmd, sizeof(cfg->lock_cmd));
    get_string(kf, "bindings", "power_cmd", cfg->power_cmd, sizeof(cfg->power_cmd));

    cfg->notif_width              = get_int(kf, "notifications", "width", cfg->notif_width, 120, 1000);
    cfg->notif_default_timeout_ms = get_int(kf, "notifications", "default_timeout_ms", cfg->notif_default_timeout_ms, 0, 600000);
    cfg->notif_margin             = get_int(kf, "notifications", "margin", cfg->notif_margin, 0, 200);
    cfg->notif_spacing            = get_int(kf, "notifications", "spacing", cfg->notif_spacing, 0, 100);
    get_string(kf, "notifications", "position", cfg->notif_position, sizeof(cfg->notif_position));

    get_string(kf, "taskbar", "pinned_apps", cfg->pinned_apps, sizeof(cfg->pinned_apps));

    g_key_file_free(kf);
    g_free(path);
}

void noco_config_set_pinned_apps(const char *pinned_apps) {
    char *dir = g_build_filename(g_get_user_config_dir(), "noco", NULL);
    g_mkdir_with_parents(dir, 0755);
    char *path = g_build_filename(dir, "noco.conf", NULL);
    g_free(dir);

    GKeyFile *kf = g_key_file_new();
    GError *err = NULL;

    /* Comments are kept so that pinning an app does not wipe the user's
     * notes. A file that exists but cannot be parsed is left alone: saving
     * over it would replace the whole config with a single section. */
    if (!g_key_file_load_from_file(kf, path, G_KEY_FILE_KEEP_COMMENTS, &err)) {
        if (!g_error_matches(err, G_FILE_ERROR, G_FILE_ERROR_NOENT)) {
            g_printerr("noco: not saving pinned apps, cannot read %s: %s\n",
                path, err->message);
            g_error_free(err);
            g_key_file_free(kf);
            g_free(path);
            return;
        }
        g_error_free(err);
        err = NULL;
    }

    g_key_file_set_string(kf, "taskbar", "pinned_apps", pinned_apps);
    if (!g_key_file_save_to_file(kf, path, &err)) {
        g_printerr("noco: could not save %s: %s\n", path, err->message);
        g_error_free(err);
    }

    g_key_file_free(kf);
    g_free(path);
}

int noco_config_is_pinned(const NocoConfig *cfg, const char *app_id) {
    if (!app_id) return 0;
    char **parts = g_strsplit(cfg->pinned_apps, ";", -1);
    int found = g_strv_contains((const char *const *)parts, app_id);
    g_strfreev(parts);
    return found;
}

void noco_config_toggle_pinned(NocoConfig *cfg, const char *app_id) {
    if (!app_id) return;
    GString *out = g_string_new(NULL);
    int removed = 0;

    char **parts = g_strsplit(cfg->pinned_apps, ";", -1);
    for (int i = 0; parts[i]; i++) {
        if (!*parts[i]) continue;
        if (!strcmp(parts[i], app_id)) { removed = 1; continue; }
        if (out->len > 0) g_string_append_c(out, ';');
        g_string_append(out, parts[i]);
    }
    g_strfreev(parts);
    if (!removed) {
        if (out->len > 0) g_string_append_c(out, ';');
        g_string_append(out, app_id);
    }

    /* Refuse to store a list that no longer fits. Truncating it would cut
     * the last app id in half and pin something that does not exist. */
    if (out->len >= sizeof(cfg->pinned_apps)) {
        g_printerr("noco: too many pinned apps, not pinning %s\n", app_id);
    } else {
        g_strlcpy(cfg->pinned_apps, out->str, sizeof(cfg->pinned_apps));
        noco_config_set_pinned_apps(cfg->pinned_apps);
    }
    g_string_free(out, TRUE);
}
