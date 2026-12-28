#!/bin/bash
# Root of a private user namespace (kobo.py starts it): the Kobo's files with a layer of its own on top, ARM programs, a network
# of one machine, and into it.
set -e
M=$OVER/merged; mount --make-rprivate /
mount -t binfmt_misc binfmt_misc /proc/sys/fs/binfmt_misc
printf '%s' ':qemu-arm:M::\x7fELF\x01\x01\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x02\x00\x28\x00:\xff\xff\xff\xff\xff\xff\xff\x00\xff\xff\xff\xff\xff\xff\xff\xff\xfe\xff\xff\xff:'$ATRIL_LAB'/qemu:F' > /proc/sys/fs/binfmt_misc/register
mkdir -p $M $OVER/upper $OVER/work
mount -t overlay overlay -o lowerdir=$ATRIL_LAB/rootfs,upperdir=$OVER/upper,workdir=$OVER/work,userxattr $M
mkdir -p $M/dev $M/proc $M/sys $M/vm $M/state $M/tmp $M/var
mount -t tmpfs tmpfs $M/dev
for n in null zero full random urandom tty; do touch $M/dev/$n; mount --bind /dev/$n $M/dev/$n; done
mkdir -p $M/dev/pts $M/dev/shm; mount -t devpts devpts $M/dev/pts -o newinstance,ptmxmode=0666; ln -s pts/ptmx $M/dev/ptmx; ln -s /proc/self/fd $M/dev/fd
mount -t tmpfs tmpfs $M/dev/shm
touch $M/dev/ntx_io                                       # where the light's level goes
mount -t proc proc $M/proc
mount -t sysfs sysfs $M/sys 2>/dev/null || mount --rbind /sys $M/sys
mount --bind $VM $M/vm; mount --bind $STATE $M/state
echo nameserver 192.168.1.50 > $M/etc/resolv.conf
ip link set lo up
ip link add wlan0 type dummy; ip addr add 192.168.1.50/24 dev wlan0; ip link set wlan0 up       # the card that Nickel looks at, and the whole internet (atril.ts)
exec env -i PATH=/sbin:/bin:/usr/sbin:/usr/bin:/usr/lib: HOME=/ TERM=dumb chroot $M /bin/busybox sh /vm/init.sh
