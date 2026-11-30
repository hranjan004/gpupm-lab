# SPDX-License-Identifier: GPL-2.0-only
"""Native C and explicit, opt-in USB UART transports. No hardware autodetection writes."""
import ctypes
import os
from pathlib import Path
import select
import struct
import sys
import termios
import time
import tty

ROOT = Path(__file__).resolve().parents[1]
REGS = ['id', 'target', 'pstate', 'limit_w', 'temp_mc', 'status', 'command',
        'irq_status', 'irq_mask', 'error', 'mhz', 'mv', 'sequence', 'fault']
ERRORS = {0: 'OK', 1: 'Invalid value/register', 2: 'Controller busy',
          3: 'Power budget too low', 4: 'Temperature blocks boost',
          5: 'Controller fault', 6: 'Transition timed out', 7: 'Protocol error'}


class Native:
    name = 'Native C emulator'
    kind = 'emulator'

    def __init__(self):
        extension = 'dylib' if sys.platform == 'darwin' else 'so'
        self.lib = ctypes.CDLL(str(ROOT / f'build/libgpupm.{extension}'))
        self.lib.gpupm_open.restype = ctypes.c_void_p
        self.lib.gpupm_close.argtypes = [ctypes.c_void_p]
        self.lib.gpupm_set.argtypes = [ctypes.c_void_p, ctypes.c_uint32, ctypes.c_uint32]
        self.lib.gpupm_set.restype = ctypes.c_int
        self.lib.gpupm_snapshot.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_uint32),
                                          ctypes.POINTER(ctypes.c_uint64)]
        self.lib.gpupm_snapshot.restype = ctypes.c_int
        self.handle = self.lib.gpupm_open()
        if not self.handle:
            raise RuntimeError('Native controller allocation failed')

    def set(self, reg, value):
        return self.lib.gpupm_set(self.handle, reg, value)

    def snapshot(self):
        values, stats = (ctypes.c_uint32 * 14)(), (ctypes.c_uint64 * 3)()
        if self.lib.gpupm_snapshot(self.handle, values, stats):
            raise RuntimeError('Native snapshot failed')
        return dict(zip(REGS, values)) | dict(zip(['transitions', 'timeouts', 'lost_irqs'], stats))

    def close(self):
        if self.handle:
            self.lib.gpupm_close(self.handle)
            self.handle = None


def checksum(data):
    value = 0
    for b in data:
        value ^= b
    return value


def encode(seq, op, reg, value):
    data = bytes([0xa5, seq, op, reg]) + struct.pack('<I', value)
    return data + bytes([checksum(data)])


def decode(data, seq):
    if len(data) != 8 or data[0] != 0x5a or data[1] != seq or checksum(data):
        raise OSError('Malformed FPGA reply (framing, sequence or checksum)')
    if data[2] > 7:
        raise OSError('Unknown FPGA response code')
    return data[2], struct.unpack('<I', data[3:7])[0]


class SerialFPGA:
    name = 'iCEBreaker USB UART'
    kind = 'fpga'

    def __init__(self, port):
        # Opening is deliberately explicit; the server never scans or programs ports.
        self.port, self.seq = port, 0
        self.transitions = self.timeouts = self.lost_irqs = 0
        self.fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        try:
            import fcntl
            if hasattr(termios, 'TIOCEXCL'):
                fcntl.ioctl(self.fd, termios.TIOCEXCL)
            tty.setraw(self.fd)
            attrs = termios.tcgetattr(self.fd)
            attrs[4] = attrs[5] = termios.B115200
            attrs[2] |= termios.CLOCAL | termios.CREAD
            termios.tcsetattr(self.fd, termios.TCSANOW, attrs)
            termios.tcflush(self.fd, termios.TCIOFLUSH)
            if self.read(0) != 0x504d0001:
                raise OSError('The selected port does not run the gpupm register ABI v1')
        except Exception:
            self.close()
            raise

    def exchange(self, op, reg, value=0):
        self.seq = (self.seq + 1) & 255
        data = encode(self.seq, op, reg, value)
        deadline = time.monotonic() + 1.0
        while data:
            if time.monotonic() >= deadline:
                raise TimeoutError('FPGA UART write timed out')
            if select.select([], [self.fd], [], .05)[1]:
                try:
                    n = os.write(self.fd, data)
                except BlockingIOError:
                    continue
                if n == 0:
                    raise OSError('FPGA serial connection closed')
                data = data[n:]
        reply = bytearray()
        while len(reply) < 8:
            remaining = deadline - time.monotonic()
            if remaining <= 0 or not select.select([self.fd], [], [], remaining)[0]:
                raise TimeoutError('No FPGA reply; check firmware, UART channel and cable')
            try:
                chunk = os.read(self.fd, 8 - len(reply))
            except BlockingIOError:
                continue
            if not chunk:
                raise OSError('FPGA serial connection closed')
            reply.extend(chunk)
        # No blind write retry: the device may already have executed the request.
        return decode(reply, self.seq)

    def read(self, reg):
        error, value = self.exchange(0, reg)
        if error:
            raise OSError(ERRORS[error])
        return value

    def set(self, reg, value):
        error, _ = self.exchange(1, reg, value)
        if error or reg != 4:
            return error
        error, _ = self.exchange(1, 24, 1)
        if error:
            return error
        deadline = time.monotonic() + .1
        while True:
            status = self.read(20)
            if not status & 1:
                break
            if time.monotonic() >= deadline:
                self.exchange(1, 24, 2)
                self.timeouts += 1
                return 6
            time.sleep(.001)
        if status & 4:
            return self.read(36)
        if not status & 2:
            raise OSError('FPGA returned a nonterminal state')
        self.transitions += 1
        self.exchange(1, 28, 3)
        return 0

    def snapshot(self):
        values = {name: self.read(i * 4) for i, name in enumerate(REGS)}
        return values | dict(transitions=self.transitions, timeouts=self.timeouts,
                            lost_irqs=None)

    def close(self):
        if getattr(self, 'fd', None) is not None:
            os.close(self.fd)
            self.fd = None
