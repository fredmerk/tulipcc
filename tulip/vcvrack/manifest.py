# Frozen manifest for AMYboard VCV — mirrors tulip/macos/variants/manifest.py
# (the same firmware Python runs on hardware, web, desktop and here).
include("$(MPY_DIR)/extmod/asyncio")
freeze("$(MPY_DIR)/../tulip/shared/py")
freeze("$(MPY_DIR)/../tulip/shared/amyboard-py", "amyboard.py")
include("$(MPY_DIR)/../tulip/shared/manifest_amy.py")
require("bundle-networking")
