"""Prepare the pinned AMY sources for the Modula checked-core builds."""

import hashlib
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

PIN = "a3bd14b6c6594ac01ee075e30e07c511bb89c471"
ROOT = Path(__file__).resolve().parent.parent
AMY = ROOT / "amy"
PATCHES = (
    ROOT / "tools/amy_core_init_a3bd14b.patch",
    ROOT / "tools/amy_esp_i2s_a3bd14b.patch",
    ROOT / "tools/amy_lifecycle_b3c1a_a3bd14b.patch",
    ROOT / "tools/amy_live_edit_a3bd14b.patch",
)


def git(*args):
    return subprocess.check_output(["git", "-C", str(AMY), *args])


def blob_id(data):
    return hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()


def exclude_juno_factory_bank(stage):
    """Empty the inherited slots in the verified copy, keeping all later IDs."""
    count = 128
    header = stage / "patches.h"
    source = header.read_bytes().decode("ascii")
    commands, separator, oscillator_table = source.partition(
        "const uint16_t patch_oscs[391] PROGMEM = {\n"
    )
    entries = list(re.finditer(r'^\t/\* (\d+): Juno [^\n]* \*/ "[^\n]*",\n',
                               commands, re.MULTILINE))
    if not separator or [int(entry[1]) for entry in entries] != list(range(count)):
        raise RuntimeError("Unexpected pinned AMY factory patch table")
    if any(left.end() != right.start() for left, right in zip(entries, entries[1:])):
        raise RuntimeError("Pinned AMY factory patch entries are not contiguous")
    if not oscillator_table.startswith("6," * count):
        raise RuntimeError("Unexpected pinned AMY factory oscillator counts")
    commands = (commands[:entries[0].start()] + "\tNULL,\n" * count
                + commands[entries[-1].end():])
    oscillator_table = "0," * count + oscillator_table[2 * count:]
    header.write_bytes((commands + separator + oscillator_table).encode("ascii"))

    # The pinned loader normally checks the table after touching live voices.
    # Reject the deliberately excluded slots before any voice mutation.
    loader = stage / "patches.c"
    code = loader.read_bytes().replace(b"\r\n", b"\n")
    anchor = b'    peek_stack("load_patch");\n'
    if code.count(anchor) != 1:
        raise RuntimeError("Unexpected pinned AMY patch loader")
    guard = (f"    if (e->patch_number < {count} && patch_commands[e->patch_number] == NULL) {{\n"
             '        fprintf(stderr, "Excluded native factory patch %u\\n", (unsigned)e->patch_number);\n'
             "        return;\n"
             "    }\n").encode("ascii")
    loader.write_bytes(code.replace(anchor, anchor + guard, 1))


def support_noju_recall(stage):
    instrument = stage / "instrument.c"
    code = instrument.read_bytes().replace(b"\r\n", b"\n")
    anchor = b"int instrument_get_bus(int instrument_number) {\n"
    idle_query = b"""/* Also require render silence and an empty event queue at the call site. */
bool modula_amy_instrument_idle(int instrument_number) {
    if (!instrument_number_exists(instrument_number, NULL)) return false;
    const struct instrument_info *instrument = instruments[instrument_number];
    if (instrument->in_sustain || !voice_fifo_empty(instrument->active_voices)) return false;
    for (uint8_t voice = 0; voice < instrument->num_voices; ++voice) {
        if (instrument->note_per_voice[voice] != _INSTRUMENT_NO_NOTE ||
            instrument->pending_release[voice]) return false;
    }
    return true;
}

"""
    if code.count(anchor) != 1:
        raise RuntimeError("Unexpected pinned AMY instrument implementation")
    instrument.write_bytes(code.replace(anchor, idle_query + anchor, 1))

    # Registration can fail after assigning voices. Return the orphaned
    # assignments while the loader still has their IDs.
    loader = stage / "patches.c"
    code = loader.read_bytes()
    anchor = b"        instrument_add_new(e->synth, num_voices, voices, stored_patch_number, oscs_per_voice, bus, flags);\n"
    if code.count(anchor) != 1:
        raise RuntimeError("Unexpected pinned AMY instrument registration")
    loader.write_bytes(code.replace(anchor, anchor + b"""        if (!instrument_number_exists(e->synth, NULL)) {
            for (uint8_t v = 0; v < num_voices; ++v) release_voice_oscs(voices[v], e->time);
            instrument_release(e->synth);
            goto done;
        }
""", 1))


