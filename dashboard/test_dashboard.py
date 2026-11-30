# SPDX-License-Identifier: GPL-2.0-only
import ctypes
import http.client
import json
import os
import pty
import select
import struct
import threading
import time
import unittest
from concurrent.futures import ThreadPoolExecutor
from backends import Native, SerialFPGA, encode, decode, checksum
from server import Lab, Server


class NativeTests(unittest.TestCase):
    def setUp(self):
        self.backend = Native()
        self.lab = Lab(self.backend)

    def tearDown(self):
        self.backend.close()

    def test_persistent_state_and_recovery(self):
        self.assertTrue(self.lab.control('pstate', 0)['ok'])
        self.assertEqual(self.lab.state()['registers']['pstate'], 0)
        self.assertTrue(self.lab.control('limit', 35)['ok'])
        self.assertEqual(self.lab.state()['registers']['pstate'], 3)
        self.assertEqual(self.lab.control('pstate', 0)['error'], 3)
        self.lab.control('limit', 250)
        self.lab.control('fault', 1)
        self.assertEqual(self.lab.control('pstate', 0)['error'], 6)
        self.lab.control('fault', 0)
        self.assertTrue(self.lab.control('pstate', 0)['ok'])

    def test_concurrent_requests(self):
        with ThreadPoolExecutor(max_workers=4) as pool:
            results = list(pool.map(lambda i: self.lab.control('pstate', i % 4), range(40)))
        self.assertTrue(all(r['ok'] for r in results))
        self.assertEqual(self.lab.state()['registers']['transitions'], 40)

    def test_validation_and_benchmark_job(self):
        for action, value in [('pstate', True), ('limit', 251), ('unknown', 1), ('fault', 8)]:
            with self.assertRaises(ValueError): self.lab.control(action, value)
        self.lab.start_job('benchmark')
        with self.assertRaises(ValueError): self.lab.start_job('stress')
        self.assertTrue(self.lab.job_lock.acquire(timeout=5))
        self.lab.job_lock.release()
        s = self.lab.state()
        self.assertEqual(s['job']['errors'], 0)
        self.assertEqual(s['job']['completed'], 41)
        self.assertEqual(s['latency']['count'], 40)


class APITests(unittest.TestCase):
    def setUp(self):
        self.backend = Native()
        self.server = Server(('127.0.0.1', 0), Lab(self.backend))
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()

    def tearDown(self):
        self.server.shutdown()
        self.thread.join()
        self.server.server_close()
        self.backend.close()

    def call(self, method='GET', path='/api/state', body=None, headers=None):
        connection = http.client.HTTPConnection('127.0.0.1', self.server.server_port, timeout=3)
        connection.request(method, path, json.dumps(body) if body is not None else None, headers or {})
        response = connection.getresponse()
        data = response.read()
        connection.close()
        return response.status, data

    def test_state_control_security_and_assets(self):
        status, body = self.call()
        self.assertEqual(status, 200)
        state = json.loads(body)
        self.assertEqual(state['backend']['kind'], 'emulator')
        self.assertIn('load', state['host'])
        headers = {'X-Lab-Token': state['token'], 'Content-Type': 'application/json'}
        payload = {'action': 'pstate', 'value': 0}
        self.assertEqual(self.call('POST', '/api/control', payload)[0], 403)
        self.assertEqual(self.call('POST', '/api/control', payload, headers | {'Origin':'https://foreign.example'})[0], 403)
        self.assertEqual(self.call('GET', headers={'Host':'foreign.example'})[0], 403)
        self.assertEqual(self.call('POST', '/api/control', payload, headers)[0], 200)
        self.assertEqual(json.loads(self.call()[1])['registers']['pstate'], 0)
        self.assertEqual(self.call('POST', '/api/control', {'action':'pstate','value':4}, headers)[0], 400)
        for path in ['/', '/app.js', '/style.css']:
            self.assertEqual(self.call(path=path)[0], 200)
        self.assertEqual(self.call(path='/../README.md')[0], 404)


class SerialTests(unittest.TestCase):
    def test_codec(self):
        packet = encode(255, 1, 4, 0x12345678)
        self.assertEqual(packet[:4], bytes([0xa5, 255, 1, 4]))
        self.assertEqual(checksum(packet), 0)
        data = bytes([0x5a, 7, 0]) + struct.pack('<I', 0x504d0001)
        reply = data + bytes([checksum(data)])
        self.assertEqual(decode(reply, 7), (0, 0x504d0001))
        for bad in [reply[:-1], reply[:-1]+bytes([reply[-1]^1])]:
            with self.assertRaises(OSError): decode(bad, 7)
        with self.assertRaises(OSError): decode(reply, 8)

    def test_uart_host_against_pseudoterminal(self):
        # This is a virtual serial device; it never opens any physical board.
        model = (ctypes.c_uint32 * 14)()
        native = Native()
        lib = native.lib
        lib.pm_init.argtypes = [ctypes.c_void_p]
        lib.pm_tick.argtypes = [ctypes.c_void_p]
        lib.pm_write.argtypes = [ctypes.c_void_p, ctypes.c_uint32, ctypes.c_uint32]
        lib.pm_read.argtypes = [ctypes.c_void_p, ctypes.c_uint32]
        lib.pm_read.restype = ctypes.c_uint32
        lib.pm_init(model)
        master, slave = pty.openpty()
        name = os.ttyname(slave)
        stop = threading.Event()
        def device():
            pending = bytearray()
            while not stop.is_set():
                lib.pm_tick(model)
                if not select.select([master], [], [], .001)[0]: continue
                try: pending.extend(os.read(master, 100))
                except OSError: break
                while len(pending) >= 9:
                    frame = bytes(pending[:9]); del pending[:9]
                    if frame[0]!=0xa5 or checksum(frame): continue
                    _, seq, op, reg = frame[:4]
                    value = struct.unpack('<I', frame[4:8])[0]
                    err = lib.pm_write(model, reg, value) if op else 0
                    data = 0 if op else lib.pm_read(model, reg)
                    reply = bytes([0x5a, seq, err]) + struct.pack('<I', data)
                    os.write(master, reply + bytes([checksum(reply)]))
        thread = threading.Thread(target=device, daemon=True)
        thread.start()
        backend = None
        try:
            backend = SerialFPGA(name)
            self.assertEqual(backend.set(4, 0), 0)
            self.assertEqual(backend.snapshot()['pstate'], 0)
            self.assertEqual(backend.set(12, 35), 0)
            self.assertEqual(backend.set(4, 0), 3)
            backend.set(12, 250)
            backend.set(52, 1)
            self.assertEqual(backend.set(4, 0), 6)
            self.assertEqual(backend.snapshot()['pstate'], 3)
        finally:
            stop.set()
            thread.join(timeout=2)
            if backend: backend.close()
            os.close(master); os.close(slave); native.close()

if __name__ == '__main__':
    unittest.main()
