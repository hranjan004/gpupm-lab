#!/bin/sh
set -eu
cd /src
mkdir -p build/guest build/module/kernel build/module/core build/module/include
cp kernel/Makefile kernel/pm_driver.c kernel/model.c build/module/kernel/
cp core/pm_model.c build/module/core/
cp include/pm_model.h build/module/include/
KDIR=$(find /usr/src -maxdepth 1 -type d -name 'linux-headers-*-arm64' | sort -V | tail -1)
test -n "$KDIR"
make -C "$KDIR" M=/src/build/module/kernel W=1 KCFLAGS=-Werror modules
cc -static -O2 -g -std=c11 -Wall -Wextra -Werror -Wpedantic -Iinclude -Iuserspace \
 userspace/pmctl.c userspace/emulator.c core/pm_model.c -pthread -o build/guest/pmctl
cc -static -O2 -g -std=c11 -Wall -Wextra -Werror -Wpedantic -Iinclude -Iuserspace \
 tests/test_model.c userspace/emulator.c core/pm_model.c -pthread -o build/guest/test_model
build/guest/test_model
ROOT=/src/build/guest/rootfs
rm -rf "$ROOT"
mkdir -p "$ROOT/bin" "$ROOT/dev" "$ROOT/proc" "$ROOT/sys" "$ROOT/tmp"
cp /bin/busybox "$ROOT/bin/"
for app in sh mount insmod rmmod cat echo grep sleep poweroff dmesg seq; do ln -s busybox "$ROOT/bin/$app"; done
cp build/guest/pmctl build/guest/test_model build/module/kernel/gpupm.ko "$ROOT/"
cp tests/guest-test.sh "$ROOT/guest-test.sh"
cp scripts/guest-init.sh "$ROOT/init"
chmod +x "$ROOT/init" "$ROOT/guest-test.sh"
(cd "$ROOT" && find . -print0 | cpio --null -o --format=newc 2>/dev/null | gzip -n > /src/build/guest/initramfs.cpio.gz)
VERSION=${KDIR##*/linux-headers-}
cp "/boot/vmlinuz-$VERSION" build/guest/Image
{ echo "kernel=$VERSION"; cc --version | head -1; dpkg-query -W "linux-image-$VERSION" "linux-headers-$VERSION"; } > build/guest/build-info.txt
sha256sum build/guest/Image build/guest/initramfs.cpio.gz build/module/kernel/gpupm.ko >> build/guest/build-info.txt
cat build/guest/build-info.txt
