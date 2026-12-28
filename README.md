# Noco

Noco is a small desktop environment for the X Window System. It consists of a
window manager, a panel, an application launcher, a notification daemon and a
screenshot tool. It does not use a compositor.

Window frames, the panel, the launcher and notification popups are drawn
translucent by sampling and blurring the wallpaper, not by compositing.

## Components

- `wm/`: `noco-wm`, the window manager. Title bars, moving and resizing, workspaces, task switcher.
- `panel/`: `noco-panel`, the taskbar. Start button, pinned applications, running windows, workspace switcher, clock.
- `launcher/`: `noco-launcher`, the application menu. Search, categories, pinning.
- `notifyd/`: `noco-notifyd`, a notification daemon implementing `org.freedesktop.Notifications`.
- `screenshot/`: `noco-screenshot`, captures the screen, a window or an area into `~/.noco-screenshots/`.
- `session/`: `noco-session`, which starts the others, and the X session entry.
- `shell/`: code shared by the programs above.
- `config/`: the default configuration file.
- `showcase/`: `noco-showcase`, a development tool that takes screenshots of a running session. It is not built or installed by default.
- `tests/`: tests for the window manager.

## Requirements

To build:

- a C11 compiler (GCC or Clang), GNU make and pkg-config
- development files for Xlib, Xext, Cairo (with the Xlib backend), GLib and GIO 2.52 or later, GdkPixbuf 2.0, and GTK+ 3.22 or later

`noco-wm` needs Xlib, Xext, Cairo, GLib and GdkPixbuf. The other programs need GTK+ 3 and Xlib, and `noco-launcher`, `noco-notifyd` and `noco-screenshot` also need Xext. The GLib and GTK+ versions are the oldest whose interfaces the code uses; it is built and tested with GLib 2.80 and GTK+ 3.24.

Packages:

    Debian, Ubuntu:  apt install build-essential pkg-config libx11-dev libxext-dev libcairo2-dev libglib2.0-dev libgdk-pixbuf-2.0-dev libgtk-3-dev
    Fedora:          dnf install gcc make pkgconf-pkg-config libX11-devel libXext-devel cairo-devel glib2-devel gdk-pixbuf2-devel gtk3-devel
    Arch Linux:      pacman -S base-devel libx11 libxext cairo glib2 gdk-pixbuf2 gtk3

To run:

- optionally, the Roboto Mono font and the AdwaitaLegacy icon theme (`adwaita-icon-theme-legacy` on Debian), which are the defaults
- an X server with the SHAPE extension
- a D-Bus session bus, for `noco-notifyd`
- a terminal emulator. The default `terminal_cmd` is `x-terminal-emulator`, which Debian and Ubuntu provide. Elsewhere, set `terminal_cmd`.
- `loginctl` and `systemctl` (systemd) for the default `lock_cmd` and `power_cmd`. Both can be changed.
- an icon theme and `.desktop` files, for the launcher and panel icons

To run `make lint` and `make test`: `shellcheck`, `Xvfb`, `xdotool`, `xwininfo` and `xprop`.

## Installation

    make
    sudo make install

This installs into `/usr/local`. `PREFIX` and `DESTDIR` are honored. The X session entry goes to `/usr/share/xsessions`; `XSESSIONSDIR` changes that. The manual pages go to `$PREFIX/share/man`; `MANDIR` changes that. `make uninstall` removes what was installed.

`sudo ./install.sh` (or `doas ./install.sh`) does the same, builds the default font (Roboto Mono) and icon theme (AdwaitaLegacy) from source if they are missing, and copies `config/noco.conf` to `~/.config/noco/noco.conf` of the invoking user. An existing file is saved as `noco.conf.bak.TIMESTAMP` and replaced. The build output is removed afterwards.

Building the font and icons needs `python3` with venv and pip, `curl`, `wget` or `ftp`, and `gtk-update-icon-cache`. `fontmake`, `meson` and `ninja` are used if installed, and are otherwise fetched with pip into a temporary directory. The sources are downloaded from GitHub and verified by checksum. `sudo scripts/install-assets.sh` installs only the font and icons.

On the BSDs, GNU make (`gmake`) is needed.

## Running

Choose Noco in your display manager, or put this in `~/.xinitrc`:

    exec noco-session

`noco-session` starts `noco-wm`, `noco-notifyd` and `noco-panel`. The session ends when `noco-wm` exits.

## Configuration

Noco is configured only by editing a file. The first of these that exists is used:

1. `~/.config/noco/noco.conf` (`$XDG_CONFIG_HOME/noco/noco.conf`)
2. `/etc/noco/noco.conf`

Without a file, built-in defaults apply. `config/noco.conf` lists every option with its default, and `noco.conf(5)` describes them. Numbers outside the valid range are clamped. A file that cannot be parsed is ignored, with a message on standard error.

Sections: `[general]` (modifier key, gaps, borders, number of workspaces, initial window size, wallpaper), `[theme]` (colors, radii, glass tint and blur, font, icon theme), `[panel]`, `[bindings]` (launcher, terminal, lock and power commands), `[notifications]` and `[taskbar]` (pinned applications).

Configuration is read when a program starts. Restart the affected program to apply a change; for `wallpaper` and the window manager options, restart `noco-wm` (log out and in).

### Wallpaper

`wallpaper` in `[general]` names an image file, for example `wallpaper = ~/Pictures/city.jpg`. The image is scaled to cover the screen and cropped from the center. Without the option, Noco keeps a wallpaper that another tool, such as `feh`, has already set, and otherwise draws a built-in gradient.

## Mouse

- New windows open centered, and at most `initial_max_percent` (80 by default) of the screen wide and high. A program that asks for a position of its own keeps it, and dialogs open centered over their parent window.
- Drag the title bar to move a window. An outline is shown and the window moves on release.
- Double-click the title bar to maximize or restore.
- Drag an edge or corner to resize. The grab zone includes a few pixels outside the visible border.
- Click anywhere in a window to focus it. Focus does not follow the pointer.
- `Mod` + drag moves a window from anywhere in it. `Mod` + right drag resizes it.

## Keyboard

`Mod` is Super by default; `mod_key = alt` selects Alt.

    Mod+Return               open a terminal
    Mod+D                    open or close the application menu
    Mod+Q                    close the window
    Mod+F                    maximize or restore
    Mod+M                    minimize
    Mod+Left/Right/Up/Down   snap the window to an edge of the screen
    Mod+Tab, Mod+Shift+Tab   switch between windows, forward and backward
    Mod+1..9                 go to workspace
    Mod+Shift+1..9           move the window to workspace
    Ctrl+Alt+Left/Up         previous workspace
    Ctrl+Alt+Right/Down      next workspace

## Known limitations

- Window previews in the task switcher can be out of date for windows hidden behind others, because without a compositor their contents cannot be read.
- The panel, the launcher and notification popups appear on the primary monitor only.
- There is no lock screen. `lock_cmd` runs an external command.
- The notification daemon keeps no history and supports no actions.
- Pinned applications are matched to windows by their window class. If a desktop entry and its windows disagree, clicking starts a new instance.

## Tests

    make lint
    make test

See `CONTRIBUTING.md`.

## Reporting bugs

Open an issue at https://github.com/damiandaniel/Noco/issues. `CONTRIBUTING.md` lists what to include. Report security problems privately, as described in `SECURITY.md`.

## Copying

Noco is free software, distributed under the GNU General Public License, version 3. See `LICENSE`.
