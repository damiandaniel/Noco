#!/bin/sh
set -eu

PREFIX="${PREFIX:-/usr/local}"
BINDIR="$PREFIX/bin"
XSESSIONS="/usr/share/xsessions"
APPSDIR="$PREFIX/share/applications"

# When started through sudo, compile as the invoking user and put the config
# in that user's home. Building as root is unnecessary, and $HOME may point
# at root's home directory.
if [ "$(id -u)" -eq 0 ] && [ -n "${SUDO_USER:-}" ]; then
    RUN_AS="sudo -u $SUDO_USER"
    TARGET_HOME="$(getent passwd "$SUDO_USER" | cut -d: -f6)"
else
    RUN_AS=""
    TARGET_HOME="$HOME"
fi

echo "Building all components..."
for d in wm panel launcher notifyd appearance screenshot; do
    $RUN_AS make -C "$d" clean
    $RUN_AS make -C "$d"
done

echo "Installing binaries to $BINDIR..."
install -Dm755 wm/noco-wm "$BINDIR/noco-wm"
install -Dm755 panel/noco-panel "$BINDIR/noco-panel"
install -Dm755 launcher/noco-launcher "$BINDIR/noco-launcher"
install -Dm755 notifyd/noco-notifyd "$BINDIR/noco-notifyd"
install -Dm755 appearance/noco-appearance "$BINDIR/noco-appearance"
install -Dm755 screenshot/noco-screenshot "$BINDIR/noco-screenshot"
install -Dm755 session/noco-session "$BINDIR/noco-session"

echo "Installing app menu entry for the screenshot tool..."
install -Dm644 screenshot/noco-screenshot.desktop "$APPSDIR/noco-screenshot.desktop"

if [ -d "$XSESSIONS" ] || [ -w "$(dirname "$XSESSIONS")" ]; then
    echo "Installing X session entry..."
    install -Dm644 session/noco.desktop "$XSESSIONS/noco.desktop" 2>/dev/null || \
        echo "Skipped: could not write $XSESSIONS (needs root)"
fi

CONF_DIR="$TARGET_HOME/.config/noco"
$RUN_AS mkdir -p "$CONF_DIR"
if [ -f "$CONF_DIR/noco.conf" ]; then
    BACKUP="$CONF_DIR/noco.conf.bak.$(date +%s)"
    echo "Existing config found -- backing it up to $BACKUP and installing the current defaults."
    echo "(This project is under active development; old configs can silently hold stale"
    echo " values from earlier default changes. Re-apply any customizations from the backup.)"
    $RUN_AS cp "$CONF_DIR/noco.conf" "$BACKUP"
fi
$RUN_AS cp config/noco.conf "$CONF_DIR/noco.conf"

echo "Done. Log out and select 'Noco' at your display manager, or run 'startx' with:"
echo "  exec noco-session"
echo "in ~/.xinitrc"
