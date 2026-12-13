# M1-008A Native module foundation

Live `origin/main` and the existing task branch
`modula/m1-008a-module-foundation` both pointed to accepted M1-007 commit
`f9dddb4994ef6593fadf1ab8527e4cb30821e8b6` at the start of the task. The native
Windows build compiles the static registry and the single-slot lifecycle
implementation. The production registry is empty. Two fixture modules exercise
the API in the focused test executable. See the [static instrument module API](MODULA_MODULES.md).

## Automated validation

| Check | Result |
| --- | --- |
| Windows native Debug build using `Build-Desktop.ps1 -NativeLvgl -Configuration Debug` | Passed. The linked executable contains the registry and lifecycle symbols. |
| Registry, descriptor and lifecycle tests | Passed. Covered enumeration, out-of-range indexes, invalid metadata and memory requirements, callback order, rejected transitions, failed init and zeroed reuse between both modules. |
| Leading canary test | Passed. Corruption present before activation blocks that callback and faults subsequent calls. |
| Trailing canary test | Passed. A write during activation beyond a three-byte state is detected even though the slot has spare capacity. |
| `git diff --check` | Passed. |

From the repository root with the workspace w64devkit on the current process
`PATH`, run the focused tests as follows.

```powershell
New-Item -ItemType Directory -Force .idf/m1-008a | Out-Null
gcc -std=gnu99 -O0 -g -Wall -Wextra -Werror tools/test_modula_module.c tulip/shared/modula/module.c -o .idf/m1-008a/test_modula_module.exe
& ./.idf/m1-008a/test_modula_module.exe
& ./.idf/m1-008a/test_modula_module.exe underflow
& ./.idf/m1-008a/test_modula_module.exe overflow
```

Each canary test runs in a separate process because a fault disables lifecycle
operations for the rest of that process. Logs are under `.idf/m1-008a/`.

## Build identity and scope

The native executable reports `windows-x86_64`, Debug, VERSION `0.0.0-dev`,
revision `f9dddb4994ef6593fadf1ab8527e4cb30821e8b6` and `dirty=true` from the
M1-008A worktree and pre-existing local changes. It is 17,310,633 bytes with
SHA-256 `992ac2f9ecb641ce67b79456303fd6b27c45f8ad9b9780210dec945f041e0dd4`.
The focused harness was compiled with GCC 15.2.0. Validation was automated and
limited to native Windows Debug and the module harness. The complete regression
matrix is deferred to M1-008D.
