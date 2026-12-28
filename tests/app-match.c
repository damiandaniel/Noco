/* Tests for the matching of windows to pinned applications. */
#include <stdio.h>
#include "appmatch.h"

static int failures = 0;

static void check(const char *what, const char *entry,
        const char *res_name, const char *res_class, gboolean expected) {
    GKeyFile *kf = g_key_file_new();
    char *data = g_strconcat("[Desktop Entry]\nType=Application\nName=Test\n", entry, NULL);
    GDesktopAppInfo *info = NULL;
    if (g_key_file_load_from_data(kf, data, (gsize)-1, G_KEY_FILE_NONE, NULL))
        info = g_desktop_app_info_new_from_keyfile(kf);

    gboolean ok = info && noco_app_matches_class(info, res_name, res_class) == expected;
    printf("%s %s\n", ok ? "ok     " : "FAILED ", what);
    if (!ok) failures++;

    if (info) g_object_unref(info);
    g_key_file_free(kf);
    g_free(data);
}

int main(void) {
    check("program name", "Exec=true %U\n", "true", "True", TRUE);
    check("other program", "Exec=true\n", "xterm", "XTerm", FALSE);
    check("StartupWMClass", "Exec=true\nStartupWMClass=crx_abc\n",
        "crx_abc", "Google-chrome", TRUE);
    check("StartupWMClass excludes the program name",
        "Exec=true\nStartupWMClass=crx_abc\n", "true", "True", FALSE);
    check("terminal application", "Exec=true\nTerminal=true\n", "true", "True", FALSE);
    check("window without a class", "Exec=true\n", NULL, NULL, FALSE);
    return failures;
}
