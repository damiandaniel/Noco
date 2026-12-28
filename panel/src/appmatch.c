#include <string.h>
#include "appmatch.h"

static gboolean class_is(const char *candidate,
        const char *res_name, const char *res_class) {
    if (!candidate || !*candidate) return FALSE;
    return (res_name && g_ascii_strcasecmp(candidate, res_name) == 0) ||
           (res_class && g_ascii_strcasecmp(candidate, res_class) == 0);
}

gboolean noco_app_matches_class(GDesktopAppInfo *info,
        const char *res_name, const char *res_class) {
    if (g_desktop_app_info_get_boolean(info, "Terminal")) return FALSE;

    const char *wm_class = g_desktop_app_info_get_startup_wm_class(info);
    if (wm_class && *wm_class) return class_is(wm_class, res_name, res_class);

    const char *id = g_app_info_get_id(G_APP_INFO(info));
    if (id) {
        char *stem = g_strdup(id);
        if (g_str_has_suffix(stem, ".desktop"))
            stem[strlen(stem) - strlen(".desktop")] = '\0';
        const char *dot = strrchr(stem, '.');
        gboolean match = class_is(stem, res_name, res_class) ||
            (dot && class_is(dot + 1, res_name, res_class));
        g_free(stem);
        if (match) return TRUE;
    }

    const char *program = g_app_info_get_executable(G_APP_INFO(info));
    if (!program) return FALSE;
    char *base = g_path_get_basename(program);
    gboolean match = class_is(base, res_name, res_class);
    g_free(base);
    return match;
}
