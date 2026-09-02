# Noco

Noco is a lightweight Linux desktop environment built for X11, with no compositor and minimal dependencies. It looks and behaves like a classic desktop — title bars, a taskbar, a Start menu, mouse-driven window management — using window decorations, wallpaper sampling, cached snapshots, and theme rules instead of live compositing.

![Hero screenshot placeholder](docs/images/hero.png)

## What actually works well

- **Real, live input** — typing, clicking, and interacting inside actual applications (browsers, terminals, everything) works correctly. This sounds obvious for a window manager, but it's the single hardest thing to get right without a compositor, and it's solid now.
- **Fast window dragging, genuinely faster than a compositor would allow.** Moving and resizing windows uses a classic fvwm/twm-style outline: while you drag, Noco draws a cheap XOR rectangle directly on the root window — no re-blurring, no re-tinting, no content resize, nothing — and only applies the real move/resize once, on release. A compositing WM has to re-composite the whole scene on every motion event; Noco does *zero* of that work during the drag. This is the actual point of going compositor-free: it's not almost as fast as compositing, it's structurally incapable of doing the expensive part at all.
- **Aero-style glass**, tuned per surface — window frames, the taskbar, the launcher, and notifications each get their own tint/blur balance (the taskbar is intentionally more blurred and less tinted than window chrome; the launcher lighter still) rather than one setting forced everywhere.
- **A taskbar that behaves like one** — running-window icons (decoded straight from each app's `_NET_WM_ICON`), a pinnable quick-launch row (right-click any app in the menu to pin/unpin), a Start menu that actually toggles closed on a second click instead of stacking duplicate windows, and a current-workspace indicator that matches the Start button's accent color exactly.
- **Resize grab zones centered on the true window edge**, not tucked entirely inside it — a few pixels of genuinely invisible, still-clickable margin extend past the visible glass so grabbing an edge doesn't require pixel-perfect aim, with a directional cursor (left/right/bottom/corner) that changes on hover, before you even click.
- **Ctrl+Alt+Left/Right** switches workspaces, in addition to clicking the taskbar's workspace numbers.

![Desktop overview placeholder](docs/images/desktop-overview.png)

## Why Noco

Noco is for people who want a desktop that feels modern, familiar, and polished without the cost of a compositor. It's built around the interactions people already know from Cinnamon, KDE, or Windows — title bars, a taskbar, a Start menu, drag-to-move, drag-to-resize — while staying small, hackable, and light on resources.

## What Noco is

Noco is a full desktop environment, not just a window manager. It includes decorated windows you move and resize with the mouse, a taskbar with a Start menu and a running-window list, a launcher, a notification daemon, an appearance editor, session integration, and shared shell components.

## Components

- `wm/` — `noco-wm`: reparenting X11 window manager with title bars, mouse move/resize, outline-drag, and window buttons
- `panel/` — `noco-panel`: taskbar with Start menu, pinned apps, running-window list, workspace switcher, and clock
- `launcher/` — `noco-launcher`: categorized app menu with pin/unpin, opened from the Start button
- `notifyd/` — `noco-notifyd`: notification daemon with stacked popups
- `appearance/` — `noco-appearance`: theme/appearance editor (glass, colors, radii, taskbar, notifications) with a live preview. Deliberately scoped to visual settings only, so it doesn't collide with a future general-purpose Settings app.
- `shell/` — shared library for config loading, wallpaper sampling, rendering, window titles, and X Shape masking
- `session/` — session script and `.desktop` entry
- `config/` — default `noco.conf`

## Screenshots

![Workspace switching placeholder](docs/images/workspaces.png)
![Task switcher placeholder](docs/images/task-switcher.png)
![Appearance editor placeholder](docs/images/appearance.png)

## Build

Requires: `gcc`, `make`, `libx11-dev`, `libxrandr-dev`, `libxinerama-dev`, `libxext-dev`, `libgtk-3-dev`, `glib2.0-dev`.

```bash
sudo ./install.sh
```

This builds and installs all binaries to `/usr/local/bin`, installs an Xsession entry if `/usr/share/xsessions` is writable, and copies a default config to `~/.config/noco/noco.conf` if none exists.

To build a single component:

```bash
make -C wm
make -C panel
make -C launcher
make -C notifyd
make -C appearance
```

## A note on stale configs

`~/.config/noco/noco.conf` is only created once and never overwritten automatically (so your customizations survive rebuilds). If you're pulling repeated updates from this project and colors/blur don't seem to change no matter what you edit in the shipped `config/noco.conf`, check whether your live config is actually stale -- `install.sh` backs up and replaces it on every install specifically to avoid this trap.

## Running

Add this to `~/.xinitrc`:

```.xinitrc
exec noco-session
```

Or select **Noco** from your display manager's session list.

## Using Noco

Everything below works with the mouse alone. Keyboard shortcuts exist as shortcuts, not requirements.

**Windows** — each window has a title bar with the title on the left and three buttons on the right (minimize, maximize, close):

- Drag the title bar to move a window (shown as a lightweight outline while dragging; the window itself updates once, when you release)
- Double-click the title bar to maximize/restore
- Drag any window edge or corner to resize — the grab zone extends slightly past the visible edge, and the cursor changes to a directional resize icon as soon as you're in range
- Click the square button to maximize/restore, the dash button to minimize, the cross button to close
- Click anywhere on a window to focus it (focus does not follow the mouse — only clicks change focus, like Windows/Cinnamon/KDE)

**Taskbar** — a bar docked to the bottom of the screen by default (configurable to the top):

- **Menu** button on the left opens the app menu; click it again (or click elsewhere) to close it — it toggles rather than stacking new instances
- Pinned apps appear as icon-only quick-launch buttons; pin/unpin an app by right-clicking it in the menu
- The running-window section lists open windows on the current workspace with their icons; click a button to focus that window, click it again to minimize it
- The workspace switcher shows numbered buttons for each virtual desktop, with the current one highlighted in the same accent color as the Menu button; click one to switch
- The clock sits on the right

**Menu** — opened from the Menu button (or `Mod+D`): a search bar, a category sidebar, and an app list. Right-click any app to pin or unpin it from the taskbar.

**Notifications** — appear as stacked popups in a screen corner (configurable); click one to dismiss it early, or wait for it to time out.

## Keybindings (optional shortcuts)

Default mod key: **Super**

- `Mod+Drag` — move window from anywhere (not just the title bar)
- `Mod+Right Drag` — resize window from anywhere
- `Mod+F` — toggle maximize
- `Mod+M` — minimize
- `Mod+Q` — close window
- `Mod+Arrow Keys` — snap window to half/full screen
- `Mod+1..9` — switch workspace
- `Mod+Shift+1..9` — move focused window to workspace
- `Ctrl+Alt+Left/Right` — switch to the previous/next workspace
- `Mod+Tab` (hold Mod, tap Tab, release Mod) — task switcher with previews
- `Mod+Shift+Tab` — reverse task switcher
- `Mod+D` — app menu (toggles closed on repeat)
- `Mod+Return` — terminal

## Configuration

Edit `~/.config/noco/noco.conf` directly, or run `noco-appearance` for a live-previewed editor covering glass, colors, radii, taskbar, and notifications.

If no user config exists, Noco falls back to:

1. `/etc/noco/noco.conf`
2. built-in defaults

Notable keys: `frame_margin`/`resize_padding` (visible border thickness vs. invisible extra grab tolerance), `panel_tint_alpha`/`panel_blur_downscale` and `launcher_tint_alpha` (per-surface glass overrides, independent of window chrome), `pinned_apps` (semicolon-separated `.desktop` IDs, managed automatically by the pin/unpin menu action). See `config/noco.conf` for all keys.

Changes require restarting the affected component (`noco-wm`, `noco-panel`, `noco-notifyd`) to take effect.

## How pseudo-transparency works

Each shell surface — taskbar, launcher, notification popups, window title bars — grabs the desktop's root pixmap (`_XROOTPMAP_ID`) once and caches it as a full-screen cairo surface. On draw, it samples the relevant screen region from that cache, downsamples and re-upsamples it for a cheap blur, tints it, and clips to a rounded rectangle shaped with the X Shape extension (so corners are genuinely non-rectangular at the window level, not just painted that way).

The cache is only re-captured when the wallpaper changes — never per-frame, never through live compositing. Interactive window movement goes a step further and skips this entirely: dragging draws a plain XOR outline instead of live-updating the glass, so the expensive sampling/blur work happens once per drag (on release), not dozens of times per second.

## Known limitations

- Window previews can go stale when windows are overlapped on the same workspace, since X11 without a compositor can't reliably read pixels hidden behind other windows.
- No multi-monitor-aware panel/launcher placement yet — everything targets the primary monitor.
- No lock screen yet.
- Notification daemon currently has no persistent history and no action buttons.
- Pinned taskbar entries always launch a fresh instance rather than focusing an already-running one of the same app.

## Roadmap

- Better multi-monitor support
- Lock screen
- Pinned-app / running-instance matching in the taskbar
- Window preview refresh improvements
- More theme options
- Notification actions and history
- Polished onboarding experience

## Contributing

Bug reports, patches, themes, packaging help, and design feedback are welcome.

## License

Add your license here.

## Gallery

![Gallery placeholder 1](docs/images/gallery-1.png)
![Gallery placeholder 2](docs/images/gallery-2.png)
![Gallery placeholder 3](docs/images/gallery-3.png)
