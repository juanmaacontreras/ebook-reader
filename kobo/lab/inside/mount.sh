#!/bin/sh
# mount and umount of the emulator: the user partition stays where it is.
case "$*" in *"/mnt/onboard"*|*mmcblk*) echo "$0 $*" >> /state/mounts.log; exit 0;; esac
exec /bin/busybox ${0##*/} "$@"
