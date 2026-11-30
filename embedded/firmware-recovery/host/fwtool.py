#!/usr/bin/env python3
"""Trusted local-console updater; hashes detect corruption, not publisher identity."""
import argparse
import getpass
import hashlib
import json
import pathlib
import time

class ProtocolError(RuntimeError):
    pass

class Client:
    def __init__(self, transport, timeout=10):
        self.transport, self.timeout = transport, timeout

    def command(self, command):
        tag = command.split()[0]
        self.transport.write((command + '\n').encode('ascii'))
        deadline = time.monotonic() + self.timeout
        while time.monotonic() < deadline:
            line = self.transport.readline().decode('utf-8', errors='replace').strip()
            if line.startswith('ERR '):
                raise ProtocolError(line)
            if line.startswith('OK ' + tag) and (len(line) == len(tag) + 3 or line[len(tag)+3] == ' '):
                return line
        raise TimeoutError(f'No acknowledgement for {tag}; do not resend DATA blindly')

    def update(self, image, *, interrupt_after=None, corrupt_offset=None):
        if not image or len(image) > 0x1e0000:
            raise ValueError('Image must fit the 1,966,080-byte application slot')
        status = self.command('STATUS')
        if 'ready=1' not in status.split():
            raise ProtocolError('Firmware has not passed its local health window')
        digest = hashlib.sha256(image).hexdigest()
        self.command(f'BEGIN {len(image)} {digest}')
        sent = 0
        try:
            for offset in range(0, len(image), 256):
                if interrupt_after is not None and offset >= interrupt_after:
                    return {'result': 'intentionally_interrupted', 'bytes_sent': sent}
                chunk = bytearray(image[offset:offset+256])
                if corrupt_offset is not None and offset <= corrupt_offset < offset + len(chunk):
                    chunk[corrupt_offset-offset] ^= 1
                reply = self.command(f'DATA {offset} {chunk.hex()}')
                sent += len(chunk)
                if reply != f'OK DATA {sent}':
                    raise ProtocolError(f'Unexpected progress: {reply}')
            self.command('END')
        except (ProtocolError, TimeoutError):
            # A missing END ack may mean the device rebooted after successful selection.
            # Never assume failure means safe to replay an update.
            raise
        return {'result': 'selected_for_trial_boot', 'bytes_sent': sent, 'sha256': digest,
                'note': 'Confirm READY and active slot after reboot; this is not boot confirmation.'}

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--port', required=True)
    p.add_argument('--baud', type=int, default=115200)
    sub = p.add_subparsers(dest='action', required=True)
    sub.add_parser('status'); sub.add_parser('logs')
    sub.add_parser('wifi')
    up = sub.add_parser('update'); up.add_argument('image', type=pathlib.Path)
    up.add_argument('--interrupt-after', type=int)
    up.add_argument('--corrupt-offset', type=int)
    fault = sub.add_parser('fault'); fault.add_argument('kind', choices=['stall','sensor','network','reset']); fault.add_argument('value')
    args = p.parse_args()
    import serial
    # Disable modem-control resets before opening the board.
    port = serial.Serial(port=None, baudrate=args.baud, timeout=0.2, write_timeout=5)
    port.dtr = False; port.rts = False; port.port = args.port
    port.open()
    with port:
        client = Client(port)
        if args.action == 'update':
            print(json.dumps(client.update(args.image.read_bytes(), interrupt_after=args.interrupt_after,
                                           corrupt_offset=args.corrupt_offset), indent=2))
        elif args.action == 'wifi':
            ssid = input('Wi-Fi SSID: '); password = getpass.getpass('Wi-Fi password: ')
            if not 1 <= len(ssid.encode()) <= 32 or not 1 <= len(password.encode()) <= 63:
                raise ValueError('SSID 1–32 bytes; password 1–63 bytes')
            print(client.command(f'WIFI {ssid.encode().hex()} {password.encode().hex()}'))
        elif args.action == 'logs':
            port.write(b'LOGS\n'); deadline = time.monotonic()+10
            while time.monotonic()<deadline:
                line=port.readline().decode(errors='replace').strip()
                if line: print(line)
                if line=='OK LOGS': break
            else: raise TimeoutError('No LOGS acknowledgement')
        elif args.action == 'fault':
            print(client.command(f'FAULT {args.kind} {args.value}'))
        else:
            print(client.command('STATUS'))
if __name__ == '__main__':
    main()
