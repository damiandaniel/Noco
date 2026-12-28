#ifndef NOCO_APPMATCH_H
#define NOCO_APPMATCH_H

#include <gio/gdesktopappinfo.h>

/* Returns TRUE if a window with this WM_CLASS belongs to the application.
 * res_name and res_class may be NULL.
 *
 * A desktop entry that sets StartupWMClass is matched on that alone, so that
 * web apps do not claim the windows of the browser they run in. Otherwise the
 * class is compared with the desktop file ID, the last part of a reverse-DNS
 * ID, and the name of the program. Terminal applications never match, since
 * their windows belong to the terminal. */
gboolean noco_app_matches_class(GDesktopAppInfo *info,
    const char *res_name, const char *res_class);

#endif
