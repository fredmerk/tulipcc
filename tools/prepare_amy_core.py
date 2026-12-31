"""Prepare the pinned AMY sources for the Modula checked-core builds."""

import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess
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


def exclude_factory_content(stage):
    """Preserve the pinned ROM indices. Only piano and AMYboard are independent."""
    header = stage / "patches.h"
    lines = header.read_bytes().decode("ascii").splitlines()
    keep = [line for line in lines if line.startswith(("\t/* 256:", "\t/* 257:"))]
    counts = lines[-3].split(",")
    if (len(keep) != 2 or counts[256:258] != ["25", "4"] or
            len(counts) != 392 or "patch_commands[391]" not in lines[5] or
            "patch_oscs[391]" not in lines[-4]):
        raise RuntimeError("Unexpected pinned ROM layout")
    commands = ["\tNULL,"] * 391
    commands[256:258] = keep
    counts = ["0"] * 256 + counts[256:258] + ["0"] * 133
    header.write_bytes(("\n".join(lines[:6] + commands + ["};", lines[-4], ",".join(counts) + ",",
                                                           "};", "#endif"]) + "\n").encode())
    # Overwrite stale generated headers in incremental build trees as well.
    for name in ("pcm_gamma808.h", "pcm_samples_gamma808.h", "pcm_gamma9001.h"):
        (stage / name).write_bytes(b'#error "No bundled PCM in native Modula"\n')

    def replace(name, old, new):
        path = stage / name
        data = path.read_bytes().replace(b"\r\n", b"\n")
        if data.count(old.encode()) != 1:
            raise RuntimeError("Unexpected pinned content anchor in " + name)
        path.write_bytes(data.replace(old.encode(), new.encode()))

    # Check before settling deltas, changing a bus, allocating voices or
    # processing other fields in the same message. Preserve memory patch IDs.
    replace("amy.h", "extern void pcm_init();",
            "bool modula_missing_patch(uint16_t id);\n"
            "bool modula_missing_pcm(uint16_t id);\nextern void pcm_init();")
    replace("patches.c", "void patches_load_patch(amy_event *e) {", """
bool modula_missing_patch(uint16_t id) {
    return id < _PATCHES_NUM_BUILTIN && patch_commands[id] == NULL;
}

void patches_load_patch(amy_event *e) {
    if (modula_missing_patch(e->patch_number)) return;""")
    check = """
    if (modula_missing_patch(e->patch_number)) return;
    if (AMY_WAVE_IS_PCM(e->wave) && AMY_IS_SET(e->preset) &&
        modula_missing_pcm(e->preset)) return;"""
    for name, anchor in (("api.c", "void amy_add_event(amy_event *e) {"),
                         ("amy.c", '    peek_stack("event_to_deltas");')):
        replace(name, anchor, anchor + check)

    # AMY_NO_BUILTIN_PCM also skips initialization and rendering of user
    # samples upstream. Keep those paths active, without a ROM fallback.
    replace("amy.c", "if (pcm_samples) {\n        pcm_init();", "{\n        pcm_init();")
    replace("amy.c", "                if(pcm_samples)\n                    if (AMY_WAVE_IS_PCM",
            "                if (AMY_WAVE_IS_PCM")
    replace("envelope.c", "    if(pcm_samples)\n        if(synth[mod_osc]->wave == PCM)",
            "    if(synth[mod_osc]->wave == PCM)")
    replace("pcm.c", "    if (preset_number >= pcm_samples) preset_number = 0;",
            "    if (preset_number >= pcm_samples) return NULL;")
    replace("pcm.c", "void pcm_note_on(uint16_t osc) {", """
bool modula_missing_pcm(uint16_t id) {
    return get_preset_for_preset_number(id, NULL) == NULL;
}

void pcm_note_on(uint16_t osc) {""")
    lookup = "get_preset_for_preset_number(synth[osc]->preset, &rom_local);\n"
    by_file = "        if (preset->type == AMY_PCM_TYPE_FILE) {"
    replace("pcm.c", lookup + by_file, lookup + "        if (!preset) return;\n" + by_file)
    replace("pcm.c", "        // fit= notes render through the granular stretch engine instead.",
            "        if (!preset) return 0;")
    replace("amy.c", "        if (pcm_loop_config_allowed(d->osc, mode, preset, setting_mode)) {",
            "        if (!setting_mode && AMY_WAVE_IS_PCM(synth[d->osc]->wave) &&\n"
            "            modula_missing_pcm(preset)) return;\n"
            "        if (pcm_loop_config_allowed(d->osc, mode, preset, setting_mode)) {")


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


def use_amy_noise_seed(stage):
    # Native R11 has no libc rand48 consumer. Only AMY's own seed drives audio.
    engine = stage / "amy.c"
    data = engine.read_bytes()
    unused = (b"    // Put the noise generator into a known state.\n"
              b"    srand48(517730);\n")
    if data.count(unused) != 1 or data.count(b"    my_srand48(517730);\n") != 1:
        raise RuntimeError("Unexpected pinned AMY noise reset")
    engine.write_bytes(data.replace(unused, b""))


def prepare(output, *, r11=False):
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
        exclude_factory_content(stage)
        support_noju_recall(stage)
        expose_queue_try_lock(stage)
        add_native_render_boundary(stage)
        if r11:
            use_amy_noise_seed(stage)
        for source in stage.iterdir():
            target = output / source.name
            data = source.read_bytes()
            if not target.exists() or target.read_bytes() != data:
                target.write_bytes(data)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--r11", action="store_true", help="keep only the AMY noise seed")
    args = parser.parse_args()
    prepare(args.output.resolve(), r11=args.r11)
