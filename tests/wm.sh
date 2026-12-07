#!/bin/bash
# Tests for noco-wm, run against a virtual X server.
#
#   tests/wm.sh [PATH_TO_NOCO_WM]        (default: wm/noco-wm)
#
# Needs Xvfb, xdotool, xwininfo, xprop and a C compiler. Build the window
# manager with AddressSanitizer to also catch memory errors:
#   CFLAGS="-g -fsanitize=address" LDFLAGS="-fsanitize=address" make -C wm
#
# Geometry below assumes the default configuration (title bar 28, frame
# margin 6, resize padding 6), which the script enforces by running with an
# empty home directory.

set -u

WM=${1:-wm/noco-wm}
DISPLAY_NUM=${NOCO_TEST_DISPLAY:-99}
WORK=$(mktemp -d)
FAILURES=0
PIDS=()

export DISPLAY=":$DISPLAY_NUM"
export HOME="$WORK/home"
export XDG_CONFIG_HOME="$WORK/config"
export ASAN_OPTIONS=detect_leaks=0
mkdir -p "$HOME" "$XDG_CONFIG_HOME"

# shellcheck disable=SC2317  # invoked through the EXIT trap
cleanup() {
    for pid in "${PIDS[@]}"; do kill "$pid" 2>/dev/null; done
    wait 2>/dev/null
    rm -rf "$WORK"
}
trap cleanup EXIT

check() {
    if [ "$2" = "yes" ]; then
        echo "ok      $1"
    else
        echo "FAILED  $1"
        FAILURES=$((FAILURES + 1))
    fi
}

yesno() { if "$@"; then echo yes; else echo no; fi; }

start_client() {   # start_client NAME X Y SECONDS [extra test-client options]
    local name=$1 x=$2 y=$3 seconds=$4
    shift 4
    "$WORK/test-client" "$@" "$x" "$y" "$seconds" > "$WORK/$name.id" &
    PIDS+=($!)
    LAST_CLIENT_PID=$!
    for _ in $(seq 1 100); do [ -s "$WORK/$name.id" ] && break; sleep 0.05; done
    sleep 0.5
}

window_id() { cat "$WORK/$1.id"; }

# Prints "x y width height" of a window's content area in screen coordinates.
geometry() {
    xwininfo -id "$1" | awk '
        /Absolute upper-left X/ {x = $4}
        /Absolute upper-left Y/ {y = $4}
        /Width:/                {w = $2}
        /Height:/               {h = $2}
        END {print x, y, w, h}'
}

# Number of mapped 2-pixel-wide windows: the drag outline.
visible_outline_windows() {
    local count=0 id
    for id in $(xwininfo -root -tree | grep -E " 2x[0-9]+\+| [0-9]+x2\+" | awk '{print $1}'); do
        xwininfo -id "$id" | grep -q IsViewable && count=$((count + 1))
    done
    echo "$count"
}

drag() {   # drag FROM_X FROM_Y TO_X TO_Y   (moves in a few steps)
    xdotool mousemove "$1" "$2"; sleep 0.2
    xdotool mousedown 1; sleep 0.2
    for step in 1 2 3 4 5; do
        xdotool mousemove $(( $1 + ($3 - $1) * step / 5 )) $(( $2 + ($4 - $2) * step / 5 ))
        sleep 0.05
    done
    sleep 0.1
}

wm_alive() { kill -0 "$WM_PID" 2>/dev/null; }

gcc -o "$WORK/test-client" "$(dirname "$0")/test-client.c" -lX11 || exit 2
gcc -o "$WORK/screen-hash" "$(dirname "$0")/screen-hash.c" -lX11 || exit 2

Xvfb "$DISPLAY" -screen 0 1024x768x24 >/dev/null 2>&1 &
XVFB_PID=$!
PIDS+=("$XVFB_PID")
# Wait until the server accepts connections. A fixed sleep is too short on a
# slow or busy machine, and every test then fails with "cannot open display".
for _ in $(seq 1 200); do
    xprop -root >/dev/null 2>&1 && break
    kill -0 "$XVFB_PID" 2>/dev/null || break
    sleep 0.05
done
if ! xprop -root >/dev/null 2>&1; then
    echo "tests/wm.sh: Xvfb did not start on $DISPLAY" >&2
    exit 2
fi

"$WM" 2> "$WORK/wm.log" &
WM_PID=$!
PIDS+=("$WM_PID")
# The window manager publishes the wallpaper just before it starts handling
# events, so wait for that.
for _ in $(seq 1 400); do xprop -root _XROOTPMAP_ID 2>/dev/null | grep -q "0x" && break; sleep 0.05; done
sleep 0.5

echo "# hostile client"
start_client hostile 10 10 3 -b
check "survives a window type property with the wrong format" "$(yesno wm_alive)"
kill "$LAST_CLIENT_PID" 2>/dev/null

echo "# placement"
# A window that does not ask for a position opens centered. The work area is
# the whole 1024x768 screen; the frame adds 12 to the width and 34 to the height.
start_client centered 0 0 30 -n
read -r cx cy cw ch <<< "$(geometry "$(window_id centered)")"
check "a window without a position request opens centered" \
    "$(yesno test "$cx,$cy" = "$(( (1024 - (cw + 12)) / 2 + 6 )),$(( (768 - (ch + 34)) / 2 + 28 ))")"
