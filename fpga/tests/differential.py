#!/usr/bin/env python3
"""Compare the synthesized-source RTL against the existing C reference per operation."""
import os
from pathlib import Path
import random
import shlex
import subprocess
ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / 'build/fpga'
BUILD.mkdir(parents=True, exist_ok=True)
ops = []
def w(a, v): ops.append((0, a, v))
def ticks(n=4): ops.extend([(1, 0, 0)] * n)
def go(p): w(4, p); w(24, 1); ticks()
for a in range(4):
    for b in range(4): go(a); go(b)
# Forced faults, loss of IRQ, masking, abort and thermal change while busy.
for fault in [1, 2, 4, 0]:
    w(52, fault); w(4, 0); w(24, 1); ticks(); w(24, 2); w(52, 0)
go(3); w(4, 0); w(24, 1); ticks(1); w(16, 95000); ticks()
w(16, 40000); go(0); w(12, 35); w(4, 0); w(24, 1)
w(12, 250); w(32, 0); go(0); w(32, 3); w(28, 3)
# Width optimization must reject high bits before narrowing a writable field.
for address, bits, low in [(4,2,1),(12,8,35),(16,17,40000),(32,2,3),(52,3,0)]:
    w(24,2)  # leave the controller idle before each validation check
    for bit in range(bits,32):
        w(address,(1<<bit)|low)
    w(address,low)
rng = random.Random(1947)
for _ in range(5000):
    a = rng.choice([4, 12, 16, 24, 28, 32, 52, 0, 3, 56, 255])
    v = rng.choice([0,1,2,3,4,7,8,34,35,70,125,200,250,251,
                    84999,85000,94999,95000,125000,125001,0xffffffff])
    if rng.random() < .35: ticks(1)
    else: w(a, v)
inputs = ''.join(f'{op} {a:x} {v:x}\n' for op,a,v in ops)
subprocess.run([*shlex.split(os.environ.get('CC', 'cc')), '-std=c11', '-Wall', '-Wextra',
                '-Werror', '-Iinclude', 'fpga/tests/reference.c', 'core/pm_model.c',
                '-o', str(BUILD/'reference')], cwd=ROOT, check=True)
result = subprocess.run([str(BUILD/'reference')], input=inputs, text=True,
                        capture_output=True, check=True)
(BUILD/'vectors.hex').write_text(result.stdout)
subprocess.run(['iverilog', '-g2012', '-s', 'tb_core', '-o', str(BUILD/'tb_core'),
                'rtl/pm_core.v', 'tests/tb_core.v'], cwd=ROOT/'fpga', check=True)
subprocess.run(['vvp', str(BUILD/'tb_core')], cwd=ROOT/'fpga', check=True)
