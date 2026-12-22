#!/bin/sh
# Runs the real app on a virtual display. Usage: xvfb-run dbus-run-session sh src/tests/linux_smoke.sh
set -eu
export LC_ALL=C.UTF-8
export HOME="$PWD/build/smoke" XDG_CONFIG_HOME="$PWD/build/smoke"
rm -rf "$XDG_CONFIG_HOME"
mkdir -p "$XDG_CONFIG_HOME/virtual-bill"
printf '[app]\nautosave=1\n[1]\nname=Front\nport=9100\n[2]\nname=Bếp\nport=9101\npaper=58\n' > "$XDG_CONFIG_HOME/virtual-bill/profiles.ini"

wait_for() { # port
    for _ in $(seq 50); do ss -ltn | grep -q ":$1 " && return; sleep 0.1; done
    echo "port $1 is not open"; exit 1
}
wait_count() { # processes, one that hands over needs a moment to exit
    for _ in $(seq 50); do [ "$(pgrep -cx virtual-bill)" = "$1" ] && return; sleep 0.1; done
    echo "expected $1 processes"; pgrep -ax virtual-bill; exit 1
}
job() { printf '\033@\033a\001\035!\021COFFEE HOUSE\n\035!\000\033t\0641258: Ph\362\n\033a\000Espresso            5.00\n\035k\111\010{BINV-12\035(k\003\0001C\006\035(k\010\0001P0hello\035(k\003\0001Q0\n\035VB\020'; }

./virtual-bill &
wait_for 9100
wait_for 9101
job | nc -N 127.0.0.1 9100
job | nc -N 127.0.0.1 9101
[ "$(printf '\020\004\001' | nc -N 127.0.0.1 9100 | od -An -tx1 | tr -d ' ')" = 16 ]
sleep 3
one=$(xdotool search --name '^Front$' | tail -1)
two=$(xdotool search --name '^Bếp$' | tail -1)
[ -n "$one" ] && [ -n "$two" ] # import waits for a click without a window
import -window "$one" build/linux-front.png
import -window "$two" build/linux-kitchen.png
[ "$(identify -format %w "$HOME/Pictures/Virtual Bill/Front/"*.png)" = 608 ]
[ "$(identify -format %w "$HOME/Pictures/Virtual Bill/Bếp/"*.png)" = 416 ]

./virtual-bill # everything is open already, must hand over and exit
wait_count 2

# clone through the menu: the menu button is 28px from the right edge
eval "$(xdotool getwindowgeometry --shell "$one")"
xdotool mousemove $((X + WIDTH - 28)) $((Y + 23)) click 1
sleep 1
import -window root build/linux-menu.png
xdotool key Down Down Down Return
sleep 1
import -window root build/linux-clone.png
xdotool key Return
wait_for 9102
wait_count 3

# the language changes in open windows
sed -i 's/^\[app\]$/[app]\nlanguage=vi/' "$XDG_CONFIG_HOME/virtual-bill/profiles.ini"
sleep 2
import -window root build/linux-vietnamese.png
pkill -x virtual-bill
echo "smoke OK"
