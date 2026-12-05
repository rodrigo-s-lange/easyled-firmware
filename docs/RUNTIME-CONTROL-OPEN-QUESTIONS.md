# set_runtime v2 -- open question for the backend (05/12/2026)

## Context

`feat/runtime-control-firmware-slice1`'s 05/12/2026 fix round corrected two
contract-level bugs found by review (see `PARECER-CODEX.md` and
`post-f629bc5/RESUMO-EXECUTIVO.md`):

1. `seed()` left `color_count=0`, so the device's `state.runtime` report
   carried `colors: []` on every boot/reseed. The real backend parser
   (`runtimectl.ParseReported`/`colorsField`, easyled-platform `20ec204`)
   requires 1..3 real colour strings on every segment and rejects an empty
   array outright. Fixed: `seed()` now always populates `color_count`/
   `colors[]` from the baseline's own 3 colour slots; a separate
   `color_override` flag (not `color_count`) gates whether `materialize()`
   disturbs the baseline's own colour SOURCE (palette vs explicit) -- a
   brightness-only patch no longer flips a palette segment to COLORS.
2. `SeedReason::ConfigChanged` used to advance `revision_` by 1 locally.
   Traced against the real backend source
   (`easyled-platform-runtime-control-20261129`,
   `ingestion/ingestor.go:handleState`): the backend rejects, PERMANENTLY
   (no resync path), any device report whose `runtime.revision` exceeds its
   own `desired_revision` counter (`"runtime_revision_ahead"`). A locally
   invented `+1` on a mid-boot reconfiguration can exceed that counter.
   Fixed: `ConfigChanged` now leaves `revision_` completely untouched.

## The question

Leaving `revision_` untouched across a `ConfigChanged` reseed closes the
`runtime_revision_ahead` self-lockout, but reopens a narrower race the
`+1` scheme had (incompletely) covered:

An already-in-flight `set_runtime` command, computed by the backend against
the PRE-reconfiguration topology and already sitting in the broker/outbox
when a durable `apply_config`/`activate_preset` lands on the device, carries
a `base_revision` that -- because the device's own `revision()` did not
move -- can still equal the device's CURRENT (post-reconfig) revision. It
then passes `Executor::execute()`'s `base_revision` check. If the patch
targets only global `on`/`brightness` (no `segment_index` for
`RuntimeState::apply()`'s own segment-existence check to reject), it is
applied onto the NEW topology even though the backend computed it against
the OLD one.

The backend's own `CreateSetRuntime` step 9 (`runtimectl.Diff` mismatch ->
"stale intent" reset against the device's freshly reported topology) only
protects commands ISSUED after the backend has observed the new topology
via a `state` report -- not one already dispatched before the device-local
reconfiguration happened. `hardware_binding_id`/`base_boot_counter` cannot
help either: a durable reconfiguration does not change the boot.

**Is there an existing field or mechanism (e.g. a config/topology
generation counter the device should echo back, or a server-side rule we
missed) meant to close this specific gap?** If not, is it acceptable as a
known, narrow limitation under the backend's own "one `set_runtime`
operation in flight per device" rule, or
should a new field be proposed through the normal ADR-0010 change process?

The backend TTL (default 30 s) bounds its own dispatch/retry lifecycle. It
does not recall a PUBLISH already handed to the transport or impose a
receiver deadline; it must not be cited as proof that this race expires
on the device.

This firmware round did not invent a field or alter the backend to close
this gap -- see `components/pixels_runtime_control/include/
pixels_runtime_control.hpp`'s `SeedReason` doc and
`validation_runtime_control/main/main.cpp`'s Section 13 comment for where
this is tracked in code.
