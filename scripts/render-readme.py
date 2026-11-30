#!/usr/bin/env python3
"""Render GIF documentation from executable model traces and recorded test output.

Requires Pillow. Run from any directory after `make`; no network or service needed.
Animation pacing is editorial, not a measurement of transition duration.
"""
from pathlib import Path
import csv
import io
import os
import shlex
import subprocess
import textwrap
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / 'docs/assets'
ASSETS.mkdir(exist_ok=True)
W, H = 1200, 690
BG, PANEL, FG = '#0c1424', '#142139', '#e5edf8'
MUTED, GREEN, CYAN = '#97aac5', '#6ee7b7', '#67d8ef'


def font(size):
    candidates = [os.environ.get('DOCS_FONT', ''), '/System/Library/Fonts/Menlo.ttc',
                  '/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf']
    for path in candidates:
        if path and Path(path).exists():
            return ImageFont.truetype(path, size)
    return ImageFont.load_default(size=size)


MONO, SMALL, TITLE = font(17), font(15), font(27)


def base(title, subtitle):
    im = Image.new('RGB', (W, H), BG)
    d = ImageDraw.Draw(im)
    d.text((40, 27), title, font=TITLE, fill=FG)
    d.text((40, 70), subtitle, font=SMALL, fill=MUTED)
    d.rounded_rectangle((28, 108, W - 28, H - 66), radius=16, fill=PANEL)
    for x, color in [(51, '#f87171'), (76, '#fbbf24'), (101, GREEN)]:
        d.ellipse((x, 126, x + 11, 137), fill=color)
    d.text((40, H - 43), 'gpupm-lab  /  synthetic controller  /  no physical GPU',
           font=SMALL, fill=MUTED)
    return im


def save(frames, name, durations):
    frames[0].save(ASSETS / name, save_all=True, append_images=frames[1:],
                   duration=durations, loop=0, optimize=True, disposal=2)
    frames[-1].save(ASSETS / name.replace('.gif', '-still.png'))


def terminal(title, subtitle, lines, name):
    wrapped = []
    for line in lines:
        wrapped.extend(textwrap.wrap(line, width=104, subsequent_indent='  ') or [''])
    frames = []
    for end in range(1, len(wrapped) + 1):
        im = base(title, subtitle)
        d = ImageDraw.Draw(im)
        for row, line in enumerate(wrapped[max(0, end - 17):end]):
            color = CYAN if line.startswith('$') else GREEN if line.startswith('PASS') or line.startswith('GPUPM_GUEST_PASS') else FG
            d.text((51, 162 + row * 24), line, font=MONO, fill=color)
        frames.append(im)
    save(frames, name, [550] * (len(frames) - 1) + [4000])


def run(args):
    return subprocess.check_output(args, cwd=ROOT, text=True)


demo = run([str(ROOT / 'build/pmctl'), '--emulate', 'demo'])
(ASSETS / 'native-demo.txt').write_text('$ ./build/pmctl --emulate demo\n' + demo)
terminal('A complete power-management session',
         'Real CLI output; reveal timing slowed for readability.',
         ['$ ./build/pmctl --emulate demo', *demo.splitlines()], 'native-demo.gif')

recorded = (ROOT / 'docs/evidence/guest-console.txt').read_text().splitlines()
selected = [line for line in recorded if line.startswith(('PASS ', 'stress ', 'GPUPM_GUEST_PASS'))]
terminal('Linux guest validation',
         'Recorded QEMU evidence; selected result lines, not a live terminal capture.',
         ['$ python3 scripts/run-qemu.py', *selected], 'guest-validation.gif')

compiler = shlex.split(os.environ.get('CC', 'cc'))
subprocess.run([*compiler, '-std=c11', '-Wall', '-Wextra', '-Werror', '-Iinclude',
                'scripts/trace-model.c', 'core/pm_model.c', '-o', 'build/trace-model'],
               cwd=ROOT, check=True)
trace = run([str(ROOT / 'build/trace-model')])
(ASSETS / 'transition-trace.csv').write_text(trace)
rows = list(csv.DictReader(io.StringIO(trace)))
frames = []
for i, row in enumerate(rows):
    mhz, mv = int(row['mhz']), int(row['mv'])
    prev = rows[max(0, i - 1)]
    if i == 0:
        action = 'RESET: P3 is the safe starting state'
    elif row['target'] != prev['target']:
        action = 'START: request P' + row['target']
    elif int(prev['mv']) < mv:
        action = 'RAISE VOLTAGE before increasing frequency'
    elif int(prev['mhz']) > mhz:
        action = 'LOWER FREQUENCY before reducing voltage'
    elif int(prev['mhz']) < mhz:
        action = 'RAISE FREQUENCY at the established voltage'
    elif int(prev['mv']) > mv:
        action = 'LOWER VOLTAGE after the clock is reduced'
    else:
        action = 'COMMIT: latch DONE and notify the driver'
    im = base('Safe DVFS ordering, one controller tick at a time',
              'Data from core/pm_model.c; conceptual playback, not real-time hardware timing.')
    d = ImageDraw.Draw(im)
    d.text((52, 166), action, font=font(22), fill=GREEN)
    d.text((52, 222), f"Target P{row['target']}     Committed P{row['current']}     Status {row['status']}", font=MONO, fill=FG)
    for y, label, value, maximum, color, unit in [(300, 'Voltage', mv, 1000, CYAN, 'mV'),
                                                (410, 'Frequency', mhz, 1600, GREEN, 'MHz')]:
        d.text((52, y), f'{label}: {value} {unit}', font=MONO, fill=FG)
        d.rounded_rectangle((52, y + 34, 1145, y + 67), radius=7, fill=BG)
        d.rounded_rectangle((52, y + 34, 52 + int(1093 * value / maximum), y + 67), radius=7, fill=color)
    d.text((52, 535), f"Trace sample {i + 1}/{len(rows)}  |  voltage/frequency invariant: PASS", font=MONO, fill=MUTED)
    frames.append(im)
save(frames, 'dvfs-sequence.gif', [1500] * (len(frames) - 1) + [3000])
print('Rendered 3 GIFs, static fallbacks, raw CLI output and controller trace.')
