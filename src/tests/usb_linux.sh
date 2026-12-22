#!/bin/sh
# Prints through /dev/usb/lp0. Needs root and usbip. Usage: xvfb-run dbus-run-session sh src/tests/usb_linux.sh
set -eu
export LC_ALL=C.UTF-8 HOME="$PWD/build/usb" XDG_CONFIG_HOME="$PWD/build/usb"
rm -rf "$HOME"
mkdir -p "$HOME/virtual-bill"
printf '[app]\nautosave=1\n[1]\nname=Usb\nport=9100\nusb=1\nallow=driver\n' > "$HOME/virtual-bill/profiles.ini"
modprobe usblp
wait_for() { for _ in $(seq 150); do sh -c "$1" >/dev/null 2>&1 && return; sleep 0.1; done; echo "failed: $1"; usbip port; dmesg | tail -20; exit 1; }

./virtual-bill &
wait_for 'test -c /dev/usb/lp0'
cat /sys/class/usbmisc/lp0/device/ieee1284_id
exec 3<>/dev/usb/lp0
printf '\033@printed over USB\n\020\004\001' >&3
[ "$(timeout 5 head -c1 <&3 | od -An -tx1 | tr -d ' ')" = 16 ]
exec 3>&-
wait_for 'ls "$HOME/Pictures/Virtual Bill/Usb/"*.png'

[ -z "$(printf '\020\004\001' | nc -N -w 5 127.0.0.1 9100)" ] # root is not CUPS
[ "$(printf '\020\004\001' | setpriv --reuid lp --clear-groups nc -N -w 5 127.0.0.1 9100 | od -An -tx1 | tr -d ' ')" = 16 ]

pkill -x virtual-bill
wait_for '! test -e /dev/usb/lp0'
echo "USB OK"
