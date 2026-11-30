#!/usr/bin/env python3
"""Boot a disposable ARM64 guest and require an explicit successful test result."""
import argparse
import pathlib
import shutil
import subprocess
import sys
p = argparse.ArgumentParser()
p.add_argument('--timeout', type=int, default=180)
p.add_argument('--accel', choices=['tcg', 'hvf', 'kvm'], default='tcg')
a = p.parse_args()
root = pathlib.Path(__file__).resolve().parents[1]
qemu = shutil.which('qemu-system-aarch64')
if not qemu:
    sys.exit('Install qemu-system-aarch64; see README.')
guest = root / 'build/guest'
cmd = [qemu, '-machine', 'virt', '-accel', a.accel, '-cpu',
       'cortex-a72' if a.accel == 'tcg' else 'host', '-smp', '2',
       '-m', '512', '-nographic', '-no-reboot', '-net', 'none',
       '-kernel', str(guest / 'Image'), '-initrd', str(guest / 'initramfs.cpio.gz'),
       '-append', 'console=ttyAMA0 rdinit=/init panic=-1 loglevel=4']
try:
    result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            timeout=a.timeout)
    output = result.stdout.decode(errors='replace')
except subprocess.TimeoutExpired as exc:
    output = (exc.stdout or b'').decode(errors='replace')
    (guest / 'console.log').write_text(output)
    print(output)
    sys.exit('QEMU timed out; console saved to build/guest/console.log')
(guest / 'console.log').write_text(output)
print(output)
bad = ('GPUPM_GUEST_FAIL', 'GPUPM_KERNEL_DIAGNOSTIC', 'Kernel panic', 'Oops:', 'BUG:')
if result.returncode or 'GPUPM_GUEST_PASS' not in output or any(x in output for x in bad):
    sys.exit('Guest validation failed; see build/guest/console.log')
print('Verified guest success and clean kernel diagnostic scan.')
