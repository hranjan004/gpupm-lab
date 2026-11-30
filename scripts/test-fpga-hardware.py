#!/usr/bin/env python3
"""Explicit hardware test: changes modeled controller state, never programs flash."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import statistics
import sys
import threading
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'dashboard'))
from backends import SerialFPGA

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--port', required=True)
p.add_argument('--output', required=True)
p.add_argument('--bitstream', default='build/fpga/gpupm.bin')
args = p.parse_args()
report = dict(started=datetime.now(timezone.utc).isoformat(), port=args.port,
              bitstream_sha256=hashlib.sha256((ROOT/args.bitstream).read_bytes()).hexdigest(),
              tests=[], limitations=['MHz, mV, temperature and watts are modeled registers.',
              'Latency includes host, USB, UART and polling; not FPGA-only latency.',
              'Concurrency serialized by host lock; no physical IRQ line or Linux module involved.',
              'LEDs and physical button not visually/manually verified.'])
b = None

def check(name, fn):
    start = time.perf_counter()
    try:
        detail = fn()
        report['tests'].append(dict(name=name, passed=True, seconds=time.perf_counter()-start, detail=detail))
        print('PASS', name, flush=True)
    except Exception as exc:
        report['tests'].append(dict(name=name, passed=False, error=repr(exc)))
        raise

def eq(actual, expected):
    if actual != expected:
        raise AssertionError(f'{actual!r} != {expected!r}')

def recover():
    for reg, val in [(24,2),(52,0),(16,40000),(12,250),(4,3)]:
        eq(b.set(reg,val),0)
    eq(b.read(8),3)

def pairs():
    for source in range(4):
        for target in range(4):
            eq(b.set(4,source),0)
            eq(b.set(4,target),0)
            eq((b.read(8),b.read(40),b.read(44)),
               (target,[1500,1000,600,300][target],[950,850,750,650][target]))
    return {'pairs':16}

def invalid():
    for reg,val in [(4,4),(12,34),(16,125001),(52,8),(32,4),(0,0)]:
        before=b.read(reg)
        eq(b.set(reg,val),1)
        eq(b.read(reg),before)
    return {'invalid_writes':6}

def protections():
    eq(b.set(4,0),0)
    eq(b.set(12,70),0)
    eq(b.read(8),3)
    eq(b.set(4,0),3)
    eq(b.set(12,250),0)
    eq(b.set(16,85000),0)
    eq(b.set(4,0),4)
    eq(b.set(16,40000),0)
    eq(b.set(4,0),0)
    eq(b.set(16,95000),0)
    eq(b.read(8),3)
    eq(b.read(20),12)
    recover()

def faults():
    eq(b.set(52,2),0)
    eq(b.set(4,0),5)
    eq(b.read(8),3)
    recover()
    eq(b.set(52,1),0)
    start=time.perf_counter()
    eq(b.set(4,0),6)
    elapsed=(time.perf_counter()-start)*1000
    eq(b.read(8),3)
    recover()
    eq(b.set(52,4),0)
    eq(b.set(4,0),0)
    recover()
    return {'stall_abort_host_ms':elapsed, 'drop_irq':'polled completion succeeds'}

def irq_busy():
    eq(b.set(52,1),0)
    eq(b.exchange(1,4,0)[0],0)
    eq(b.exchange(1,24,1)[0],0)
    eq(b.read(20),1)
    eq(b.exchange(1,4,2)[0],2)
    eq(b.exchange(1,12,200)[0],2)
    eq(b.exchange(1,24,1)[0],2)
    eq(b.exchange(1,24,2)[0],0)
    eq(b.read(28)&2,2)
    eq(b.exchange(1,28,3)[0],0)
    eq(b.read(28),0)
    recover()
    eq(b.exchange(1,4,0)[0],0)
    eq(b.exchange(1,24,1)[0],0)
    deadline=time.monotonic()+1
    while b.read(20)&1:
        if time.monotonic()>deadline: raise TimeoutError('raw completion')
    eq(b.read(28)&1,1)
    eq(b.exchange(1,28,3)[0],0)
    eq(b.read(28),0)
    recover()

def benchmark():
    values=[]
    for i in range(200):
        start=time.perf_counter()
        eq(b.set(4,0 if i%2==0 else 3),0)
        values.append((time.perf_counter()-start)*1000)
    ordered=sorted(values)
    return dict(count=len(values), mean_ms=statistics.mean(values),p50_ms=ordered[99],
                p95_ms=ordered[189],p99_ms=ordered[197],max_ms=max(values),samples_ms=values)

def stress():
    lock=threading.Lock()
    def run(i):
        with lock:
            target=i%4
            eq(b.set(4,target),0)
            eq(b.read(8),target)
    with ThreadPoolExecutor(max_workers=8) as pool:
        list(pool.map(run,range(400)))
    return dict(clients=8, transitions=400, errors=0)

try:
    b=SerialFPGA(args.port)
    report['initial']=b.snapshot()
    check('safe recovery',recover)
    check('all state pairs and committed frequency/voltage',pairs)
    check('invalid writes preserve registers',invalid)
    check('power cap and thermal protection',protections)
    check('failure, stall deadline, drop-IRQ and recovery',faults)
    check('busy rejection and IRQ latch acknowledgement',irq_busy)
    check('200 alternating transition latency samples',benchmark)
    check('8-client concurrent transition stress',stress)
except Exception as exc:
    report['error']=repr(exc)
finally:
    if b:
        try:
            recover()
            report['final']=b.snapshot()
        except Exception as exc:
            report['cleanup_error']=repr(exc)
        b.close()
    report['finished']=datetime.now(timezone.utc).isoformat()
    report['passed']=not report.get('error') and not report.get('cleanup_error')
    Path(args.output).parent.mkdir(parents=True,exist_ok=True)
    Path(args.output).write_text(json.dumps(report,indent=2)+'\n')
if not report['passed']:
    sys.exit(1)
