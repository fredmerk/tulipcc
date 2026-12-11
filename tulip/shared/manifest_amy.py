# The optional additive piano demo and its data depend on ULab on-device.
# Freeze the rest of the pinned AMY package. Host Python sees the full package.
package(
    "amy",
    files=(
        "__init__.py",
        "constants.py",
        "examples.py",
        "fm.py",
        "headers.py",
        "juno.py",
        "sineclock.py",
        "test.py",
        "timing.py",
        "wave.py",
        "xanadu.py",
    ),
    base_path="$(MPY_DIR)/../amy",
)