def expose_queue_try_lock(stage):
    engine = stage / "amy.c"
    code = engine.read_bytes().replace(b"\r\n", b"\n")
    anchor = b"void amy_release_lock() {\n"
    if code.count(anchor) != 1:
        raise RuntimeError("Unexpected pinned AMY queue lock")
    engine.write_bytes(code.replace(anchor, b"""bool modula_amy_try_grab_queue_lock(void) {
    return lock_try(&amy_queue_lock, 0);
}

""" + anchor, 1))


def add_native_render_boundary(stage):
    # Both native render owners hold the render lock here. On R11 the
    # hook must finish before the other core is notified.
    hook = (b"    if (amy_global.config.amy_external_pre_render_hook)\n"
            b"        amy_global.config.amy_external_pre_render_hook();\n")
    edits = (
        # Only the supervised ESP owner substitutes a checked cold reset for
        # the asynchronous reset event, stderr and queued warning tones.
        ("amy.h", b"#define AMY_ESP_ERR_DRIVER_STATE (-17)\n",
         b"#define AMY_ESP_ERR_OVERLOAD (-18)\nvoid amy_esp_audio_overload(float load);\n"),
        ("i2s.c", b"amy_err_t amy_esp_audio_set_fault_notifier(amy_esp_audio_fault_fn fn, void *context) {\n",
         b"void amy_esp_audio_overload(float load) {\n"
         b"    (void)load;\n    backend_fail(AMY_ESP_ERR_OVERLOAD);\n}\n\n"),
        ("api.c", b'    fprintf(stderr, "AMY: CPU overload (render %" PRIu32 " us > %" PRIu32 " threshold), resetting synth\\n", amy_global.render_us, amy_global.overload_threshold_us);\n',
         b"#ifdef ESP_PLATFORM\n"
         b"    if (amy_global.config.amy_external_overload_hook == amy_esp_audio_overload) {\n"
         b"        amy_esp_audio_overload(amy_get_render_load());\n        return;\n    }\n#endif\n"),
        ("amy.h", b"    void (*amy_external_block_done_hook)(void);\n",
         b"    /* Once per native block, with the render lock held, before oscillator work. */\n"
         b"    void (*amy_external_pre_render_hook)(void);\n"),
        ("api.c", b"    c.amy_external_block_done_hook = NULL;\n",
         b"    c.amy_external_pre_render_hook = NULL;\n"),
        ("api.c", b"    amy_render(0, AMY_OSCS, 0);\n", hook),
        ("i2s.c", b"        // Render on whichever cores we have available.\n",
         b"    " + hook.replace(b"\n        ", b"\n            ")),
    )
    for name, anchor, insertion in edits:
        path = stage / name
        source = path.read_bytes().replace(b"\r\n", b"\n")
        if source.count(anchor) != 1:
            raise RuntimeError(f"Unexpected pinned AMY native render boundary in {name}")
        path.write_bytes(source.replace(anchor, insertion + anchor, 1))


def prepare(output):
    if git("rev-parse", "HEAD").decode().strip() != PIN:
        raise RuntimeError(f"Checked AMY core requires {PIN}")

    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as directory:
        stage = Path(directory)
        # Copy the C sources and headers together so quoted includes resolve
        # against the same checked declarations in every translation unit.
        for entry in git("ls-tree", f"{PIN}:src").decode().splitlines():
            metadata, name = entry.split("\t")
            mode, kind, expected = metadata.split()
            if kind != "blob" or Path(name).suffix not in {".c", ".h", ".inc"}:
                continue
            original = (AMY / "src" / name).read_bytes()
            if blob_id(original) != expected:
                original = original.replace(b"\r\n", b"\n")
            if blob_id(original) != expected:
                raise RuntimeError(f"AMY source differs from {PIN}: src/{name}")
            (stage / name).write_bytes(original)

        # Apply within the staging directory, independently of the worktree.
        env = dict(os.environ, GIT_CEILING_DIRECTORIES=str(stage.parent))
        for patch in PATCHES:
            patch_data = patch.read_bytes().replace(b"\r\n", b"\n")
            for options in (["--check"], []):
                subprocess.run(
                    ["git", "apply", *options, "-"],
                    input=patch_data, cwd=stage, env=env, check=True,
                )
        exclude_juno_factory_bank(stage)
        support_noju_recall(stage)
        expose_queue_try_lock(stage)
        add_native_render_boundary(stage)
        for source in stage.iterdir():
            target = output / source.name
            data = source.read_bytes()
            if not target.exists() or target.read_bytes() != data:
                target.write_bytes(data)


if __name__ == "__main__":
    prepare(Path(sys.argv[1]).resolve())
