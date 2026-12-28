# Changelog

## Unreleased

### Added

- Right-clicking a window or a pinned application on the taskbar offers to pin or unpin it.
- `install.sh` builds Roboto Mono and AdwaitaLegacy from source and installs them if they are missing.
- `font` and `icon_theme` options in `[theme]`. The defaults are Roboto Mono and AdwaitaLegacy. If the icon theme is not installed, the system's theme is used.

### Changed

- `install.sh` and `make install` no longer depend on GNU-only commands other than GNU make, and `install.sh` removes the build output.
- Long window titles are cut off before the title bar buttons and at the edge of the task switcher cards.
- Clicking a pinned application switches to its window if it has one, and goes through its windows on repeated clicks. Middle-click or Shift-click starts a new instance.

### Fixed

- Right-clicking an application in the menu no longer closes the menu, so applications can be pinned.
- `noco-notifyd` no longer crashes when it shows a notification.

## 0.1.1 - 2026-12-07

### Added

- Manual pages for `noco-wm`, `noco-panel`, `noco-launcher`, `noco-notifyd`, `noco-screenshot` and `noco-session`, and `noco.conf(5)` for the configuration file. `make install` installs them into `MANDIR`, which defaults to `$(PREFIX)/share/man`.
- A `Keywords` entry in the desktop entry of `noco-screenshot`, so that the launcher of other desktops can find it by search.

### Fixed

- `tests/wm.sh` waits until Xvfb accepts connections instead of sleeping for one second. On a slow or busy machine the fixed sleep was too short and every test failed with "cannot open display". The script now stops with a message if Xvfb does not start.

### Removed

- The `border_width` option in `[general]` and the `highlight_alpha` option in `[theme]`. They were read from the configuration file but never used. A configuration file that still contains them keeps working; the lines are ignored.

## 0.1.0 - 2026-12-06

- Initial release: window manager, panel, application launcher, notification daemon and screenshot tool
