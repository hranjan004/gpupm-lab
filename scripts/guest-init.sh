#!/bin/sh
export PATH=/bin
mount -t devtmpfs devtmpfs /dev
mount -t proc proc /proc
mount -t sysfs sysfs /sys
if /guest-test.sh; then
 echo GPUPM_GUEST_PASS
else
 echo GPUPM_GUEST_FAIL
fi
dmesg | grep -E 'BUG:|WARNING:|Oops:|KASAN:|Kernel panic' && echo GPUPM_KERNEL_DIAGNOSTIC
poweroff -f
