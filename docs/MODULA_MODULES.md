# Static instrument module API

Define an immutable `modula_module_descriptor` for each instrument, add its
source to the native Windows Makefile, and add the descriptor's address to the
registry in `tulip/shared/modula/module_registry.c`. Descriptors
carry a stable identifier, display name, version string, state requirements and
four callbacks. The registry owns the table for the lifetime of the process.
`modula_module_count()` and `modula_module_at(index)` enumerate the table in
declaration order. An out-of-range index returns `NULL`.

The descriptor validator requires nonempty metadata, all four callbacks, a
state size of 1–1,024 bytes and a power-of-two alignment of 1–16 bytes. One
static, 16-byte-aligned slot holds the current instrument. Each successful
load starts with zeroed bytes. Callbacks borrow the state range for the duration
of the call. Use `memcpy` to transfer typed values to and from this byte array.

| Call | Required state | Effect on success |
| --- | --- | --- |
| `modula_module_load(index)` | Empty | Validates the descriptor, initializes the slot and leaves the module inactive |
| `modula_module_activate()` | Inactive | Invokes `activate` and marks the module active |
| `modula_module_deactivate()` | Active | Invokes `deactivate` and marks the module inactive |
| `modula_module_unload()` | Inactive | Invokes `deinit`, clears the slot and makes it available for reuse |

A failed `init` must release any resources it acquired before returning `false`.
The framework clears the slot and returns `MODULA_MODULE_INIT_FAILED` in that
case. An invalid lifecycle transition returns `MODULA_MODULE_BAD_STATE`.
An `activate` callback returns `true` once its active resources are ready. On
failure it releases any resources acquired during the attempt and returns
`false`. The framework returns `MODULA_MODULE_ACTIVATE_FAILED` and leaves the
slot inactive for retry or unload.
Lifecycle calls and callbacks belong to one serialized control context.
Callbacks must leave lifecycle calls to that owner.

Two 16-byte canaries border the module's requested state range. The framework
checks them before and after callbacks. A changed canary latches
`MODULA_MODULE_CORRUPT` for all subsequent lifecycle calls and stops further
callback dispatch until process restart.
