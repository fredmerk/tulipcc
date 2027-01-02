# NO-TP instrument template

[NO-TP](instrument.c) is an independently loadable sine voice with one Level
control and one factory sound. The host supplies the parameter surface,
numbered presets and the [common Modula controls](../../docs/INSTRUMENTS.md#common-modula-header).
Start with the [instrument guide](../../docs/INSTRUMENTS.md)
and follow the [SDK workflow](../README.md) for both target toolchains.

1. Copy `instrument.c` to a new instrument directory. Pass a new stable
   `--id` and `--name` when packaging. Keep the same ID for later versions so
   the host can find that instrument's sounds and MIDI session.
2. Adapt `template_state`, the `DESCRIBE`/`DETAIL` entries and the
   `PARAMETER`/`READ` paths together. Keep the descriptor IDs and ranges
   consistent with the runtime validation and factory defaults.
3. Adapt `factory`, `valid`, `apply` and the bank schema to the new sound
   record. Keep `CAPTURE`, `RESTORE` and Save in agreement with that record.
   `START`, `NOTE` and `STOP` show how to open a voice through the host,
   forward notes and release it before unload.
4. Build an independent package for each target. Stage `instrument.mxp`
   through the [maintenance workflow](../README.md#install-play-and-transfer).
   Check the displayed digest, install into an empty bank and select it via
   the common mark. Exercise MIDI, Level and one preset recall before doing
   additional validation chosen for the actual change.

To add a custom screen later, use the [panel contract](../sdk/panel.h) and the
[NO-YU example](../noyu/README.md). The template itself needs no panel code.
Choose [optional graphical resources](../../docs/INSTRUMENTS.md#optional-graphical-resources)
only when the new panel needs them.
