#!/bin/sh
# Builds the default font (Roboto Mono) and icon theme (AdwaitaLegacy) from
# their upstream sources and installs them below PREFIX. install.sh runs this;
# packages should depend on their distribution's packages instead.
#
# Needs python3 with venv and pip, curl, wget or ftp, tar, and for the icon
# theme gtk-update-icon-cache, which comes with GTK. fontmake, meson and ninja
# are used if present. Otherwise they are fetched with pip into the build
# directory. Sources, tools and build output are deleted afterwards.
#
# Needs root for the usual PREFIX. Under sudo or doas, the download and the
# build run as the invoking user.
# shellcheck disable=SC2317  # the build functions are called by name
set -eu

PREFIX="${PREFIX:-/usr/local}"
FONT_DIR="$PREFIX/share/fonts/noco"
ICON_DIR="$PREFIX/share/icons/AdwaitaLegacy"

# Roboto Mono 3.001
FONT_COMMIT=111eb14e367888c9374da4da0b018e72cf8ac46d
FONT_URL="https://github.com/googlefonts/robotomono/archive/$FONT_COMMIT.tar.gz"
FONT_SHA256=b021c4d3e8355e7cc87f362d8228aa3e205bc503cc5f26936318149a6b1d8ced

# adwaita-icon-theme-legacy 46.2
ICON_COMMIT=7642b102c4a7c4088f170f548ae37960f2443522
ICON_URL="https://github.com/GNOME/adwaita-icon-theme-legacy/archive/$ICON_COMMIT.tar.gz"
ICON_SHA256=d33475c4cda37dc25559e333455b6478e4d9a34dcc0cc6bbde85a38739d61cf6

has() {
    command -v "$1" >/dev/null 2>&1
}

sha256_of() {
    if has sha256sum; then
        sha256sum "$1" | cut -d' ' -f1
    elif has sha256; then
        sha256 -q "$1"
    else
        shasum -a 256 "$1" | cut -d' ' -f1
    fi
}

# Downloads a source archive, verifies it and unpacks it in the current
# directory.
fetch_source() {   # fetch_source URL SHA256 FILE
    if has curl; then
        curl -fsSL -o "$3" "$1" || return 1
    elif has wget; then
        wget -q -O "$3" "$1" || return 1
    elif has ftp; then
        ftp -V -o "$3" "$1" || return 1
    else
        echo "Install curl or wget to download the sources." >&2
        return 1
    fi
    if [ "$(sha256_of "$3")" != "$2" ]; then
        echo "Checksum mismatch for $1" >&2
        return 1
    fi
    tar -xzf "$3"
}

# Makes a build tool available, fetching it into a private Python environment
# if the system does not have it.
need_tool() {   # need_tool COMMAND REQUIREMENT
    has "$1" && return 0
    if [ ! -x "$WORK/venv/bin/pip" ]; then
        python3 -m venv "$WORK/venv" || return 1
        PATH="$WORK/venv/bin:$PATH"
    fi
    "$WORK/venv/bin/pip" install -q --no-cache-dir "$2"
}

build_font() {
    need_tool fontmake fontmake==3.10.0 || return 1
    fetch_source "$FONT_URL" "$FONT_SHA256" font.tar.gz || return 1
    (
        cd "RobotoMono-$FONT_COMMIT" &&
        # Upstream builds without the compatibility check, which the italic
        # sources do not pass (see sources/config.yaml).
        for design in RobotoMono RobotoMono-Italic; do
            fontmake -m "sources/$design.designspace" -o variable \
                --no-check-compatibility --output-dir "$WORK/font-build" > "$WORK/fontmake.log" 2>&1 || {
                tail -n 20 "$WORK/fontmake.log" >&2
                exit 1
            }
        done &&
        cp OFL.txt "$WORK/font-build/"
    ) || return 1
    # Only a complete build gets the name that the install step looks for.
    mv "$WORK/font-build" "$WORK/font"
}

build_icons() {
    need_tool meson meson==1.7.0 || return 1
    has samu || need_tool ninja ninja==1.11.1.4 || return 1
    fetch_source "$ICON_URL" "$ICON_SHA256" icons.tar.gz || return 1
    src="adwaita-icon-theme-legacy-$ICON_COMMIT"
    if ! { meson setup "$src" icon-build --prefix=/noco --datadir=share &&
            DESTDIR="$WORK/stage" meson install -C icon-build; } > meson.log 2>&1; then
        tail -n 20 meson.log >&2
        return 1
    fi
    cp "$src"/COPYING* stage/noco/share/icons/AdwaitaLegacy/ || return 1
    mv stage/noco/share/icons/AdwaitaLegacy "$WORK/icons"
}

# Second invocation of this script, without root: --build DIR WHAT...
if [ "${1:-}" = "--build" ]; then
    WORK=$2
    shift 2
    mkdir "$WORK/home" "$WORK/tmp"
    export HOME="$WORK/home" XDG_CACHE_HOME="$WORK/home/.cache" TMPDIR="$WORK/tmp"
    export PYTHONDONTWRITEBYTECODE=1
    cd "$WORK"
    for what in "$@"; do
        "build_$what" || echo "Building the $what failed." >&2
    done
    exit 0
fi

have_font() {
    [ -f "$FONT_DIR/RobotoMono-VF.ttf" ] ||
        { has fc-list && [ -n "$(fc-list 'Roboto Mono')" ]; }
}

have_icons() {
    for dir in "$PREFIX/share" /usr/local/share /usr/share; do
        [ -f "$dir/icons/AdwaitaLegacy/index.theme" ] && return 0
    done
    return 1
}

missing=""
have_font || missing="font"
have_icons || missing="$missing icons"
if [ -z "$missing" ]; then
    echo "Roboto Mono and AdwaitaLegacy are already installed."
    exit 0
fi

run_as=""
if [ "$(id -u)" -eq 0 ]; then
    if [ -n "${SUDO_USER:-}" ]; then
        run_as="sudo -u $SUDO_USER"
    elif [ -n "${DOAS_USER:-}" ]; then
        run_as="doas -u $DOAS_USER"
    fi
fi

umask 022
# shellcheck disable=SC2086  # run_as and missing are lists of words
WORK=$($run_as mktemp -d "${TMPDIR:-/tmp}/noco-assets.XXXXXX")
trap 'rm -rf "$WORK"' EXIT
trap 'exit 1' HUP INT TERM

echo "Building from source: $missing"
# shellcheck disable=SC2086
$run_as sh "$0" --build "$WORK" $missing

failed=0
for what in $missing; do
    if [ ! -d "$WORK/$what" ]; then
        failed=1
    elif [ "$what" = "font" ]; then
        install -d -m755 "$FONT_DIR"
        install -m644 "$WORK"/font/*.ttf "$WORK/font/OFL.txt" "$FONT_DIR/"
        if has fc-cache; then fc-cache -f "$FONT_DIR" || true; fi
        echo "Installed Roboto Mono in $FONT_DIR."
    else
        install -d -m755 "$ICON_DIR"
        cp -R "$WORK"/icons/. "$ICON_DIR/"
        chmod -R a+rX "$ICON_DIR"
        # Lets "make uninstall" tell this copy from one installed otherwise.
        : > "$ICON_DIR/.installed-by-noco"
        if has gtk-update-icon-cache; then
            gtk-update-icon-cache -qtf "$ICON_DIR" || true
        fi
        echo "Installed AdwaitaLegacy in $ICON_DIR."
    fi
done

exit "$failed"
