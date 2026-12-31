# SPDX-License-Identifier: MIT
"""Exercise the R11 reset edit offline with the existing Windows Release harness."""
import hashlib
from pathlib import Path
import subprocess
import tempfile

from noju_gain_001 import measure as m
from prepare_amy_core import prepare

# RELEASE_LICENSE_002, verified against the final #43 renders.
PCM = {
    "0": "04418369779a82d483a8fe17f47002a842459eb059b6e797a9f4350eabf841a8",
    "3": "380a2fd55ce550b06e7c9cebaa62977a1817c0ab9c1f511192f3f81e61293dee",
    "5": "29c313f077ff3f65aef7740c0a9f07fc9ec13cbc22d1de93cb8f83ec64f293d6",
}


def run(tmp):
    core = tmp / "core"
    prepare(core, r11=True)
    # Observe the real generator in the test translation unit only.
    (tmp / "rng.c").write_text("""#include "oscillators.c"
uint64_t test_state(void) { return rand_state; }
int32_t test_next(void) { return my_mrand48(); }
""")
    (tmp / "reset.c").write_text("""#define main original_main
#include "test_amy_core.c"
#undef main
uint64_t test_state(void);
int32_t test_next(void);
int main(void) {
    if (getenv("MODULA_TEST_PCM")) return original_main();
    begin(0, 0);
    assert(amy_core_init(offline_config()) == AMY_OK);
    srand(123);
    int expected = rand();
    srand(123);
    int32_t seq[32];
    for (int pass = 0; pass < 2; ++pass) {
        my_srand48(pass + 1);
        assert(amy_reset_oscs());
        assert(test_state() == ((uint64_t)517730 << 32));
        for (int i = 0; i < 32; ++i) {
            int32_t sample = test_next();
            if (pass) assert(sample == seq[i]);
            else seq[i] = sample;
        }
        assert(seq[0] != seq[1]);
    }
    // The Windows header maps libc srand48 to srand.
    assert(rand() == expected);
    assert(amy_core_deinit() == AMY_OK);
    return 0;
}
""")
    args = (m.OBJ / "link-args.txt").read_text()
    prefix = m.OBJ.relative_to(m.WINDOWS).as_posix()
    for old, source in (("amy/src/amy.o", core / "amy.c"),
                        ("amy/src/oscillators.o", tmp / "rng.c"),
                        ("tulip/windows/main.o", tmp / "reset.c")):
        obj = tmp / (source.stem + ".o")
        subprocess.run([m.GCC, "-std=gnu99", "-Os", *m.CONFIG, "-I" + str(core),
                        "-I" + str(m.ROOT / "tools"), "-I../shared", "-I.", "-c",
                        source, "-o", obj], cwd=m.WINDOWS, env=m.ENV, check=True)
        assert args.count(prefix + "/" + old) == 1
        args = args.replace(prefix + "/" + old, '"' + obj.as_posix() + '"')
    args = args.replace("-mwindows", "") + " " + " ".join("-Wl,--wrap=" + s for s in m.WRAPPED)
    rsp = tmp / "link.txt"
    rsp.write_text(args)
    exe = tmp / "reset.exe"
    subprocess.run([m.GCC, "-o", exe, "@" + str(rsp)], cwd=m.WINDOWS, env=m.ENV, check=True)
    env = dict(m.ENV)
    env.pop("MODULA_TEST_PCM", None)
    subprocess.run([exe], env=env, cwd=tmp, check=True)
    print("PASS reset, state, sequence and independent libc RNG")
    pcm = tmp / "offline.pcm"
    for noise, expected in PCM.items():
        env.update(MODULA_TEST_NOISE=noise, MODULA_TEST_PCM=str(pcm))
        subprocess.run([exe], env=env, cwd=tmp, check=True)
        actual = hashlib.sha256(pcm.read_bytes()).hexdigest()
        assert actual == expected, (noise, actual)
        print("PASS Noise", noise, actual)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        run(Path(directory))
