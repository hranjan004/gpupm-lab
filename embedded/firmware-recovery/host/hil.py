#!/usr/bin/env python3
"""Opt-in hardware checks for a provisioned lab build. Never performs initial flashing."""
import argparse
import json
import pathlib
import time
from host.fwtool import Client, ProtocolError

def status_fields(line):
    return dict(part.split('=',1) for part in line.split() if '=' in part)

def wait_ready(client, timeout=50):
    deadline=time.monotonic()+timeout
    while time.monotonic()<deadline:
        try:
            status=status_fields(client.command('STATUS'))
            if status.get('ready')=='1': return status
        except (TimeoutError,ProtocolError): pass
        time.sleep(.5)
    raise TimeoutError('No confirmed application within recovery window')

def run(client, image, case):
    before=wait_ready(client)
    started=time.monotonic()
    if case=='normal':
        client.update(image)
    elif case=='corrupt':
        try: client.update(image,corrupt_offset=len(image)//2)
        except ProtocolError: pass
        else: raise AssertionError('Corrupted update was accepted')
    elif case=='interrupted':
        client.update(image,interrupt_after=256)
        time.sleep(16)
    elif case=='rollback':
        client.update(image)
        # Candidate must expose console before the 15-second confirmation window.
        deadline=time.monotonic()+10
        while time.monotonic()<deadline:
            try:
                candidate=status_fields(client.command('STATUS'))
                if candidate.get('slot')!=before.get('slot') and candidate.get('ready')=='0':
                    client.command('FAULT stall 0');break
            except (ProtocolError,TimeoutError): pass
            time.sleep(.2)
        else: raise AssertionError('Could not inject fault during trial boot')
        time.sleep(12)
    elif case in ('sensor','network'):
        client.command(f'FAULT {case} on')
        time.sleep(17)
        during=status_fields(client.command('STATUS'))
        assert during.get('ready')=='1' and during.get('slot')==before.get('slot')
        client.command(f'FAULT {case} off')
    elif case in ('stall','watchdog'):
        client.command('FAULT stall '+('0' if case=='stall' else '3'))
        time.sleep(12 if case=='stall' else 23)
    after=wait_ready(client)
    if case=='normal': assert after.get('slot')!=before.get('slot')
    else: assert after.get('slot')==before.get('slot')
    return {'case':case,'passed':True,'before':before,'after':after,
            'host_elapsed_seconds_including_transfer_and_waits':time.monotonic()-started,
            'physical_power_cycle_test':False}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--port',required=True);p.add_argument('--image',required=True,type=pathlib.Path)
    p.add_argument('--case',required=True,choices=['normal','corrupt','interrupted','rollback','sensor','network','stall','watchdog'])
    p.add_argument('--output',required=True,type=pathlib.Path)
    a=p.parse_args()
    import serial
    device=serial.Serial(port=None,baudrate=115200,timeout=.2,write_timeout=5)
    device.dtr=False;device.rts=False;device.port=a.port;device.open()
    try:
        with device: result=run(Client(device,timeout=2),a.image.read_bytes(),a.case)
    except Exception as e:
        result={'case':a.case,'passed':False,'error':str(e)}
        a.output.write_text(json.dumps(result,indent=2)+'\n');raise
    a.output.write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))
if __name__=='__main__':main()
