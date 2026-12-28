#!/bin/sh
# Builds and installs Noco, then puts the default configuration in place for
# the invoking user. Run it with sudo. The system-wide part is "make install";
# this script only adds the per-user configuration on top of it.
set -eu

PREFIX="${PREFIX:-/usr/local}"

# When started through sudo, compile as the invoking user and write the
# configuration to that user's home. $HOME may point at root's home.
INVOKER="${SUDO_USER:-${DOAS_USER:-}}"
if [ "$(id -u)" -eq 0 ] && [ -n "$INVOKER" ]; then
    if [ -n "${SUDO_USER:-}" ]; then
        RUN_AS="sudo -u $INVOKER"
    else
        RUN_AS="doas -u $INVOKER"
    fi
    TARGET_HOME="$(getent passwd "$INVOKER" | cut -d: -f6)"
else
    RUN_AS=""
    TARGET_HOME="$HOME"
fi

# The Makefiles need GNU make, which the BSDs call gmake.
if command -v gmake >/dev/null 2>&1; then
    MAKE="gmake"
else
    MAKE="make"
fi

$RUN_AS $MAKE clean
$RUN_AS $MAKE
$MAKE install PREFIX="$PREFIX"
$RUN_AS $MAKE clean

# Noco runs without them, so a failure here does not stop the installation.
PREFIX="$PREFIX" ./scripts/install-assets.sh ||
    echo "Noco will use another font or icon theme. To try again: sudo scripts/install-assets.sh"

CONF_DIR="$TARGET_HOME/.config/noco"
$RUN_AS mkdir -p "$CONF_DIR"
if [ -f "$CONF_DIR/noco.conf" ]; then
    BACKUP="$CONF_DIR/noco.conf.bak.$(date +%s)"
    echo "Existing configuration saved as $BACKUP and replaced by the defaults."
    $RUN_AS cp "$CONF_DIR/noco.conf" "$BACKUP"
fi
$RUN_AS cp config/noco.conf "$CONF_DIR/noco.conf"

echo "Installed. Choose the Noco session in your display manager, or put"
echo "'exec noco-session' in ~/.xinitrc."
