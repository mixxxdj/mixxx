#!/bin/sh
# Install the Mixxx USB controller udev rule.
# The rule content is passed as the first argument so root does not need
# to read the AppImage or Flatpak mount.
set -eu
PATH=/usr/sbin:/usr/bin:/sbin:/bin
export PATH
umask 022
[ "$(id -u)" -eq 0 ] || exit 20
case "${1-}" in
  "# This udev rule allows Mixxx"*) ;;
  *) exit 29 ;;
esac
case "${2-}" in
  ""|*/*|.*) exit 30 ;;
esac
destdir=/etc/udev/rules.d
dest=$destdir/$2
[ -d "$destdir" ] || mkdir -p "$destdir" || exit 21
[ -d "$dest" ] && exit 24
tmp=$(mktemp "$destdir/.mixxx-usb-uaccess.XXXXXX") || exit 22
trap 'rm -f "$tmp"' 0 1 2 15
printf '%s' "$1" > "$tmp" || exit 23
chmod 0644 "$tmp" || exit 23
chown 0:0 "$tmp" || exit 23
mv -f "$tmp" "$dest" || exit 25
udevadm_bin=
for p in /usr/bin/udevadm /bin/udevadm /usr/sbin/udevadm /sbin/udevadm; do
  [ -x "$p" ] && { udevadm_bin=$p; break; }
done
if [ -n "$udevadm_bin" ]; then
  "$udevadm_bin" control --reload-rules >/dev/null 2>&1 || true
  "$udevadm_bin" trigger --action=change --subsystem-match=usb --subsystem-match=hidraw >/dev/null 2>&1 || true
fi
exit 0