kill "$LAST_CLIENT_PID" 2>/dev/null

start_client huge 0 0 30 -n -s 3000x2000
read -r _ _ hw hh <<< "$(geometry "$(window_id huge)")"
# 80 percent of the screen, minus the frame
check "an oversized window is cut down to 80 percent of the screen" \
    "$(yesno test "$hw,$hh" = "$((1024 * 80 / 100 - 12)),$((768 * 80 / 100 - 34))")"
kill "$LAST_CLIENT_PID" 2>/dev/null
sleep 0.5

echo "# focus"
start_client c 500 400 60
start_client a 100 100 60 -c "$WORK/click-a"
A_PID=$LAST_CLIENT_PID
start_client b 500 100 60 -c "$WORK/click-b"
A=$(window_id a); B=$(window_id b)

read -r bx by bw bh <<< "$(geometry "$B")"
xdotool windowfocus "$A"; sleep 0.2
xdotool mousemove $((bx + bw / 2)) $((by + bh / 2)) click 1; sleep 0.3
check "clicking inside a window focuses it" "$(yesno test "$(xdotool getwindowfocus)" = "$B")"
check "the click still reaches the application" "$(yesno test -s "$WORK/click-b")"

read -r ax ay aw ah <<< "$(geometry "$A")"
xdotool mousemove $((ax + aw / 2)) $((ay + ah / 2)) click 1; sleep 0.3
check "focus moves to the next window clicked" "$(yesno test "$(xdotool getwindowfocus)" = "$A")"

echo "# moving"
read -r x0 y0 w0 h0 <<< "$(geometry "$A")"
drag $((x0 + 50)) $((y0 - 14)) $((x0 + 150)) $((y0 + 86))
check "an outline is shown while dragging" "$(yesno test "$(visible_outline_windows)" -eq 4)"
xdotool mouseup 1; sleep 0.3
check "no outline is left behind after the drop" "$(yesno test "$(visible_outline_windows)" -eq 0)"
read -r x1 y1 w1 h1 <<< "$(geometry "$A")"
check "the window moved by the dragged distance" "$(yesno test "$x1,$y1,$w1,$h1" = "$((x0 + 100)),$((y0 + 100)),$w0,$h0")"

echo "# resizing"
fx=$((x1 - 12)); fy=$((y1 - 34))
drag $((fx + 100)) $((fy + 3)) $((fx + 100)) $((fy - 27))
xdotool mouseup 1; sleep 0.3
read -r x2 y2 w2 h2 <<< "$(geometry "$A")"
check "the top edge resizes upwards" "$(yesno test "$x2,$y2,$w2,$h2" = "$x1,$((y1 - 30)),$w1,$((h1 + 30))")"

# Grab the bottom right corner from 4 pixels outside the right edge and 20
# pixels above the bottom edge.
rx=$((fx + w2 + 24 - 4)); by=$((y2 - 34 + h2 + 46 - 20))
drag "$rx" "$by" $((rx + 40)) $((by + 40))
xdotool mouseup 1; sleep 0.3
read -r _ _ w3 h3 <<< "$(geometry "$A")"
check "the bottom right corner resizes both ways" "$(yesno test "$w3,$h3" = "$((w2 + 40)),$((h2 + 40))")"

echo "# drawing"
# Sweep the drag outline across a window that is not involved and back. The
# window's title bar, with its buttons, must look exactly as before.
read -r tx ty tw _ <<< "$(geometry "$(window_id c)")"
before=$("$WORK/screen-hash" $((tx - 6)) $((ty - 28)) $((tw + 12)) 28)
read -r sx sy _ _ <<< "$(geometry "$A")"
drag $((sx + 50)) $((sy - 14)) $((tx + 50)) $((ty - 14))
xdotool mousemove $((sx + 50)) $((sy - 14)); sleep 0.2
xdotool mouseup 1; sleep 0.4
after=$("$WORK/screen-hash" $((tx - 6)) $((ty - 28)) $((tw + 12)) 28)
check "a window the outline passed over is left intact" "$(yesno test "$before" = "$after")"

echo "# window closing during a drag"
read -r x4 y4 _ _ <<< "$(geometry "$A")"
drag $((x4 + 40)) $((y4 - 14)) $((x4 + 60)) $((y4 - 4))
kill "$A_PID" 2>/dev/null
sleep 0.5
xdotool mousemove 600 400; sleep 0.2
xdotool mouseup 1; sleep 0.3
check "survives its window closing mid-drag" "$(yesno wm_alive)"
check "no outline is left behind" "$(yesno test "$(visible_outline_windows)" -eq 0)"

if ! wm_alive; then
    echo "--- noco-wm log"
    head -30 "$WORK/wm.log"
fi

if [ "$FAILURES" -eq 0 ]; then echo "all tests passed"; else echo "$FAILURES test(s) failed"; fi
exit "$FAILURES"
