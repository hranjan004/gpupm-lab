#!/usr/bin/env python3
"""Record real binary sizes/hashes, not inferred runtime measurements."""
import hashlib,json,pathlib,platform,subprocess
root=pathlib.Path(__file__).resolve().parents[1]
result={'measurement_kind':'cross_compiled_artifact','host':platform.platform(),'profiles':{}}
for name in ('build','build-lab'):
    p=(root/'firmware'/'build' if name=='build' else root/'build-lab')/'weather_recovery.bin'
    data=p.read_bytes()
    result['profiles'][name]={'binary_bytes':len(data),'slot_bytes':0x1e0000,
        'free_slot_bytes':0x1e0000-len(data),'sha256':hashlib.sha256(data).hexdigest()}
result['physical_hardware_verified']=False
result['boot_to_ready_ms']=None
result['runtime_heap_and_stack']=None
(root/'evidence/build-summary.json').write_text(json.dumps(result,indent=2)+'\n')
print(json.dumps(result,indent=2))
