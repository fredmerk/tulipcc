"""Run the pinned MicroPython qstr generator with arguments read from a file."""

from pathlib import Path
import re
import runpy
import subprocess
import sys


if __name__ == "__main__":
    if sys.argv[1] == "--definitions":
        compiler, flags_file, output, *sources = sys.argv[2:]
        flags = Path(flags_file).read_text(encoding="utf-8").splitlines()
        source = b"".join(Path(path).read_bytes() for path in sources)
        source = re.sub(rb"^(Q\(.*\))", rb'"\1"', source, flags=re.MULTILINE)
        result = subprocess.run(
            [compiler, "-E", *flags, "-"], input=source, stdout=subprocess.PIPE, check=True
        )
        result = re.sub(rb'^"(Q\(.*\))"', rb"\1", result.stdout, flags=re.MULTILINE)
        Path(output).write_bytes(result)
    else:
        script, arguments = sys.argv[1:]
        sys.argv = [script, *Path(arguments).read_text(encoding="utf-8").splitlines()]
        runpy.run_path(script, run_name="__main__")
