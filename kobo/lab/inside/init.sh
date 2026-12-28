#!/bin/sh
# The first program inside the simulated Kobo: stands in for its hardware, installs packages as its own start does, and starts Nickel.
# From vm/init.sh of NickelInkSync (github.com/dkuester/NickelInkSync, PR 27; its license is in this folder), with the screen,
# the finger, the keys and the network made another way.
#   /vm     this folder and shim.so
#   /state  what the PC sees: hwcfg.img, fb0.raw (the screen), event0 and event1 (keys, finger), bus, onboard/ (the user's files), pkg/ (packages)

mount() { /bin/busybox mount "$@"; }     # from the second start on /bin/mount is the one that only writes down
mkdir -p /tmp /var/lib/dbus /var/run/dbus /var/log /run/dbus; chmod 1777 /tmp

# The hardware's description: brand, board, screen. Nickel also reads the raw disk.
mkdir -p /dev/disk/by-partlabel; ln -sf /state/hwcfg.img /dev/disk/by-partlabel/hwcfg; ln -sf /state/hwcfg.img /dev/mmcblk0p6; ln -sf /state/mmcblk0.img /dev/mmcblk0
mkdir -p /mnt/onboard /mnt/aux; mount --bind /state/onboard /mnt/onboard; mkdir -p /mnt/onboard/.kobo; mount --bind /state/aux /mnt/aux

# A battery at 80 %, not charging.
mount -t tmpfs none /sys/class/power_supply
for bat in battery bd71827_bat; do
    mkdir -p /sys/class/power_supply/$bat; cd /sys/class/power_supply/$bat || exit 1
    echo 80 > capacity; echo 'Not charging' > status; echo 0 > charging; echo 0 > charger_type; echo 0 > time_to_full_now
done
cd /

# Nothing may switch it off, lend its files to a USB port or touch a Wi-Fi card. In this layer: /sbin/reboot is a link to busybox, and
# mounting something over it would replace busybox itself.
for f in /sbin/poweroff /sbin/reboot /sbin/halt /usr/bin/export-usb.sh /usr/sbin/wpa_supplicant /sbin/dhcpcd /usr/libexec/dhcpcd-dbus; do
    if [ -e "$f" ] || [ -L "$f" ]; then rm -f "$f" && cp /vm/stub.sh "$f" && chmod 755 "$f"; fi
done

# Packages, as /etc/init.d/rcS does it: KoboRoot.tgz over /, and the one in .kobo is deleted. The one in pkg stays.
for d in /state/pkg /mnt/onboard/.kobo; do
    [ -f $d/KoboRoot.tgz ] && { echo "installing $d/KoboRoot.tgz"; tar -xzmf $d/KoboRoot.tgz -C / || echo "it failed"; }
done
rm -f /mnt/onboard/.kobo/KoboRoot.tgz

[ -p /tmp/nickel-hardware-status ] || mkfifo /tmp/nickel-hardware-status
ln -sf /state/fb0.raw /dev/fb0
mkdir -p /dev/input; ln -sf /state/event0 /dev/input/event0; ln -sf /state/event1 /dev/input/event1
K=$(readlink /sys/class/input/event0)     # only these two: the keys plugin looks for keyboards in sysfs, which is the PC's
mount -t tmpfs none /sys/class/input && ln -s "$K" /sys/class/input/event0
export QT_QPA_EVDEV_TOUCHSCREEN_PARAMETERS=/dev/input/event1
for f in /bin/mount /bin/umount; do rm -f $f; cp /vm/mount.sh $f; chmod 755 $f; done
syslogd -n -O /state/syslog.txt &

# Nickel takes the device from PLATFORM and PRODUCT: without them it is an old one that reads no battery and switches itself off.
CPU=$(ntx_hwconfig -S 1 -p /dev/mmcblk0p6 CPU); PLATFORM=$CPU-ntx
WIFI=$(ntx_hwconfig -S 1 -p /dev/mmcblk0p6 Wifi); BATTERY=$(ntx_hwconfig -S 1 -p /dev/mmcblk0p6 Battery)
PRODUCT=$(/bin/kobo_config.sh)$(/bin/kobo_config.sh --odm); INTERFACE=wlan0 WIFI_MODULE=wlan_drv_gen4m
export PLATFORM PRODUCT WIFI BATTERY INTERFACE WIFI_MODULE
export NICKEL_HOME=/mnt/onboard/.kobo LD_LIBRARY_PATH=/usr/local/Kobo LANG=en_US.UTF-8
/bin/dbus-uuidgen > /var/lib/dbus/machine-id 2>/dev/null

# One bus for everything, from the PC (wifi.py answers there). Under qemu it hangs when it has to start a service itself: none is left to it.
mkdir -p /tmp/services; mv /usr/share/dbus-1/services/* /tmp/services/ 2>/dev/null
export DBUS_SESSION_BUS_ADDRESS=unix:path=/state/bus DBUS_SYSTEM_BUS_ADDRESS=unix:path=/state/bus
/usr/local/Kobo/fontickel-launcher.sh > /state/fontickel.log 2>&1 &

echo "starting Nickel: $PLATFORM $PRODUCT"
export QT_DEBUG_PLUGINS=0 KOBO_DEBUG_STDOUT=1 LD_PRELOAD=/vm/shim.so VMSHIM_FB_FILE=/state/fb0.raw
exec /usr/local/Kobo/nickel -platform kobo > /state/nickel.log 2>&1     # rcS adds -skipFontLoad: here every letter would be a box
