# License audit

Status: not completed. No license clearance is implied.

Inventory each component, including vendored files, nested submodules, build tools, runtime libraries, generated code, fonts, samples, presets, images and documentation. Record exact revision, upstream URL, license evidence path, copyright, modifications, linking/distribution model, obligations and review status. Check source and binary distribution separately.

| Component | Revision | License evidence | Status |
|---|---|---|---|
| Tulip | baseline commit in README | Root and per-file notices to inspect | Pending |
| AMY | a3bd14b6c6594ac01ee075e30e07c511bb89c471 | Pinned tree and assets to inspect | Pending |
| MicroPython | 82e69df33e379bf491bea647e217d6d56c5b8090 | Pinned tree and nested dependencies to inspect | Pending |
| TinyCC | 97a6d8c75f40fd7eaf7646c131e65023fb3f01ec | Pinned tree and linking model to inspect | Pending |
| SDL2 | 2.30.9 per upstream build | Archive notices to verify | Pending |
| ESP-IDF, LVGL, ulab, toolchains and other dependencies | Resolve exact versions | Pending inventory | Pending |

Verify pins against baseline tree before relying on them. Evaluate SPDX/REUSE and ScanCode after reviewing their own provenance and licenses. No blanket relicensing or automated clearance.
