#ifndef NOCO_THEME_CSS_H
#define NOCO_THEME_CSS_H

#include "config.h"

/* Switches GTK to the configured icon theme, if it is installed. Call it after
 * gtk_init(). */
void noco_apply_icon_theme(const NocoConfig *cfg);

char *noco_generate_base_css(const NocoConfig *cfg);

#endif
