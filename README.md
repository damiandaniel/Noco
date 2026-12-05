# Noco

Noco is a small desktop environment for X11. No compositor, just plain window management, and it still looks and feels like a normal desktop: title bars, a taskbar, a start menu, dragging windows around with the mouse.

## What it actually does well

- Dragging and resizing windows is fast. When you drag a title bar it just draws a simple outline on screen and only moves the real window once you let go. No re-rendering the whole window over and over while you drag it.
- Windows get a bit of glass/blur look on the frames, taskbar, launcher and notifications, each tuned a little different so the taskbar and launcher do not look identical to window frames.
- The taskbar shows real running app icons pulled from each window, has a pinnable row of apps (right click in the menu to pin), and the start menu closes properly when you click it again instead of piling up windows.
- You can grab a window edge a few pixels outside the visible border, so resizing does not need pixel perfect aim. Cursor changes shape when you are in the grab zone.
- Ctrl+Alt+Left and Ctrl+Alt+Right switch workspaces, on top of clicking the numbers on the taskbar.

## What it is

Noco is a full small desktop, not only a window manager. It comes with:

- `wm/` - noco-wm, the window manager itself. Handles title bars, moving/resizing with the mouse, workspaces.
- `panel/` - noco-panel, the taskbar. Start button, pinned apps, running windows, workspace switcher, clock.
- `launcher/` - noco-launcher, the app menu that opens from the start button. Search bar, categories, pin/unpin.
- `notifyd/` - noco-notifyd, a small notification daemon, popups stack in a corner.
- `shell/` - shared code used by the other pieces: config loading, wallpaper sampling, drawing, window titles.
- `session/` - session script and .desktop file so it shows up in a display manager.
- `config/` - the default noco.conf.
- `screenshot/` - noco-screenshot, a small screenshot tool. Full screen, a single window, or a dragged area. Shows up in the app menu.

## Build

You need gcc, make, and dev packages for libx11, libxrandr, libxinerama, libxext, gtk3, and glib2.

```bash
sudo ./install.sh
```

This builds everything, drops the binaries in /usr/local/bin, adds an Xsession entry if it can, and copies a default config to ~/.config/noco/noco.conf if you do not already have one.

To build just one piece:

```bash
make -C wm
make -C panel
make -C launcher
make -C notifyd
make -C screenshot
```

## Taking screenshots

noco-screenshot is a small tool for this, it shows up in the app menu under Graphics as "Screenshot", or you can just run it from a terminal. It opens a tiny window with three buttons:

- **Full Screen** - grabs the whole screen right away.
- **Window** - the cursor turns into a crosshair, click any window and it grabs just that window.
- **Area** - the screen freezes (a still image covers everything, nothing underneath can move or take input while you're picking), drag out a rectangle, let go and it grabs exactly what was under that rectangle when you started dragging. Press Escape to cancel instead.

Screenshots are saved to `~/.noco-screenshots/` as PNGs, named with a timestamp and which mode took them.

## Running it

Add this line to ~/.xinitrc:

```
exec noco-session
```

Or just pick Noco from your display manager's session list.

## Using it

Everything here works fine with just the mouse. The keyboard shortcuts are extra, not required.

**Windows** - each one has a title bar, title on the left, three buttons on the right (minimize, maximize, close).

- Drag the title bar to move the window. You get an outline while dragging, the window itself moves once you let go.
- Double click the title bar to maximize or restore.
- Drag an edge or corner to resize. The grab zone reaches a bit past the visible edge and the cursor changes when you are close enough.
- Click anywhere on a window to focus it. Focus does not follow the mouse, only clicks change it.

**Taskbar** - docked to the bottom by default, can be set to the top in the config.

- The Menu button on the left opens the app menu, click it again (or click elsewhere) to close it.
- Pinned apps show as small icon buttons, right click an app in the menu to pin or unpin it.
- Running windows on the current workspace show up with their icon, click to focus, click again to minimize.
- The workspace switcher is a row of numbers, click one to jump there.
- Clock sits on the right.

**Menu** - opens from the Menu button or Mod+D. Has a search box, a sidebar of categories, and the app list. Right click an app to pin or unpin it.

**Notifications** - popups stack in a corner of the screen (position is configurable), click one to dismiss it early or just let it time out.

## Keybindings

Default mod key is Super.

- `Mod+Drag` - move a window from anywhere, not just the title bar
- `Mod+Right Drag` - resize from anywhere
- `Mod+F` - toggle maximize
- `Mod+M` - minimize
- `Mod+Q` - close window
- `Mod+Arrow keys` - snap window to a half or the full screen
- `Mod+1..9` - switch workspace
- `Mod+Shift+1..9` - move focused window to a workspace
- `Ctrl+Alt+Left/Right` - previous/next workspace
- `Mod+Tab` (hold Mod, tap Tab) - task switcher
- `Mod+Shift+Tab` - task switcher, reverse
- `Mod+D` - app menu
- `Mod+Return` - open a terminal

## Configuration

Everything is configured by editing ~/.config/noco/noco.conf by hand. The file covers the wallpaper, glass, colors, radii, taskbar and notifications.

The wallpaper is set with `wallpaper = ~/Pictures/some-image.jpg` under `[general]`. It is applied when the window manager starts, so log out and back in after changing it. With no `wallpaper` set, Noco keeps whatever another tool (feh, nitrogen) has set, and falls back to a built in gradient if there is none.

If there is no user config yet, Noco falls back to /etc/noco/noco.conf, then to built in defaults.

Some keys worth knowing: frame_margin and resize_padding control the visible border versus the extra invisible grab area, panel_tint_alpha / panel_blur_downscale and launcher_tint_alpha are per surface glass settings, and pinned_apps is a semicolon separated list of .desktop IDs that gets managed automatically when you pin/unpin from the menu. Check config/noco.conf for the full list.

You need to restart the affected part (noco-wm, noco-panel, noco-notifyd) for changes to take effect.

## How the glass effect works

Each piece (taskbar, launcher, notification popups, title bars) grabs the desktop wallpaper pixmap once and keeps it cached. When it draws, it samples the part of the wallpaper behind it, shrinks and grows it back to fake a blur, tints it, and clips it to a rounded rectangle using the X Shape extension so the corners are actually not there, not just painted over.

The cache only gets redone when the wallpaper changes, not every frame. Dragging a window skips this whole thing and just draws a plain outline instead, so the expensive part only happens once per drag instead of many times a second.

## Known limitations

- Window previews can go stale if windows overlap on the same workspace, since without a compositor there is no reliable way to read pixels hidden behind another window.
- No proper multi-monitor placement for the panel or launcher yet, everything targets the primary monitor.
- No lock screen yet.
- The notification daemon has no history and no action buttons right now.
- Pinned taskbar entries always launch a new instance instead of focusing one that is already running.

## Roadmap

- Better multi-monitor support
- Lock screen
- Matching pinned apps to already-running instances
- Better window preview refresh
- More theme options
- Notification actions and history

## Contributing

Bug reports, patches, themes, packaging help and feedback are all welcome.

## License

GPL-3.0. See <a href="LICENSE">LICENSE</a>.
