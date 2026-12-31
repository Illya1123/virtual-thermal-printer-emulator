#!/bin/sh
# Builds the .deb, installs it and prints through CUPS. Run it as root in a throwaway Debian or Ubuntu container:
#   docker run --rm -v "$PWD:/src" -w /src debian:12 sh src/tests/linux_package.sh
set -eu
export LC_ALL=C.UTF-8
fail() { echo "FAILED: $*"; exit 1; }
wait_for() { for _ in $(seq 100); do sh -c "$1" >/dev/null 2>&1 && return; sleep 0.1; done; fail "$1"; }

if [ "$(id -u)" = 0 ]; then
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -q >/dev/null
    apt-get install -yq --no-install-recommends gcc libc6-dev make pkg-config libgtk-3-dev fonts-dejavu-core >/dev/null
    make test
    make dist deb
    apt-get install -yq --no-install-recommends ./dist/*.deb >/dev/null
    apt-get install -yq --no-install-recommends cups cups-client xvfb xauth dbus dbus-x11 openbox wmctrl xdotool x11-utils \
        imagemagick iproute2 procps weston desktop-file-utils libgtk-3-bin >/dev/null
    desktop-file-validate /usr/share/applications/virtual-bill.desktop
    cupsd
    wait_for 'lpstat -r | grep -q "is running"'
    lpadmin -p Bill -E -v socket://127.0.0.1:9100 -m raw 2>/dev/null
    useradd -m tester
    mkdir -p build/package
    chown tester build/package
    su tester -c "xvfb-run -a -s '-screen 0 1600x1000x24' dbus-run-session sh $0"
    apt-get remove -yq virtual-bill >/dev/null
    [ ! -e /usr/bin/virtual-bill ] || fail 'not removed'
    echo "package OK: $(. /etc/os-release; echo "$PRETTY_NAME")"
    exit
fi

size() {
    eval "$(xdotool getwindowgeometry --shell "$w")"
    echo "$1: ${WIDTH}x$HEIGHT"
    [ "$HEIGHT" = $((WIDTH * 2)) ] || fail "$1: not a phone shape"
}
state() { xprop -id "$w" _NET_WM_STATE; }

settings="$HOME/.config/virtual-bill/profiles.ini"
mkdir -p "$(dirname "$settings")"
printf '[app]\nautosave=1\n[1]\nname=Shop\nport=9100\nallow=driver\n' > "$settings"
openbox &
gtk-launch virtual-bill # as from the application menu
wait_for 'xdotool search --name "^Shop$"'
w=$(xdotool search --name '^Shop$' | tail -1)
sleep 1
size start

printf '\033@CUPS\n\035VB\020' | lp -d Bill -o raw
wait_for 'ls "$HOME/Pictures/Virtual Bill/Shop/"*.png' # allow=driver lets CUPS in
answer=$(timeout 5 bash -c 'exec 3<>/dev/tcp/127.0.0.1/9100; printf "\020\004\001" >&3; head -c1 <&3' 2>/dev/null || true)
[ -z "$answer" ] || fail 'allow=driver let a program in'

wmctrl -i -r "$w" -b add,maximized_vert,maximized_horz
sleep 1
if state | grep -q MAXIMIZED; then fail maximized; fi
size 'after maximize'
wmctrl -i -r "$w" -b add,fullscreen
sleep 1
if state | grep -q FULLSCREEN; then fail fullscreen; fi
size 'after fullscreen'
wmctrl -i -r "$w" -e 0,-1,-1,900,700
sleep 1
size 'after resize'
[ "$HEIGHT" -le 1000 ] || fail 'larger than the screen'

xdotool windowactivate --sync "$w"
eval "$(xdotool getwindowgeometry --shell "$w")"
xdotool mousemove --window "$w" $((WIDTH - 28)) 23 click 1
sleep 1
import -window root build/package/menu.png
xdotool key Up Up Up Return # "Always on top" is above the two languages
sleep 1
state | grep -q ABOVE || fail 'not on top'
grep -q '^ontop=1' "$settings" || fail 'pin is not saved'
import -window root build/package/desktop.png
pkill -x virtual-bill
wait_for '! ss -ltn | grep -q ":9100 "'

# Wayland, the default session of GNOME and KDE
export XDG_RUNTIME_DIR="$HOME/run"
mkdir -pm 700 "$XDG_RUNTIME_DIR"
weston --backend=headless-backend.so --socket=test --idle-time=0 >/dev/null 2>&1 &
wait_for 'test -S "$XDG_RUNTIME_DIR/test"'
env -u DISPLAY GDK_BACKEND=wayland WAYLAND_DISPLAY=test virtual-bill 2>/dev/null &
wait_for 'ss -ltn | grep -q ":9100 "'
printf '\033@Wayland\n\035VB\020' | lp -d Bill -o raw
wait_for '[ "$(ls "$HOME/Pictures/Virtual Bill/Shop/"*.png | wc -l)" = 2 ]'
pkill -x virtual-bill
echo 'desktop OK'
