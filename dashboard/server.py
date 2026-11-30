#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Loopback-only dashboard. Python standard library; controller implementation is C/RTL."""
import argparse
from collections import deque
from concurrent.futures import ThreadPoolExecutor
import json
import mimetypes
import os
from pathlib import Path
import platform
import secrets
import signal
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlsplit
from backends import Native, SerialFPGA, ERRORS

ROOT = Path(__file__).resolve().parent
ACTIONS = {'pstate': (4, 0, 3), 'limit': (12, 35, 250),
           'temperature': (16, 0, 125000), 'fault': (52, 0, 7)}


def host_info():
    data = {'os': platform.system(), 'architecture': platform.machine(),
            'cores': os.cpu_count(), 'memory_gib': None, 'model': None,
            'source': 'Read-only OS telemetry; no Mac power controls'}
    if sys.platform == 'darwin':
        for key, name in [('hw.memsize', 'memory_gib'), ('hw.model', 'model')]:
            try:
                out = subprocess.check_output(['/usr/sbin/sysctl', '-n', key],
                        text=True, stderr=subprocess.DEVNULL, timeout=2).strip()
                data[name] = round(int(out) / 2**30, 1) if name == 'memory_gib' else out
            except (OSError, ValueError, subprocess.SubprocessError):
                pass
    return data


