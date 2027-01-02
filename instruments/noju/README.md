# NOJU

NOJU is the reference for a conventional Modula synth with two tone lanes,
filter and envelope controls, and Noise. Use the [instrument guide](../../docs/INSTRUMENTS.md)
for shared rules and the [SDK workflow](../README.md) for independent builds
and installation.

- [Instrument entry](instrument.c) adapts the same [sound implementation](../../tulip/shared/modula/noju_module.c)
  used by the static product. `describe` exposes the IDs, ranges and defaults
  to the host. NOJU's default Noise assignment is MIDI CC2.
- The [parameter table](../../tulip/shared/modula/noju_parameters.h) and sound
  encoder are the persistent contract. The preset library owns slot validation
  and storage. NOJU supplies the factory bank and the migration rules for
  earlier records. Note routing and MIDI-session persistence are host services.
- [The panel adapter](panel_impl.h) binds the musical controls of the
  [NOJU view](../../tulip/shared/modula_ui/noju_view.c). It copies gestures and
  acknowledged values between the LVGL and control owners. Modular supplies
  the [header and named presets](../../docs/INSTRUMENTS.md#common-modula-header).

Use [NO-TP](../template/README.md) for a new module skeleton and
[NO-YU](../noyu/README.md) for a panel that lays out its own musical controls.
