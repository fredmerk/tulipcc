# Preserved upstream automation

These workflows are intentionally outside `.github/workflows`, so GitHub cannot
trigger or manually dispatch them. M0 disables inherited Tulip/AMYboard releases,
web previews and cleanup deployments, and hardware CI that flashes devices.
Contents and attribution are preserved. Do not reactivate them or use their
upstream credentials without explicit owner approval. Stage E3 moves the
legacy desktop Linux build here as well. Code audit, license audit and AMY
pin checking remain active.

The retired nested-submodule action and build scripts are available from the
revisions in the [historical build manifest](../../docs/LEGACY_TULIP_BUILD_MANIFEST.md).
