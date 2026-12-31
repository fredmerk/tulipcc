# Private #44 archive reproduction

Snapshot of the local preparation code for the [review](../RELEASE_LICENSE_001.md).
Save the Python block as `.idf/review44/pack.py` before checking out
the tested revision in a separate clean workspace. Run
`python -B .idf/review44/pack.py` from the repository root after both
builds, with an empty native output set in the private lots directory.
Use normal Python assertions. This recipe is specific to the recorded
build and installed tools. Keep the generated files private.

```python
from pathlib import Path
import datetime,hashlib,json,subprocess,zipfile,io,struct,tempfile
o=Path(__file__).resolve().parent
sha="f362030e8a6d1425ecff004199cb065e4adfd365"
amy="a3bd14b6c6594ac01ee075e30e07c511bb89c471"
def git(*args):return subprocess.check_output(['git',*args]).decode().strip()
assert __debug__ and git('-C','amy','rev-parse','HEAD')==amy
assert not git('diff',sha,'--','tulip','amy','tools','VERSION','.vscode','lv_binding_micropython_tulip')
def record(b):return dict(bytes=len(b),sha256=hashlib.sha256(b).hexdigest())
def encode(d):return (json.dumps(d,indent=2,sort_keys=True)+'\n').encode()
def read(p):return Path(p).read_bytes()
stamp=datetime.datetime.fromtimestamp(int(git('show','-s','--format=%ct',sha)),datetime.timezone.utc).timetuple()[:6]
common=['LICENSE','THIRD_PARTY_NOTICES.md','docs/INSTALL.md','docs/RELEASE_NOTES_1_0_0.md','amy/LICENSE','lv_binding_micropython_tulip/LICENSE','lv_binding_micropython_tulip/lvgl/LICENCE.txt']
w=Path('tulip/windows/build-standard/native')
r=Path('tulip/esp32s3/build/play-writes')
results={}
for name,cmd in [('Windows-x86_64-Release','Build-Desktop.ps1 -Configuration Release'),('TULIP4_R11-Writes','Build-Tulip.ps1 -Playable Writes')]:
 win=name.startswith('Windows')
 files={n:read(n) for n in common}
 lic=Path('.idf/tools/tools/xtensa-esp-elf/esp-14.2.0_20241119/xtensa-esp-elf/share/licenses')
 files['notices/GPL-3.0.txt']=read(lic/'gcc/COPYING3')
 files['notices/GCC-exception.txt']=read(lic/'gcc/COPYING.RUNTIME')
 if not win:files['notices/newlib.txt']=read(lic/'newlib/COPYING.NEWLIB')
 files['README.txt']=('Modula 0.0.0-dev '+sha+' | '+name+'\r\nPrivate review only. Redistribution blocked. No hardware activation.\r\nRead docs/INSTALL.md and docs/RELEASE_NOTES_1_0_0.md before use.\r\nBack up data before upgrading. Save writes v3. Keep compatible rollback data.\r\n'+('Extract everything into a writable folder. Keep SDL2.dll beside tulip.exe.\r\n' if win else 'Application only. No bootloader, volumes or GT911 configuration. Do not flash.\r\n')).encode()
 meta=dict(version='0.0.0-dev',build_revision=sha,build_dirty=False,AMY=amy,target=name,distribution=False,command='powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/'+cmd)
 if win:
  for n in ('tulip.exe','SDL2.dll','build_identity.json'):
   files[n]=read(w/n)
   if n.endswith(('exe','dll')):
    data=files[n]
    assert data[:2]==b'MZ' and struct.unpack_from('<H',data,struct.unpack_from('<I',data,60)[0]+4)[0]==0x8664
  assert files['tulip.exe']==read(w/'release/tulip/obj/tulip.exe')
  assert files['SDL2.dll']==read('windows/_sdl/SDL2-2.30.9/x86_64-w64-mingw32/bin/SDL2.dll')
  files['notices/SDL2.txt']=read('windows/_sdl/SDL2-2.30.9/LICENSE.txt')
  files['notices/MinGW-w64.txt']=read('.idf/host/w64devkit/COPYING.MinGW-w64-runtime.txt')
  files['notices/miniaudio.txt']=b'\n'.join(read('amy/src/miniaudio.h').splitlines()[-49:])+b'\n'
  assert b'David Reid' in files['notices/miniaudio.txt']
  meta.update(tools='GCC 15.2.0, SDL 2.30.9')
 else:
  files['modula.bin']=read(r/'modula.bin')
  assert b'WRITES\n'+sha[:12].encode() in files['modula.bin'] and files['modula.bin'][176:208].hex()==record(read(r/'modula.elf'))['sha256']
  for n,src in dict(LittleFS='tulip/esp32s3/third_party/littlefs/LICENSE',IDF='.idf/esp-idf-v5.4.1/LICENSE',FreeRTOS='.idf/esp-idf-v5.4.1/components/freertos/FreeRTOS-Kernel/LICENSE.md',MbedTLS='.idf/esp-idf-v5.4.1/components/mbedtls/mbedtls/LICENSE').items():
   files['notices/'+n+'.txt']=read(src)
  cad=read('.idf/esp-idf-v5.4.1/components/xtensa/xtensa_intr.c').split(b'*/',1)[0]+b'*/\n'
  assert b'Cadence' in cad and b'Permission is hereby granted' in cad
  files['notices/IDF.txt']+=b'\nAdditional notice for components/xtensa (Espressif contributors 2016-2023)\n'+cad
  meta.update(tools='ESP-IDF 5.4.1 esp-14.2.0_20241119',profile='app only ESP32-S3 Writes Direct PSRAM audio on validation/qualification/trial off',inputs={n:record(read(r/n)) for n in ('modula.elf','partition_table/partition-table.bin','sdkconfig')})
 meta['files']={k:record(v) for k,v in files.items()}
 files['manifest.json']=encode(meta)
 def pack():
  out=io.BytesIO()
  with zipfile.ZipFile(out,'w') as z:
   for n,d in sorted(files.items()):z.writestr(zipfile.ZipInfo(n,stamp),d,compress_type=zipfile.ZIP_DEFLATED,compresslevel=9)
  return out.getvalue()
 data=pack()
 assert pack()==data
 path=o/'lots'/('Windows.zip' if win else 'R11.zip')
 if not path.exists():path.write_bytes(data)
 assert read(path)==data
 with zipfile.ZipFile(path) as z:
  assert z.testzip() is None and z.namelist()==sorted(files)
  assert all(z.read(k)==v for k,v in files.items())
  if win:
   with tempfile.TemporaryDirectory() as tmp:
    z.extractall(tmp)
    got=json.loads(subprocess.check_output([str(Path(tmp)/'tulip.exe'),'--build-info'],cwd=tmp,timeout=12))
    assert got==json.loads(files['build_identity.json'])==dict(configuration='Release',dirty=False,product='Modula',revision=sha,target='windows-x86_64',version='0.0.0-dev')
 results[path.name]=dict(**record(data),manifest=meta)
 print(path.name,len(files),record(data))
(o/'manifest.json').write_bytes(encode(results))
(o/'SHA256SUMS.txt').write_text(''.join(x['sha256']+'  '+n+'\n' for n,x in results.items()))

```
