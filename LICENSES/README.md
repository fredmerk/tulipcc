# License texts

[MinGW-linked.txt](MinGW-linked.txt) and [Newlib-linked.txt](Newlib-linked.txt)
supplement the composite runtime texts. Append each to the target notice
named in [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md). They contain
license headers only, with comment delimiters removed and scope headings
added. See the [source inventory](../docs/audit/LICENSE_RUNTIME_001.csv).
The Lucent gdtoaimp.h text comes from mingw-w64-crt/gdtoa at v13.0.0.
Append [Xtensa header credits](IDF-Xtensa-headers.txt) to notices/IDF.txt
separately from the prebuilt HAL. Use two LF bytes between each original
notice and supplement, before computing the package manifest.

Preserve the original root LICENSE and existing component notices. Add exact verified third-party license texts here as the audit progresses. Do not substitute generic texts for component-specific terms. This directory is not yet a complete distribution license bundle.

[ULab-LICENSE.txt](ULab-LICENSE.txt) preserves the original MIT license
from the vendored source removed in M1-003.

[pycparser-LICENSE.txt](pycparser-LICENSE.txt) and [PLY-LICENSE.txt](PLY-LICENSE.txt)
preserve the exact license files from the retired LVGL binding toolchain.
