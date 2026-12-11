"""Exercise build identity against real disposable Git repositories."""
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

from build_identity import generate, write_changed


class IdentityTests(unittest.TestCase):
    def test_clean_dirty_and_configuration(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            def git(*args):
                return subprocess.check_output(["git", "-C", directory, *args],
                                               stderr=subprocess.STDOUT, text=True).strip()
            git("init")
            (root / "VERSION").write_text("0.0.0-dev\n")
            git("add", "VERSION")
            git("-c", "user.name=M0 Test", "-c", "user.email=test@example.invalid",
                "commit", "-m", "fixture")
            identity = generate(root, "Debug")
            self.assertFalse(identity["dirty"])
            self.assertEqual(identity["revision"], git("rev-parse", "HEAD"))
            self.assertEqual(generate(root, "Release")["configuration"], "Release")
            (root / "untracked.txt").write_text("dirty")
            self.assertTrue(generate(root, "Debug")["dirty"])
            (root / "untracked.txt").unlink()
            (root / "VERSION").write_text("0.0.1-dev\n")
            self.assertTrue(generate(root, "Debug")["dirty"])
            self.assertEqual(generate(root, "Debug")["version"], "0.0.1-dev")
            git("add", "VERSION")
            self.assertTrue(generate(root, "Debug")["dirty"])
            header = root / "generated/header.h"
            write_changed(header, json.dumps(identity))
            timestamp = header.stat().st_mtime_ns
            write_changed(header, json.dumps(identity))
            self.assertEqual(header.stat().st_mtime_ns, timestamp)


if __name__ == "__main__":
    unittest.main(verbosity=2)
