#!/usr/bin/env python3
"""Validate built ESP images and reject modified/truncated copies on the host."""
import io,json,pathlib,struct
from esptool.bin_image import ESP32C3FirmwareImage
from esptool.util import FatalError
root=pathlib.Path(__file__).resolve().parents[1]
def valid(data):
    try:
        image=ESP32C3FirmwareImage(io.BytesIO(data))
        return (image.chip_id==5 and image.append_digest and
                image.stored_digest==image.calc_digest and
                image.checksum==image.calculate_checksum())
    except (FatalError,ValueError,struct.error,IndexError):
        return False
results=[]
for name,path in [('normal','firmware/build/weather_recovery.bin'),('lab','build-lab/weather_recovery.bin')]:
    data=(root/path).read_bytes()
    assert valid(data)
    mutations=0
    for offset in (0,len(data)//2,len(data)-1):
        broken=bytearray(data);broken[offset]^=1
        assert not valid(bytes(broken)),offset
        mutations+=1
    for length in (1,24,len(data)//2,len(data)-1):
        assert not valid(data[:length]),length
        mutations+=1
    results.append({'profile':name,'valid_original':True,'rejected_mutations':mutations,
                    'method':'host esptool parser + explicit digest/checksum checks; not device OTA execution'})
(root/'evidence/image-validation.json').write_text(json.dumps(results,indent=2)+'\n')
print(json.dumps(results,indent=2))
