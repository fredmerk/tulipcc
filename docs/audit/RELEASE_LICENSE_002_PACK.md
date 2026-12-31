# Private reproduction for #45

Use the Windows toolchains in [Windows](../WINDOWS.md) and a clean
checkout of 19f6e7d2b7aaf3aae3bd9b098289c3b23f13f379 with pinned AMY.
Save this recipe separately before checkout. Use a new ignored private
folder. The build and packaging steps run offline. Input preparation
for the license review requires the [Matt Conte header](https://raw.githubusercontent.com/mattconte/tlsf/046e3031054492dde4d9ff4b2e2e4a2bc61afdc4/tlsf.h)
as evidence/tlsf.h beneath that folder (raw LF, SHA-256 checked below).
Only the BSD notice enters the R11 package. Optionally place the three
[Unscii HEX inputs](../../tools/bitmap_fonts.py) under evidence to
reproduce the generated C before the build. No downloads at build time.

```powershell
$o = '.idf/review45'
New-Item -ItemType Directory "$o/lots"
# Optional generation at the tested revision, must leave no tracked changes
python -B tools/bitmap_fonts.py "$o/evidence"
git diff --exit-code
python -B tools/audit/compare_bitmap_fonts.py "$o/compare.png"
python -B tools/audit/check_licenses.py
python -B tools/audit/test_release_content.py
git -c core.autocrlf=false archive --format=zip --output="$o/lots/source.zip" HEAD
git -c core.autocrlf=false archive --format=tar.gz --output="$o/lots/source.tar.gz" HEAD
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Configuration Debug
python -B tools/test_amy_core.py
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Configuration Release
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Playable Writes
python -B tools/test_noju_controls.py release
# Save the code below as $o/pack.py
python -B "$o/pack.py"
python -B tools/audit/check_licenses.py --release --artifacts "$o/lots"
```

Use normal Python with assertions, Pillow for the visual comparison,
and a separate PowerShell process for the following Release-only probe.
Compare to the untouched local #43 final reference hashes in the report.
Never run the allocation-fault path with Release objects.

```powershell
$o = (Resolve-Path .idf/review45).Path
$env:MODULA_WINDOWS_TEST_OBJECTS = 'release/tulip/obj'
foreach ($n in 0,3,5) {
    $env:MODULA_TEST_NOISE = "$n"
    $env:MODULA_TEST_PCM = "$o/render$n.pcm"
    python -B tools/test_amy_core.py
    Get-FileHash $env:MODULA_TEST_PCM
}
$bin = (Resolve-Path .idf/host/w64devkit/bin).Path
$env:PATH = "$bin;$env:PATH"
Push-Location tulip/windows
& "$bin/gcc.exe" -o "$o/relink.exe" "@build-standard/native/release/tulip/obj/link-args.txt" "-Wl,-Map=$o/win.map"
Pop-Location
Get-FileHash "$o/relink.exe",tulip/windows/build-standard/native/tulip.exe
```

The original packer follows. It uses unmodified installed files, the
existing #44 layout with additional notices, fixed member timestamps
and the pinned identity. A new build may have different timestamps and
ELF hashes. Do not reuse old approvals or publish these files.

```python
from pathlib import Path
import datetime,hashlib,json,subprocess,zipfile,io,struct,tempfile
o=Path(__file__).resolve().parent
sha="19f6e7d2b7aaf3aae3bd9b098289c3b23f13f379"
amy="a3bd14b6c6594ac01ee075e30e07c511bb89c471"
def git(*args):return subprocess.check_output(['git',*args]).decode().strip()
assert __debug__ and git('-C','amy','rev-parse','HEAD')==amy
assert not git('diff',sha,'--','tulip','amy','tools','VERSION','.vscode','lv_binding_micropython_tulip')
def record(b):return dict(bytes=len(b),sha256=hashlib.sha256(b).hexdigest())
def encode(d):return (json.dumps(d,indent=2,sort_keys=True)+'\n').encode()
def read(p):return Path(p).read_bytes()
stamp=datetime.datetime.fromtimestamp(int(git('show','-s','--format=%ct',sha)),datetime.timezone.utc).timetuple()[:6]
common=['LICENSES/Montserrat-OFL.txt','LICENSES/FontAwesome-5.9.0.txt','LICENSE','THIRD_PARTY_NOTICES.md','docs/INSTALL.md','docs/RELEASE_NOTES_1_0_0.md','amy/LICENSE','lv_binding_micropython_tulip/LICENSE','lv_binding_micropython_tulip/lvgl/LICENCE.txt']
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
  files['LICENSES/Xtensa-HAL.txt']=read('LICENSES/Xtensa-HAL.txt')
  files['modula.bin']=read(r/'modula.bin')
  assert b'WRITES\n'+sha[:12].encode() in files['modula.bin'] and files['modula.bin'][176:208].hex()==record(read(r/'modula.elf'))['sha256']
  for n,src in dict(LittleFS='tulip/esp32s3/third_party/littlefs/LICENSE',IDF='.idf/esp-idf-v5.4.1/LICENSE',FreeRTOS='.idf/esp-idf-v5.4.1/components/freertos/FreeRTOS-Kernel/LICENSE.md',MbedTLS='.idf/esp-idf-v5.4.1/components/mbedtls/mbedtls/LICENSE').items():
   files['notices/'+n+'.txt']=read(src)
  cad=read('.idf/esp-idf-v5.4.1/components/xtensa/xtensa_intr.c').split(b'*/',1)[0]+b'*/\n'
  assert b'Cadence' in cad and b'Permission is hereby granted' in cad
  files['notices/IDF.txt']+=b'\nAdditional notice for components/xtensa (Espressif contributors 2016-2023)\n'+cad
  tlsf=read(o/'evidence/tlsf.h')
  assert record(tlsf)['sha256']=='de0d23e8c87a0a8e65fb5c4b7230978040192d41e5eed406a9a3ba34af883da5'
  tlsf=tlsf.split(b'/*',1)[1].split(b'*/',1)[0]
  ub=read('.idf/esp-idf-v5.4.1/components/esp_system/ubsan.c').splitlines()
  assert b'POSSIBILITY OF SUCH DAMAGE' in ub[24]
  files['notices/IDF.txt']+=b'\nTLSF (Matthew Conte)\n'+tlsf+b'\nESP system - ubsan.c\n'+b'\n'.join(ub[:25])+b'\n'
  files['notices/FreeRTOS.txt']+=b'\nFreeRTOS Kernel V10.5.1 (ESP-IDF SMP modified)\nCopyright (C) 2021 Amazon.com, Inc. or its affiliates. All Rights Reserved.\nCopyright (C) 2015-2019 Cadence Design Systems, Inc.\nEspressif Systems (Shanghai) CO LTD, contributor 2016-2023.\n'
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

Offline image checks use the ESP-IDF Python environment from the root
with the following block saved beside the packer. The imports inspect
local files only.

```python
import sys,json
from pathlib import Path
sys.path.insert(0,'tools')
import r11_packages as p
b=Path('tulip/esp32s3/build/play-writes')
a=b/'modula.bin'
p.inspect_image(a)
p.inspect_image(b/'bootloader/bootloader.bin')
t=p.PartitionTable.from_binary((b/'partition_table/partition-table.bin').read_bytes())
t.verify()
assert json.loads((b/'flasher_args.json').read_text())['flash_files']=={'0x0':'bootloader/bootloader.bin','0x8000':'partition_table/partition-table.bin','0xd000':'ota_data_initial.bin','0x10000':'modula.bin'}
for s in ('ota_0','ota_1'):
 r=next(i for i in t if i.name==s)
 print(s,[hex(i) for i in p.extent(r.offset,a.stat().st_size,r.offset+r.size)])
 try:p.extent(r.offset,r.size+1,r.offset+r.size)
 except Exception:pass
 else:raise ValueError('accepted overflow')
print('PASS both image headers, flash plan, slots and overflow rejection')
```
