# Changelog

## 0.1.1 - 2026-12-06

### Added

- Manual pages for `noco-wm`, `noco-panel`, `noco-launcher`, `noco-notifyd`, `noco-screenshot` and `noco-session`, and `noco.conf(5)` for the configuration file. `make install` installs them into `MANDIR`, which defaults to `$(PREFIX)/share/man`.
- A `Keywords` entry in the desktop entry of `noco-screenshot`, so that the launcher of other desktops can find it by search.

### Removed

- The `border_width` option in `[general]` and the `highlight_alpha` option in `[theme]`. They were read from the configuration file but never used. A configuration file that still contains them keeps working; the lines are ignored.

## 0.1.0 - 2026-12-06

- Initial release: window manager, panel, application launcher, notification daemon and screenshot tool
