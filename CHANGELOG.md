# Changelog

## 0.1.1 - 2026-12-06

### Removed

- The `border_width` option in `[general]` and the `highlight_alpha` option in `[theme]`. They were read from the configuration file but never used. A configuration file that still contains them keeps working; the lines are ignored.

## 0.1.0 - 2026-12-06

- Initial release: window manager, panel, application launcher, notification daemon and screenshot tool
