# MicroPython retirement E1 and E2

Base revision `621a77f60a9a6416e0ef07de3ae7895b3386bb88`. The MicroPython
checkout is detached at the recorded gitlink
`82e69df33e379bf491bea647e217d6d56c5b8090`. Its index carries changes to
`mpy-cross/Makefile` and `ports/esp32/mpconfigport.h`. The worktree also
contains the untracked `mpy-cross/Makefile.bak`. There is no separate
unstaged diff.

## E1. Local recovery

The backup is under `C:\WORSPACE\modula-micropython-backup-621a77f6`. The tar
archive contains `micropython` and `.git/modules/micropython` in their original
relative layout. This keeps the worktree bytes, index, local Git configuration,
refs, objects and nested submodule metadata together. The companion Git status,
binary diffs, index listing and submodule list identify the saved state.
`sha256-files.json` records file sizes and hashes. `archive.sha256` records the
archive checksum. Keep this backup local and outside the active repository.

`micropython-worktree-and-git.tar` is 6,646,814,720 bytes. Its SHA-256 is
`e544992071e8f6ad317aaa860e3b1f4e79ee977bfc2c987d0ad64e88371736dc`.
Extraction into `C:\WORSPACE\mpr621a` reproduced the file sizes and SHA-256
hashes for 76,092 worktree files and 3,396 files in the Git metadata. The
restored checkout resolved its Git directory inside the recovery root and
reported the same staged edits and `Makefile.bak` as the original checkout.
All 82 nested submodule revisions and metadata paths were verified in the
recovery copy. The index, binary diffs and recursive Git status matched the
source records. The full verification is recorded in `verification.json`.

To recover, use Python 3.11 with tar extraction filters. Extract at a new
workspace root and keep the two archived paths together so the relative
`.git` pointers remain valid. The command checks the archive before extraction.

```powershell
$backup = 'C:\WORSPACE\modula-micropython-backup-621a77f6'
$destination = 'C:\WORSPACE\mp-recovery'
$archive = Join-Path $backup 'micropython-worktree-and-git.tar'
$expected = ((Get-Content (Join-Path $backup 'archive.sha256')) -split '\s+')[0]
if ((Get-FileHash -Algorithm SHA256 -LiteralPath $archive).Hash -ne $expected) {
    throw 'MicroPython archive checksum mismatch'
}
if (Test-Path -LiteralPath $destination) { throw 'Use a new recovery directory' }
New-Item -ItemType Directory -Path $destination | Out-Null
python -B -m tarfile --filter data -e $archive $destination
if ($LASTEXITCODE) { throw 'MicroPython archive extraction failed' }

$worktree = Join-Path $destination 'micropython'
git --no-optional-locks -C $worktree rev-parse HEAD --absolute-git-dir
git --no-optional-locks -C $worktree status --short --untracked-files=all
git --no-optional-locks -C $worktree submodule status --recursive
```

Compare these results with the pinned revision, `status.porcelain` and
`submodules.txt` in the backup directory. Use `sha256-files.json` for byte-level
verification of the recovered worktree and Git metadata.

## E2. Native compile probes

| Probe | Status and treatment |
| --- | --- |
| [`tools/test_esp32_platform/compile_esp32.py`](../tools/test_esp32_platform/compile_esp32.py) | Retained for current native validation. Its isolated object check rejects direct `nvs_flash_erase` and VM references and restricts header prerequisites. The full SDK link alone does not establish those properties for this translation unit. The probe now requires native TULIP4_R11 metadata in `build/native`. The original legacy-metadata procedure remains available at `c6e802079ded9a9d44a30544fb37ebab7849afcf`. |
| [`tools/probe_amy_esp32.py`](../tools/probe_amy_esp32.py) | Historical M1-011G evidence. The two-profile experiment compiled the upstream AMY sources independently to establish feasibility. Current native validation builds the pinned, prepared AMY sources and exercises the backend with host mocks. Reproduce the original experiment at `0542dea1e1fa8905e780c1b99344f6103771bd47`. |
| [`tools/probe_lvgl_esp32.py`](../tools/probe_lvgl_esp32.py) | Superseded for current validation by the native R11 compile, link and dependency checks. Keep the original allocator and LVGL experiments with M1-011F1 at `fd493d373ba0859601f0de6548fdb9b25177d09d` and M1-011F2 at `29ab3e5d50582bb159302d993d1409dcc0b45fec`. |

Run the retained probe from a short, space-free checkout after a native
TULIP4_R11 build. The probe writes its object and evidence to
`tulip/esp32s3/build/native/platform-probe`.

```powershell
python -B tools/test_esp32_platform/compile_esp32.py
```

The candidate probe passed in the Stage D AMY-only checkout at
`C:\WORSPACE\md-d` and revision `1b787bb2c5357b4fcfec48d842b824f8a54bcab1`.
The changes between that revision and the E1/E2 base were documentation only.
A byte-identical copy of the candidate ran from the checkout's ignored
`.idf/stage-e2` directory, keeping that checkout clean. The probe used existing
native metadata and Xtensa GCC 14.2.0 to compile a new 26,228-byte object.
It checked 116 prerequisites and nine undefined SDK symbols. There were no VM
or `nvs_flash_erase` references. No firmware was rebuilt, linked or flashed.
