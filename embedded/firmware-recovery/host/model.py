"""Deterministic behavioral model. Does NOT emulate ESP flash, boot ROM or FreeRTOS."""
import hashlib
from collections import deque

class Device:
    def __init__(self):
        self.slots = [b'known-good', None]
        self.valid = [True, False]
        self.running = self.selected = 0
        self.pending = False
        self.ready = True
        self.buffer = None
        self.now = 0
        self.last = 0
        self.logs = []
        self.boot_start = 0
        self.heartbeat = [0,0,0]
        self.weather_available = self.sensor_available = True

    def boot(self):
        if self.pending:
            self.valid[self.running] = False
            self.selected = 1-self.running
        self.running = self.selected
        self.pending = not self.valid[self.running]
        self.ready = False
        self.boot_start = self.now
        self.heartbeat = [self.now]*3
        self.buffer = None
        self.logs.append(('boot', self.running))

    def advance(self, ms, stalled=None):
        self.now += ms
        for i in range(3):
            if i != stalled:
                self.heartbeat[i] = self.now
        if self.buffer is not None and self.now-self.last >= 15000:
            self.buffer = None
            self.logs.append(('transfer_timeout', self.now))
        if any(self.now-beat > 10000 for beat in self.heartbeat):
            self.logs.append(('stall',stalled))
            self.boot()
        elif self.now-self.boot_start >= 15000:
            self.valid[self.running] = True
            self.pending = False
            self.ready = True

    def command(self, line):
        words=line.split()
        if not words: return 'ERR EMPTY'
        tag=words[0]
        try:
            if tag=='STATUS': return f'OK STATUS ready={int(self.ready)} safe=0 slot=ota_{self.running}'
            if tag=='ABORT': self.buffer=None; return 'OK ABORT'
            if tag=='BEGIN' and len(words)==3:
                size=int(words[1]); digest=words[2]
                if not self.ready or self.buffer is not None or not 0<size<=0x1e0000 or len(bytes.fromhex(digest))!=32: return 'ERR BEGIN'
                self.buffer=bytearray();self.size=size;self.digest=digest;self.last=self.now
                return 'OK BEGIN 0'
            if tag=='DATA' and len(words)==3:
                offset=int(words[1]);data=bytes.fromhex(words[2])
                if self.buffer is None or offset!=len(self.buffer) or not 0<len(data)<=256 or offset+len(data)>self.size:
                    self.buffer=None;return 'ERR DATA'
                self.buffer.extend(data);self.last=self.now
                return f'OK DATA {len(self.buffer)}'
            if tag=='END' and len(words)==1:
                data=bytes(self.buffer or b'');self.buffer=None
                # Native image validation is modeled by a marker, not an ESP binary parser.
                if len(data)!=self.size or hashlib.sha256(data).hexdigest()!=self.digest or not data.startswith(b'\xe9MODEL:'):
                    return 'ERR END'
                self.selected=1-self.running;self.slots[self.selected]=data;self.valid[self.selected]=False
                self.boot()
                return 'OK END rebooting'
        except (ValueError, AttributeError):
            self.buffer=None
        return 'ERR COMMAND'

class Transport:
    def __init__(self, device): self.device=device;self.lines=deque()
    def write(self, data):
        self.lines.append(b'LOCAL sensor=SHTC3 valid=0\n')
        self.lines.append((self.device.command(data.decode().strip())+'\n').encode())
    def readline(self): return self.lines.popleft() if self.lines else b''
