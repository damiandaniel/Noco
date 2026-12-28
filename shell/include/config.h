#ifndef NOCO_CONFIG_H
#define NOCO_CONFIG_H

typedef enum {
    NOCO_PANEL_TOP,
    NOCO_PANEL_BOTTOM
} PanelPosition;

typedef struct {
    unsigned int mod_mask;
    int gap;
    unsigned long border_color;
    unsigned long focus_color;

    int titlebar_height;
    int frame_margin;
    unsigned long titlebar_text_color;
    unsigned long titlebar_button_hover_color;
    int small_radius;
    double gloss_alpha;
    int resize_padding;

    double panel_tint_alpha;
    int panel_blur_downscale;
    double launcher_tint_alpha;

    char pinned_apps[4096];

    int panel_height;
    int corner_radius;
    double tint_r, tint_g, tint_b, tint_alpha;
    double border_alpha;
    int blur_downscale;
    PanelPosition panel_position;

    int workspace_count;
    int initial_max_percent;
    char wallpaper[512];
    char font[128];
    char icon_theme[128];
    char launcher_cmd[256];
    char terminal_cmd[256];

    int notif_width;
    int notif_default_timeout_ms;
    int notif_margin;
    int notif_spacing;
    char notif_position[16];

    char lock_cmd[256];
    char power_cmd[256];
} NocoConfig;

void noco_config_load(NocoConfig *cfg);
void noco_config_set_pinned_apps(const char *pinned_apps);
int noco_config_is_pinned(const NocoConfig *cfg, const char *app_id);
/* Pins the application, or unpins it if it is pinned, and saves the list. */
void noco_config_toggle_pinned(NocoConfig *cfg, const char *app_id);

#endif
