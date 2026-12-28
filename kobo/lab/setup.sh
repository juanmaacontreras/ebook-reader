#!/bin/bash
# Gets what the simulated Kobo needs into $ATRIL_LAB (by default ~/.cache/atril-kobo): 2 GB, all of it from its owners' sites
# and with its sum checked. Nothing is installed in the system, and nothing of it may go in this repo.
set -e
HERE=$(dirname "$(readlink -f "$0")"); export ATRIL_LAB=${ATRIL_LAB:-$HOME/.cache/atril-kobo}; mkdir -p "$ATRIL_LAB/dl"; cd "$ATRIL_LAB"
get() { [ -f "dl/$1" ] || { echo "getting $1"; curl -fsSL "${@:4}" -o "dl/$1.part" "$3"; mv "dl/$1.part" "dl/$1"; }; echo "$2  dl/$1" | sha256sum -c --quiet -; }
for c in bwrap dbus-daemon unshare nsenter ip sqlite3 curl unzip zstd; do command -v $c > /dev/null || { echo "missing: $c"; exit 1; }; done
python3 -c 'import dbus, gi' || { echo "missing: python-dbus, python-gobject"; exit 1; }

# The Kobo's own system (Clara BW, 4.46.23852) and its Spanish dictionary
get firmware.zip a6eb07598267edd7638b50e4631bd0c470adfb0da0662329533c9f1ee0790159 https://ereaderfiles.kobo.com/firmwares/kobo12/Oct2026/kobo-update-4.46.23852.zip
get dicthtml-es.zip dd19ffb5f1e47179e99e60a5107d14ddbd774fa6bfd56b47c8a33386ee648a40 https://ereaderfiles.kobo.com/ereader/dictionaries/v3/dicthtml-es.zip
[ -d rootfs/usr ] || { mkdir -p rootfs.new; unzip -p dl/firmware.zip KoboRoot.tgz | tar xz -C rootfs.new --no-same-owner; mkdir -p rootfs.new/mnt/onboard; mv -T rootfs.new rootfs; }

# What runs its ARM programs here
get qemu.tar.zst 7779b28767eba110feba93f430902ead369081efd44afe6f56c2e243a4ee7bb7 https://archive.archlinux.org/packages/q/qemu-user-static/qemu-user-static-11.2.0-1-x86_64.pkg.tar.zst
[ -x qemu ] || { tar xf dl/qemu.tar.zst -O usr/bin/qemu-arm-static > qemu.new; chmod +x qemu.new; mv qemu.new qemu; }

# NickelTC, the toolchain with the Kobo's Qt: its container image, without a container program
if [ ! -d tc/tc ]; then
  T=$(curl -fsS "https://ghcr.io/token?scope=repository:pgaskin/nickeltc:pull" | sed 's/.*"token":"\([^"]*\)".*/\1/'); mkdir -p tc.new
  for d in bb79b6b2107fea8e8a47133a660b78e3a546998fcf0427be39ac9a0af4a97e90 48bc78334e84b5a0e952109d83249e113acd5695d55cc40d356872ba725558d2 862464e9e2622637c11fb49c036a98e99998c1328b130422a1dea6d4b45c9e21; do
    get "tc-${d:0:8}.tgz" $d https://ghcr.io/v2/pgaskin/nickeltc/blobs/sha256:$d -H "Authorization: Bearer $T"; tar xzf "dl/tc-${d:0:8}.tgz" -C tc.new --no-same-owner --exclude 'dev/*'
  done; mkdir -p tc.new/src; mv -T tc.new tc
fi

# For the pretend Atril, which is the real function over a database in memory
get deno.zip fd4f6abc1b6a134fa9a4dba56519f1631f44c88e04e4e3e9a8ff5975dfa66e1a https://github.com/denoland/deno/releases/download/v2.5.6/deno-x86_64-unknown-linux-gnu.zip
[ -x deno ] || unzip -qo dl/deno.zip deno

python3 "$HERE/kobo.py" build
python3 "$HERE/kobo.py" first
echo "ready: $ATRIL_LAB"
