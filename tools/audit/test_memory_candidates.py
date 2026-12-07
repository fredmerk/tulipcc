# SPDX-License-Identifier: MIT
"""Compile exact candidate hunk bodies against isolated C stubs, not firmware."""
import argparse
from pathlib import Path
import subprocess
import tempfile


def added(path):
    return '\n'.join(line[1:] for line in path.read_text().splitlines()
                     if line.startswith('+') and not line.startswith('+++'))


def run(candidates, cc):
    png = added(candidates / 'H1-MEM-001-002.patch')
    alloc = added(candidates / 'H1-MEM-009.patch').split('\n#endif')[0]
    source = r'''
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static unsigned scenario, writes, releases, cleanups;
static uint8_t pixel, encoded;
static unsigned lodepng_encode(uint8_t **out, size_t *n,
                               uint8_t *image, unsigned w, unsigned h, int *state) {
    (void)image; (void)w; (void)h; (void)state;
    *out = scenario == 2 ? NULL : &encoded;
    *n = scenario == 3 ? 0 : 1;
#if SIZE_MAX > UINT32_MAX
    if (scenario == 4) *n = (size_t)UINT32_MAX + 1;
#endif
    return scenario == 1 ? 83 : 0;
}
static void lodepng_state_cleanup(int *state) { (void)state; ++cleanups; }
static void write_file(char *name, uint8_t *data, uint32_t len, int binary) {
    assert(name && data == &encoded && len == 1 && binary == 1); ++writes;
}
static void free_caps(void *ptr) { (void)ptr; ++releases; }
static void screenshot_candidate(void) {
    char screenshot_fn[] = "test.png";
    uint8_t *bg_tfb = &pixel, *screenshot_bb = &pixel;
    int err, state = 0;
    unsigned w = 1, h = 1;
''' + png + r'''
}
static void *calloc_candidate(uint32_t count, uint32_t size) {
''' + alloc + r'''
}
int main(void) {
    unsigned cases = sizeof(size_t) > 4 ? 5 : 4;
    for (scenario = 0; scenario < cases; ++scenario) {
        writes = releases = cleanups = 0;
        screenshot_candidate();
        assert(writes == (scenario == 0 ? 1u : 0u));
        assert(releases == 2 && cleanups == 1);
    }
    unsigned char *p = calloc_candidate(31, 7);
    assert(p != NULL);
    for (unsigned i = 0; i < 217; ++i) assert(p[i] == 0);
    free(p);
    puts("PASS: candidate PNG success/failure/size and calloc zero initialization");
    return 0;
}
'''
    with tempfile.TemporaryDirectory() as directory:
        src = Path(directory) / 'candidate.c'
        exe = Path(directory) / 'candidate.exe'
        src.write_text(source)
        subprocess.run([cc, '-std=c99', '-Wall', '-Wextra', '-Werror',
                        str(src), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', required=True, help='Existing reviewed C compiler')
    parser.add_argument('--candidates', type=Path, default=Path(__file__).resolve().parents[2] / 'docs/hardening/candidates')
    args = parser.parse_args()
    run(args.candidates, args.cc)