class Lab:
    def __init__(self, backend):
        self.backend = backend
        self.lock = threading.RLock()
        self.job_lock = threading.Lock()
        self.events = deque(maxlen=80)
        self.samples = deque(maxlen=120)
        self.latencies = deque(maxlen=2000)
        self.host = host_info()
        self.token = secrets.token_urlsafe(32)
        self.job = {'running': False, 'kind': None, 'completed': 0, 'total': 0, 'errors': 0}
        self.event_id = 0

    def _event(self, action, value, error, ms):
        self.event_id += 1
        self.events.appendleft(dict(id=self.event_id, time=time.time(), action=action,
                                    value=value, error=error, message=ERRORS.get(error, 'Error'), ms=ms))

    def control(self, action, value):
        if action not in ACTIONS or type(value) is not int:
            raise ValueError('Provide a supported action and an integer value')
        reg, lo, hi = ACTIONS[action]
        if not lo <= value <= hi:
            raise ValueError(f'{action} must be between {lo} and {hi}')
        start = time.perf_counter()
        with self.lock:
            error = self.backend.set(reg, value)
            ms = (time.perf_counter() - start) * 1000
            if action == 'pstate' and not error:
                self.latencies.append(ms)
            self._event(action, value, error, ms)
        return dict(ok=error == 0, error=error, message=ERRORS.get(error), ms=ms)

    def state(self):
        with self.lock:
            try:
                registers = self.backend.snapshot()
                connection = {'connected': True, 'error': None}
                self.samples.append(dict(time=time.time(), mhz=registers['mhz'],
                                         mv=registers['mv'], temp_mc=registers['temp_mc']))
            except OSError as exc:
                registers = None
                connection = {'connected': False, 'error': str(exc)}
            ordered = sorted(self.latencies)
            latency = {'count': len(ordered), 'mean_ms': sum(ordered) / len(ordered) if ordered else None,
                       'p95_ms': ordered[max(0, (len(ordered)*95+99)//100-1)] if ordered else None}
            return dict(backend={'kind': self.backend.kind, 'name': self.backend.name},
                        connection=connection, registers=registers, host=self.host | {'load': os.getloadavg()},
                        samples=list(self.samples), events=list(self.events), latency=latency,
                        job=dict(self.job), token=self.token)

    def start_job(self, kind):
        if kind not in ('demo', 'benchmark', 'stress', 'recover'):
            raise ValueError('Unknown job')
        if not self.job_lock.acquire(blocking=False):
            raise ValueError('A job is already running')
        if kind == 'benchmark':
            with self.lock:
                self.latencies.clear()
        totals = {'demo': 4, 'benchmark': 41, 'stress': 80, 'recover': 4}
        with self.lock:
            self.job = dict(running=True, kind=kind, completed=0, total=totals[kind], errors=0)
        thread = threading.Thread(target=self._job, args=(kind,), daemon=True)
        thread.start()

    def _job(self, kind):
        def execute(action, value):
            try:
                result = self.control(action, value)
                with self.lock:
                    self.job['errors'] += int(not result['ok'])
            except OSError as exc:
                with self.lock:
                    self.job['errors'] += 1
                    self.job['message'] = str(exc)
            finally:
                with self.lock:
                    self.job['completed'] += 1
        try:
            if kind == 'stress':
                with ThreadPoolExecutor(max_workers=4) as pool:
                    list(pool.map(lambda i: execute('pstate', i % 4), range(80)))
            elif kind == 'benchmark':
                execute('pstate', 3)
                with self.lock:
                    self.latencies.clear()  # exclude warmup
                for i in range(40): execute('pstate', 0 if i % 2 == 0 else 3)
            else:
                commands = [('limit', 250), ('pstate', 0), ('limit', 70), ('pstate', 2)] if kind == 'demo' else [
                            ('fault', 0), ('temperature', 40000), ('limit', 250), ('pstate', 3)]
                for action, value in commands:
                    execute(action, value)
                    if kind == 'demo': time.sleep(.65)
        finally:
            with self.lock:
                self.job['running'] = False
            self.job_lock.release()


class Server(ThreadingHTTPServer):
    daemon_threads = True
    def __init__(self, address, lab):
        self.lab = lab
        super().__init__(address, Handler)


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def reply(self, code, payload, content_type='application/json'):
        body = json.dumps(payload).encode() if content_type == 'application/json' else payload
        self.send_response(code)
        self.send_header('Content-Type', content_type)
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Cache-Control', 'no-store')
        self.send_header('X-Content-Type-Options', 'nosniff')
        self.send_header('Content-Security-Policy', "default-src 'self'; script-src 'self'; style-src 'self'; img-src 'self' data:; frame-ancestors 'none'")
        self.end_headers()
        self.wfile.write(body)

    def allowed_host(self):
        port = self.server.server_port
        return self.headers.get('Host') in (f'127.0.0.1:{port}', f'localhost:{port}')

    def do_GET(self):
        if not self.allowed_host():
            return self.reply(403, {'error': 'Invalid Host'})
        path = urlsplit(self.path).path
        if path == '/api/state':
            return self.reply(200, self.server.lab.state())
        assets = {'/': 'index.html', '/app.js': 'app.js', '/style.css': 'style.css'}
        if path not in assets:
            return self.reply(404, {'error': 'Not found'})
        p = ROOT / assets[path]
        self.reply(200, p.read_bytes(), mimetypes.guess_type(p.name)[0] or 'text/plain')

    def do_POST(self):
        if not self.allowed_host():
            return self.reply(403, {'error': 'Invalid Host'})
        expected_origin = 'http://' + self.headers['Host']
        if self.headers.get('Origin', expected_origin) != expected_origin:
            return self.reply(403, {'error': 'Cross-origin request rejected'})
        if self.headers.get('X-Lab-Token') != self.server.lab.token:
            return self.reply(403, {'error': 'Missing session token'})
        if self.headers.get('Content-Type') != 'application/json':
            return self.reply(415, {'error': 'JSON required'})
        try:
            n = int(self.headers.get('Content-Length', '0'))
            if not 0 < n <= 1024:
                raise ValueError('Invalid request size')
            payload = json.loads(self.rfile.read(n))
            if not isinstance(payload, dict):
                raise ValueError('JSON object required')
            if self.path == '/api/control':
                if self.server.lab.job['running']:
                    return self.reply(409, {'error': 'Wait for the current job to finish'})
                result = self.server.lab.control(payload.get('action'), payload.get('value'))
                self.reply(200 if result['ok'] else 409, result)
            elif self.path == '/api/job':
                self.server.lab.start_job(payload.get('kind'))
                self.reply(202, {'ok': True})
            else:
                self.reply(404, {'error': 'Not found'})
        except (ValueError, TypeError, json.JSONDecodeError) as exc:
            self.reply(400, {'error': str(exc)})
        except OSError as exc:
            self.reply(503, {'error': str(exc)})


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--backend', choices=['emulator', 'fpga'], default='emulator')
    p.add_argument('--serial-port', help='Explicit UART channel B path; never auto-opened')
    p.add_argument('--port', type=int, default=8765)
    args = p.parse_args()
    if args.backend == 'fpga' and not args.serial_port:
        p.error('--backend fpga requires --serial-port and an already programmed board')
    backend = Native() if args.backend == 'emulator' else SerialFPGA(args.serial_port)
    server = Server(('127.0.0.1', args.port), Lab(backend))
    def stop(*_):
        threading.Thread(target=server.shutdown, daemon=True).start()
    signal.signal(signal.SIGTERM, stop)
    signal.signal(signal.SIGINT, stop)
    print(f'Power Lab: http://127.0.0.1:{server.server_port} | {backend.name}', flush=True)
    try:
        server.serve_forever(poll_interval=.2)
    finally:
        server.server_close()
        # Wait for all controller operations before destroying the C handle.
        server.lab.job_lock.acquire()
        with server.lab.lock:
            backend.close()

if __name__ == '__main__':
    main()
