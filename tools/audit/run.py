# SPDX-License-Identifier: MIT
import argparse
import ast
import json
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]

def main():
    p = argparse.ArgumentParser()
    p.add_argument("--tool", choices=["syntax","ruff","cppcheck","clang-tidy"], default="syntax")
    p.add_argument("--database", type=Path)
    p.add_argument("--approved-version")
    p.add_argument("--report", type=Path)
    a = p.parse_args()
    paths = subprocess.check_output(["git","ls-files","-z"], cwd=ROOT).decode().split("\0")
    py = [ROOT / x for x in paths if x.endswith(".py") and x.startswith(("tulip/shared/py/","tulip/esp32s3/","tulip/windows/"))]
    results = []
    def run(cmd):
        r = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, errors="replace")
        results.append(dict(command=cmd, exit=r.returncode, stdout=r.stdout, stderr=r.stderr))
    if a.tool == "syntax":
        for x in py:
            try:
                ast.parse(x.read_bytes(), filename=str(x))
            except (SyntaxError, ValueError, OSError) as e:
                results.append(dict(file=str(x), exit=1, stderr=str(e)))
    else:
        exe = shutil.which(a.tool)
        if not exe or not a.approved_version:
            p.error("Reviewed external tool and exact approved version required")
        if subprocess.check_output([exe,"--version"], text=True).strip() != a.approved_version:
            p.error("Version mismatch")
        if a.tool == "ruff":
            for x in py:
                run([exe,"check","--isolated","--select","E9,F63,F7,F82",str(x)])
        else:
            if not a.database:
                p.error("Actual compile_commands.json required")
            db = a.database.resolve()
            entries = json.loads(db.read_text(encoding="utf-8"))
            allowed = { (ROOT / x).resolve() for x in paths if x.startswith(("tulip/shared/","tulip/esp32s3/","tulip/windows/")) and x.endswith((".c",".cpp",".cc")) }
            selected = sorted({(Path(e["directory"])/e["file"]).resolve() for e in entries} & allowed)
            if not selected:
                p.error("No matching translation units")
            for x in selected:
                if a.tool == "cppcheck":
                    run([exe,"--project="+str(db),"--file-filter="+x.as_posix(),"--enable=warning,performance,portability","--error-exitcode=1"])
                else:
                    run([exe,"-p",str(db.parent),"--checks=-*,clang-analyzer-*","--warnings-as-errors=*",str(x)])
    report = json.dumps(dict(tool=a.tool, python=sys.version, revision=subprocess.check_output(["git","rev-parse","HEAD"],cwd=ROOT,text=True).strip(), python_files=len(py), results=results),indent=2)
    if a.report:
        a.report.parent.mkdir(parents=True,exist_ok=True)
        a.report.write_text(report+"\n",encoding="utf-8")
    print(report)
    return int(any(r["exit"] for r in results))

if __name__ == "__main__":
    sys.exit(main())
