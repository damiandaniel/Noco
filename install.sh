#!/bin/sh
set -e

PREFIX="${PREFIX:-/usr/local}"
BINDIR="$PREFIX/bin"
XSESSIONS="/usr/share/xsessions"
APPSDIR="$PREFIX/share/applications"

echo "Building all components..."
for d in wm panel launcher notifyd appearance screenshot; do
    make -C "$d" clean
    make -C "$d"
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

if [ -d "$XSESSIONS" ] || [ -w "$(dirname $XSESSIONS)" ]; then
    echo "Installing X session entry..."
    install -Dm644 session/noco.desktop "$XSESSIONS/noco.desktop" 2>/dev/null || \
        echo "Skipped: could not write $XSESSIONS (needs root)"
fi

mkdir -p "$HOME/.config/noco"
if [ -f "$HOME/.config/noco/noco.conf" ]; then
    BACKUP="$HOME/.config/noco/noco.conf.bak.$(date +%s)"
    echo "Existing config found -- backing it up to $BACKUP and installing the current defaults."
    echo "(This project is under active development; old configs can silently hold stale"
    echo " values from earlier default changes. Re-apply any customizations from the backup.)"
    cp "$HOME/.config/noco/noco.conf" "$BACKUP"
fi
cp config/noco.conf "$HOME/.config/noco/noco.conf"

echo "Done. Log out and select 'Noco' at your display manager, or run 'startx' with:"
echo "  exec noco-session"
echo "in ~/.xinitrc"
