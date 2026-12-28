#!/bin/sh
# Installs the default font (Roboto Mono) and icon theme (AdwaitaLegacy) for a
# build from source. install.sh runs this; packages should depend on the
# distribution's own packages instead.
#
# A distribution package is used where there is one. Otherwise the files are
# downloaded from a fixed upstream commit, checked against a known checksum and
# installed below PREFIX. Needs root for the usual PREFIX.
set -eu

PREFIX="${PREFIX:-/usr/local}"
FONT_DIR="$PREFIX/share/fonts/noco"
ICON_DIR="$PREFIX/share/icons/AdwaitaLegacy"

FONT_URL="https://raw.githubusercontent.com/google/fonts/d50d12f162efc7bde4ce60f64b03949c56c9f317/ofl/robotomono"
FONT_SHA256=66a80e79d17e4c7cabd162e2916578a4cc08fd19eef6e2a643305eae9c567b2b
LICENSE_SHA256=50ab8dd54680d3473f649c9db86fece88434d097c7834475c1c72d2f8c429215

# adwaita-icon-theme-legacy 46.2
ICON_COMMIT=7642b102c4a7c4088f170f548ae37960f2443522
ICON_URL="https://github.com/GNOME/adwaita-icon-theme-legacy/archive/$ICON_COMMIT.tar.gz"
ICON_SHA256=d33475c4cda37dc25559e333455b6478e4d9a34dcc0cc6bbde85a38739d61cf6

umask 022
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

have_font() {
    command -v fc-list >/dev/null 2>&1 && [ -n "$(fc-list 'Roboto Mono')" ]
}

have_icons() {
    for dir in "$PREFIX/share" /usr/local/share /usr/share; do
        [ -f "$dir/icons/AdwaitaLegacy/index.theme" ] && return 0
    done
    return 1
}

# Installs a distribution package. Fails if there is no such package or no
# supported package manager.
from_package() {   # from_package DEBIAN_NAME FEDORA_NAME ARCH_NAME
    if command -v apt-get >/dev/null 2>&1; then
        [ -n "$1" ] && apt-get install -y "$1"
    elif command -v dnf >/dev/null 2>&1; then
        dnf install -y "$2"
    elif command -v pacman >/dev/null 2>&1; then
        pacman -S --needed --noconfirm "$3"
    else
        return 1
    fi
}

fetch() {   # fetch URL FILE SHA256
    if command -v curl >/dev/null 2>&1; then
        curl -fsSL -o "$2" "$1" || return 1
    elif command -v wget >/dev/null 2>&1; then
        wget -q -O "$2" "$1" || return 1
    else
        echo "Neither curl nor wget is installed." >&2
        return 1
    fi
    if ! echo "$3  $2" | sha256sum -c - >/dev/null 2>&1; then
        echo "Checksum mismatch for $1" >&2
        return 1
    fi
}

download_font() {
    fetch "$FONT_URL/RobotoMono%5Bwght%5D.ttf" "$WORK/RobotoMono.ttf" "$FONT_SHA256" || return 1
    fetch "$FONT_URL/OFL.txt" "$WORK/OFL.txt" "$LICENSE_SHA256" || return 1
    install -d -m755 "$FONT_DIR" || return 1
    install -m644 "$WORK/RobotoMono.ttf" "$WORK/OFL.txt" "$FONT_DIR/" || return 1
    if command -v fc-cache >/dev/null 2>&1; then
        fc-cache -f "$FONT_DIR" || true
    fi
}

# The theme is plain files, so it is copied without building it. Its cursors
# are left out: Noco does not use them.
download_icons() {
    fetch "$ICON_URL" "$WORK/icons.tar.gz" "$ICON_SHA256" || return 1
    tar -xzf "$WORK/icons.tar.gz" -C "$WORK" || return 1
    src="$WORK/adwaita-icon-theme-legacy-$ICON_COMMIT"
    install -d -m755 "$ICON_DIR" || return 1
    cp -R "$src"/AdwaitaLegacy/[0-9]* "$ICON_DIR/" || return 1
    cp "$src/index.theme" "$src"/COPYING* "$ICON_DIR/" || return 1
    chmod -R a+rX "$ICON_DIR" || return 1
    # Lets "make uninstall" tell this copy from one that a package installed.
    : > "$ICON_DIR/.installed-by-noco"
    if command -v gtk-update-icon-cache >/dev/null 2>&1; then
        gtk-update-icon-cache -qtf "$ICON_DIR" || true
    fi
}

failed=0

if have_font; then
    echo "Roboto Mono is already installed."
elif from_package "" google-roboto-mono-fonts ttf-roboto-mono || download_font; then
    echo "Installed Roboto Mono."
else
    echo "Could not install Roboto Mono." >&2
    failed=1
fi

if have_icons; then
    echo "AdwaitaLegacy is already installed."
elif from_package adwaita-icon-theme-legacy adwaita-icon-theme-legacy \
        adwaita-icon-theme-legacy || download_icons; then
    echo "Installed AdwaitaLegacy."
else
    echo "Could not install AdwaitaLegacy." >&2
    failed=1
fi

exit "$failed"
