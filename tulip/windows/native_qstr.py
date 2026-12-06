"""Apply shell quoting to make's saved arguments without a long command line."""
from pathlib import Path
import runpy
import shlex
import sys

script, arguments = sys.argv[1:]
sys.argv = [script, *shlex.split(Path(arguments).read_text(encoding="utf-8"))]
runpy.run_path(script, run_name="__main__")
