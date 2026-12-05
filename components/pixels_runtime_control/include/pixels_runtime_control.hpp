#pragma once

#include <cstddef>
#include <cstdint>

#include "esp_err.h"
#include "esp_pixels_composer.hpp"
#include "firmware_contract.hpp"
#include "pixels_command_executor.hpp"

// pixels_runtime_control -- first slice of the backend's `set_runtime`
// runtime-control command (ADR-0010, easyled-platform commit `20ec204`,
// shared fixtures in docs/fixtures/runtime-control/ of that worktree).
//
// Deliberately NOT part of pixels_firmware_contract/pixels_command_executor:
// `set_runtime` is volatile (ADR-0010 decision 3 -- "applied means adopted
// by the current runtime, not persisted"), carries a nested nested `patch`
// object no existing flat Command/Candidate struct fits, and must never add
// one byte of .bss to the frozen `validation/` target (772 B free margin,
// README's own words -- "do not add checks here"). This component is an
// entirely separate translation unit, linked only by callers that opt in; it
// changes nothing in pixels_firmware_contract.cpp,
// pixels_command_executor.cpp or pixels_payload_adapter.cpp, so none of the
// three existing QEMU targets that embed those files is touched.
//
// Dispatch: a caller (the application's command-receive path) decides
// per-message whether to route to the existing pixels_executor::Executor
// (apply_config/activate_preset/reboot/ota, entirely unchanged) or to this
// component's Executor (set_runtime only) -- see isSetRuntimeCommand().
// Reuses, rather than re-implements: pixels_firmware::TerminalJournal (same
// 8-slot dedup journal, same instance, so a duplicate command_id replays
// correctly regardless of which executor originally handled it) and
// pixels_executor::EventSink/TimestampSource (the same application-owned
// MQTT/clock boundaries apply_config already uses).

namespace pixels_runtime {

/// Matches esp_pixels_composer::MAX_SEGMENTS -- restated here for the same
/// reason pixels_payload_adapter::kMaxSegments is (this component must not
/// depend on a specific topology beyond the segment-count ceiling). Also the
/// exact bound the backend's own fixtures test ("segment index 32" is
/// invalid; 0..31 is not).
constexpr uint8_t kMaxSegments = esp_pixels_composer::MAX_SEGMENTS;
/// 1..3 colour strings per segment patch, matching ADR-0010 ("colours 1..3
/// strings #RRGGBB; RGBW is refused").
constexpr uint8_t kMaxColors = 3;
/// "#RRGGBB" + trailing NUL, normalized to uppercase hex on successful parse.
constexpr size_t kColorTextBytes = 8;
/// ADR-0010: "the envelope is limited to min(server ceiling,
/// capabilities.runtime_control.max_command_bytes)... roughly 730 bytes for
/// the patch" once the ~290-byte fixed envelope is subtracted. Bounds the
/// `patch` sub-object's own re-parse (see parseRuntimePatch()).
constexpr size_t kMaxPatchBytes = 768;
/// ADR-0010 / shared fixtures: the server ceiling for the whole `cmd`
/// envelope carrying a `set_runtime` payload.
constexpr size_t kMaxCommandBytes = 1024;

/// Stable, wire-compatible rejection categories for one `set_runtime` patch,
/// matching docs/fixtures/runtime-control/patch-refusals.synthetic.json
/// (easyled-platform `20ec204`) exactly -- see patchErrorCode().
enum class PatchError : uint8_t {
    None,
    Malformed,              ///< "patch_malformed": unparseable JSON, non-object, or a duplicate JSON key.
    Empty,                  ///< "patch_empty": a structurally valid object with no recognized field set.
    UnknownField,           ///< "patch_unknown_field": a top-level or segment key outside the closed set.
    NullNotAllowed,         ///< "patch_null_not_allowed": `null` on a field that never means "clear".
    FieldType,              ///< "patch_field_type": wrong JSON type, or a non-integer where one is required.
    OutOfRange,             ///< "patch_out_of_range": a real value outside its field's 0..255 bound, or too many colours.
    SegmentIndexInvalid,    ///< "patch_segment_index_invalid": index outside 0..kMaxSegments-1, or no live segment at that index.
    SegmentDuplicate,       ///< "patch_segment_duplicate": the same segment_index twice in one patch.
    SegmentWithoutChange,   ///< "patch_segment_without_change": a segment entry naming no field at all.
    ColorInvalid,           ///< "patch_color_invalid": not exactly `#RRGGBB` (includes 3-hex and RGBW).
    PaletteUnavailable,     ///< "palette_catalog_unavailable": `palette_id` present at all -- no catalogue exists yet.
};

/// Returns the stable wire-oriented reason code for a patch rejection,
/// exactly as the shared backend fixtures name it.
/// @param error Rejection category.
/// @return Static NUL-terminated reason code.
const char *patchErrorCode(PatchError error);

/// One segment's parsed, structurally-validated (but not yet applied) patch.
/// `has_*` flags are required because, per ADR-0010, "zero and false are
/// explicit values" -- a field's own presence, not its value, decides
/// whether it is part of the patch.
struct SegmentPatch {
    uint8_t segment_index = 0;
    bool has_on = false;
    bool on = false;
    bool has_brightness = false;
    uint8_t brightness = 0;
    bool has_effect_id = false;
    uint8_t effect_id = 0;
    uint8_t color_count = 0; ///< 0 means `colors` was absent from this entry.
    char colors[kMaxColors][kColorTextBytes]{}; ///< Normalized "#RRGGBB" + NUL.
    bool has_speed = false;
    uint8_t speed = 0;
    bool has_intensity = false;
    uint8_t intensity = 0;
};

/// One fully parsed, structurally-validated `set_runtime` patch body (the
/// `payload.patch` object). Segment-existence (does this device actually
/// have a segment at this index) is a separate, semantic check performed by
/// RuntimeState::apply(), not by this parse step.
struct RuntimePatch {
    bool has_on = false;
    bool on = false;
    bool has_brightness = false;
    uint8_t brightness = 0;
    uint8_t segment_count = 0;
    SegmentPatch segments[kMaxSegments]{};
};

/// Parses and structurally validates one complete `patch` JSON object (the
/// bytes of `payload.patch` alone, already extracted from its envelope --
/// see parseSetRuntimeCommand()). Every rule in
/// docs/fixtures/runtime-control/README.md's "Rules a device must follow"
/// and every case in patch-refusals.synthetic.json is enforced exactly;
/// every case in patch-valid.synthetic.json is accepted. Unknown top-level
/// or segment keys are rejected (UnknownField) -- this patch's field set is
/// closed, unlike pixels_payload_adapter's forward-compatible config schema.
/// @param json UTF-8 JSON bytes of the patch object alone; no trailing NUL required.
/// @param size Exact byte count, at most kMaxPatchBytes.
/// @param patch Receives the parsed patch on success only.
/// @param error Receives a stable rejection category; PatchError::None on success.
/// @return ESP_OK, or ESP_ERR_INVALID_ARG/SIZE.
esp_err_t parseRuntimePatch(const char *json, size_t size, RuntimePatch &patch, PatchError &error);

/// Parsed `set_runtime` envelope fields this component owns (the shared
/// pixels_firmware::Command struct is deliberately not extended -- see this
/// header's file comment). Re-parses the same raw command bytes
/// pixels_firmware::extractCommandId() already scanned once for dedup.
struct RuntimeCommand {
    char command_id[pixels_firmware::kUuidBytes + 1]{};
    char requested_at[36]{};
    char actor_type[24]{};
    char actor_id[pixels_firmware::kUuidBytes + 1]{};
    char idempotency_key[97]{};
    uint32_t runtime_revision = 0;
    uint32_t base_revision = 0;
    /// Required (ADR-0010 v2): the hardware binding the sender observed.
    /// Absence is never treated as a wildcard -- parseSetRuntimeCommand()
    /// rejects a payload missing this field the same as any other malformed
    /// envelope.
    char hardware_binding_id[pixels_firmware::kUuidBytes + 1]{};
    /// Required (ADR-0010 v2): the boot the sender observed. Zero is a valid
    /// value (the first boot) and is NOT the same as "field absent" -- a
    /// missing field is still an envelope rejection, not a zero default.
    uint32_t base_boot_counter = 0;
    RuntimePatch patch{};
};

/// Envelope-level rejection categories, mirroring
/// pixels_firmware::ParseError's shape for this command type specifically.
enum class EnvelopeError : uint8_t {
    None,
    MessageTooLarge,
    InvalidJson,
    InvalidEnvelope,
    NotSetRuntime, ///< Parsed, but `type` is not "set_runtime" -- caller routed here by mistake.
    InvalidPatch,  ///< Envelope parsed; see the PatchError this call also received for the exact reason.
};

/// Cheap, side-effect-free check of only the envelope's `type` field, used by
/// the application's dispatch point to decide between this component's
/// Executor and pixels_executor::Executor, before either one commits to a
/// full parse. Never mutates the pixels_firmware::TerminalJournal dedup
/// check -- that still happens once, inside whichever Executor::execute()
/// is actually called.
/// @param json Raw command envelope bytes.
/// @param size Exact byte count, at most kMaxCommandBytes.
/// @return true only when the message parses as JSON and its `type` member
///         is exactly "set_runtime"; false otherwise (including malformed
///         JSON -- the caller's existing executor will reject it the same
///         way it always has).
bool isSetRuntimeCommand(const char *json, size_t size);

/// Parses one complete `set_runtime` envelope: command_id/requested_at/
/// actor/idempotency_key (the same wire shape apply_config uses),
/// payload.runtime_revision/base_revision, and payload.patch (via
/// parseRuntimePatch() on the re-serialized sub-object).
/// @param json Raw command envelope bytes.
/// @param size Exact byte count, at most kMaxCommandBytes.
/// @param command Receives the parsed command on success only.
/// @param error Receives a stable envelope-level rejection category.
/// @param patch_error When error is InvalidPatch, receives the specific patch rejection.
/// @return ESP_OK, or ESP_ERR_INVALID_ARG/SIZE/NOT_SUPPORTED.
esp_err_t parseSetRuntimeCommand(const char *json, size_t size, RuntimeCommand &command,
                                 EnvelopeError &error, PatchError &patch_error);

/// One segment's current effective (reported) runtime values, seeded from
/// the durable baseline scene's topology and overwritten only by accepted
/// `set_runtime` patches -- never persisted (ADR-0010 decision 3).
struct SegmentRuntimeState {
    bool valid = false;        ///< False past the durable baseline's own segment count.
    uint32_t segment_id = 0;   ///< esp_pixels_composer::SegmentSpec::id this index maps to.
    bool on = true;
    uint8_t brightness = 255;
    uint8_t effect_id = 0;
    /// Effective colours to REPORT (1..kMaxColors once seeded at least once;
    /// 0 only on the struct's own default-constructed, never-seeded value).
    /// The backend's reported-state parser requires 1..3 real colour
    /// strings on every segment (`runtimectl.ParseReported`/`colorsField`,
    /// easyled-platform `20ec204`) -- an empty `colors: []` is a hard
    /// rejection, not "no override". seed() always populates this from the
    /// baseline's own `params.color[0..kMaxColors-1]` (every
    /// `esp_pixels_fx::FxParams` carries all three slots regardless of
    /// `color_source`); a patch that explicitly supplies `colors` replaces
    /// both this count and the slots below verbatim (never merged
    /// partially -- matching `runtimectl.Apply()`'s own `g.Colors =
    /// append(...)` whole-replacement semantics). Distinct from
    /// `color_override` below, which alone decides whether materialize()
    /// disturbs the baseline's own colour SOURCE.
    uint8_t color_count = 0;
    char colors[kMaxColors][kColorTextBytes]{};
    /// True only once a `set_runtime` patch has explicitly supplied
    /// `colors` for this segment. Gates materialize()'s colour-source
    /// switch -- kept separate from `color_count` (which is always >0 after
    /// the first seed(), override or not) specifically so a brightness/
    /// speed-only patch never flips a palette-driven segment to
    /// `FX_COLOR_SOURCE_COLORS` (PARECER-CODEX.md F1). Reset to false by
    /// every seed() call, including SeedReason::ConfigChanged -- a new
    /// baseline's own colour source starts untouched again.
    bool color_override = false;
    uint8_t speed = 128;
    uint8_t intensity = 128;
};

/// Distinguishes the two times seed() runs. `Boot` resets `revision()` to 0
/// (ADR-0010: "after a reboot the volatile runtime is lost: the device
/// reports revision 0"). `ConfigChanged` is for a later reseed within the
/// SAME boot, when a new apply_config/activate_preset durably lands --
/// topology/values are reseeded from the new baseline, but `revision()` is
/// left completely UNTOUCHED (neither reset to 0 nor incremented).
///
/// The backend is the sole issuer of `runtime_revision` (its own per-device
/// `desired_revision` counter, easyled-platform `commands/runtime_service.go`
/// `newRev := desiredRev + 1`) and rejects any device report whose revision
/// exceeds what IT last issued (`ingestion/ingestor.go`:
/// `st.Runtime.Revision > desiredRev -> "runtime_revision_ahead"`, which
/// drops the ENTIRE `state` message, not just the runtime fragment). A
/// device-invented local increment on ConfigChanged (an earlier revision of
/// this comment/code) could exceed the backend's own counter and cause a
/// PERMANENT rejection of every subsequent state report -- confirmed by
/// tracing `handle State()`: there is no resync path once a report is
/// rejected as `runtime_revision_ahead`. Leaving `revision()` untouched can
/// never exceed what was already accepted, so it never trips that check.
///
/// Known residual gap, NOT solved by this scheme (and not something this
/// firmware invents a fix for -- see
/// `docs/RUNTIME-CONTROL-OPEN-QUESTIONS.md`): an already-in-flight
/// `set_runtime` command computed against the PRE-reconfiguration topology,
/// whose `base_revision` happens to equal the still-unchanged `revision()`,
/// could still be accepted by `Executor::execute()`'s base_revision check
/// after a ConfigChanged reseed, and materialize() onto the NEW topology if
/// its patch does not reference a now-invalid `segment_index` (a global
/// `on`/`brightness`-only patch has no segment index to invalidate). The
/// backend's own `CreateSetRuntime` step 9 (`runtimectl.Diff` mismatch ->
/// "stale intent" reset) only protects commands ISSUED after the backend
/// observes the new topology, not one already in the outbox/broker when the
/// reconfiguration happens boot-locally.
enum class SeedReason {
    Boot,
    ConfigChanged,
};

/// Volatile (never NVS-persisted) effective runtime state for the whole
/// device: one global on/brightness plus one entry per durable segment.
/// `revision()` starts at 0 on every boot/seed(SeedReason::Boot) and
/// increments by exactly 1 per successfully applied patch (apply()'s own
/// adoption of the backend's `runtime_revision` verbatim) -- see
/// `SeedReason::ConfigChanged`'s own doc for why a later reseed within the
/// same boot leaves it untouched instead of advancing or resetting it.
class RuntimeState {
public:
    /// Resets the effective state from the durable baseline scene's own
    /// topology (segment identity, geometry-implied count, and starting
    /// brightness/effect/colour/speed/intensity values; per-segment colour
    /// source/colours are left at the baseline's own values until a later
    /// patch explicitly supplies colours -- see materialize()). Call once at
    /// boot after durable restore with `reason = Boot`, and again with
    /// `reason = ConfigChanged` whenever a NEW apply_config/activate_preset
    /// durably lands later (a structural configuration change invalidates
    /// any in-flight volatile overlay).
    /// @param baseline The durably-confirmed scene (e.g.
    ///        TransactionalPixelActivationTarget's own active scene).
    /// @param reason Boot (resets revision to 0) or ConfigChanged (leaves
    ///        revision completely untouched -- see SeedReason's own doc).
    void seed(const esp_pixels_composer::AtScene &baseline, SeedReason reason = SeedReason::Boot);

    /// Current revision; 0 means "never successfully patched since seed()".
    uint32_t revision() const { return revision_; }

    /// Validates patch semantics this parse step cannot (segment existence)
    /// and, only on full success, builds the would-be next state into
    /// `candidate` -- every field staged on a working copy first, nothing
    /// half-applied on a failure -- WITHOUT mutating this object. The
    /// candidate's revision() is exactly `runtime_revision` (the command's
    /// own payload.runtime_revision, supplied by the backend's monotonic
    /// ETag), never a local increment: the backend may hand out
    /// base_revision=0 / runtime_revision=3 across a reboot, and the
    /// eventual command_applied ACK and the device's own effective
    /// revision() must both report 3, not 1.
    ///
    /// Deliberately does not commit `candidate` into `*this` and does not
    /// touch the compositor -- the caller (Executor::execute()) must
    /// materialize() the CANDIDATE, hand it to
    /// pixels_control::PixelRuntimeBackend::apply(), and only promote
    /// `candidate` into the live state after that confirms adoption. Promoting
    /// before confirmation would leave RAM holding a colour/brightness/
    /// revision an `activation_failed` event says was never adopted.
    /// @param patch Already structurally validated (parseRuntimePatch()) patch.
    /// @param runtime_revision The command's own payload.runtime_revision;
    ///        becomes candidate.revision() verbatim on success.
    /// @param error Receives SegmentIndexInvalid on the one additional
    ///        semantic check this method performs; untouched on success.
    /// @param candidate Receives the fully-built next state on success only;
    ///        untouched on failure.
    /// @return ESP_OK on success, ESP_ERR_INVALID_ARG when a segment_index
    ///         does not address a live baseline segment.
    esp_err_t apply(const RuntimePatch &patch, uint32_t runtime_revision, PatchError &error,
                    RuntimeState &candidate) const;

    /// Builds the scene to hand to the compositor: baseline topology/
    /// geometry/identity verbatim, with brightness/effect_id/speed/intensity
    /// overridden per this object's current effective values. Colour source
    /// and colour slots are left exactly as the baseline carries them unless
    /// `color_override` is true for this segment (a patch has explicitly
    /// supplied `colors`), in which case all `color_count` accepted slots
    /// (1..3) are applied and the source switches to
    /// `FX_COLOR_SOURCE_COLORS` -- a brightness/speed-only patch never
    /// disturbs a palette-sourced segment, even though `color_count` itself
    /// is already >0 at that point (populated by seed() for reporting, see
    /// `SegmentRuntimeState::color_count`'s own doc). `on == false` (global or
    /// per-segment) materializes as brightness 0 while the stored brightness
    /// field itself is untouched -- ADR-0010's "on=false keeps brightness...
    /// on=true restores them".
    /// @param baseline The same durable scene seed() was last called with.
    /// @param out Receives the materialized scene.
    void materialize(const esp_pixels_composer::AtScene &baseline,
                     esp_pixels_composer::AtScene &out) const;

    bool on() const { return on_; }
    uint8_t brightness() const { return brightness_; }
    uint8_t segmentCount() const { return segment_count_; }
    const SegmentRuntimeState &segment(uint8_t index) const { return segments_[index]; }

private:
    uint32_t revision_ = 0;
    bool on_ = true;
    uint8_t brightness_ = 255;
    uint8_t segment_count_ = 0;
    SegmentRuntimeState segments_[kMaxSegments]{};
};

/// Serializes one `set_runtime` terminal/intermediate event
/// (command_received/accepted/rejected/applied/failed), matching
/// docs/fixtures/runtime-control/event-command-applied.runtime.synthetic.json
/// and its *.failed/*.rejected siblings exactly: `command_applied` MUST
/// carry `payload.runtime_revision`; `command_rejected`/`command_failed`
/// carry `payload.runtime_revision` and `payload.reason_code` (never
/// `message` -- the shared fixtures carry no such field for this command
/// type, unlike pixels_firmware::serializeEvent()'s own apply_config shape).
/// Deliberately not pixels_firmware::serializeEvent(): that function's
/// fixed shape has no field for runtime_revision and this component must
/// not add .bss to the frozen validation/ target -- see this header's file
/// comment.
/// @param type Event type; CommandReceived/CommandAccepted carry no extra payload field.
/// @param device_id This device's own canonical UUID.
/// @param command_id The command's UUID.
/// @param event_at RFC3339 UTC timestamp.
/// @param runtime_revision The command's own payload.runtime_revision.
/// @param reason_code Required (and only used) for CommandRejected/CommandFailed.
/// @param output Destination buffer.
/// @param capacity Destination capacity, including the trailing NUL.
/// @param size Receives JSON byte count, excluding the trailing NUL.
/// @return ESP_OK, ESP_ERR_INVALID_ARG, ESP_ERR_NO_MEM, or ESP_ERR_INVALID_SIZE.
esp_err_t serializeRuntimeEvent(pixels_firmware::EventType type, const char *device_id,
                                const char *command_id, const char *event_at,
                                uint32_t runtime_revision, const char *reason_code, char *output,
                                size_t capacity, size_t &size);

/// Worst-case byte length of ONE serializeRuntimeObject() segment entry:
/// `{"segment_index":255,"on":false,"brightness":255,"effect_id":255,
/// "colors":["#RRGGBB","#RRGGBB","#RRGGBB"],"speed":255,"intensity":255}`
/// measures 133 bytes (segment_index capped at kMaxSegments-1, two-digit);
/// rounded well past that for cJSON_PrintPreallocated's own internal
/// pre-check margin -- observed failing to print an ACTUAL 384-byte
/// 3-segment document into a 384-byte buffer (`ESP_ERR_INVALID_SIZE`).
constexpr size_t kSegmentJsonWorstCaseBytes = 160;

/// Worst-case serializeRuntimeObject() output across
/// esp_pixels_composer::MAX_SEGMENTS segments, plus the fixed
/// `{"revision":...,"on":...,"brightness":...,"segments":[]}` envelope and
/// NUL/print-margin headroom. Size any buffer passed to
/// serializeRuntimeObject() -- and any buffer that must hold a StateReport
/// with a non-null runtime_json_fragment after embedding -- to at least
/// this.
constexpr size_t kRuntimeObjectWorstCaseBytes =
    64 + esp_pixels_composer::MAX_SEGMENTS * kSegmentJsonWorstCaseBytes;

/// Serializes the complete effective `runtime` object for the `state`
/// message, matching
/// docs/fixtures/runtime-control/state-runtime-reported.synthetic.json's
/// `runtime` member exactly: `revision`, `on`, `brightness`, and a complete
/// `segments` array (every configured segment, never a partial list -- "the
/// reported runtime is complete... never derived from the desired values").
/// Produces only the `{"revision":...,"on":...,...}` fragment, NOT a whole
/// state document. The caller embeds it into the real `state` document via
/// `pixels_firmware::StateReport::runtime_json_fragment` and
/// `pixels_firmware::serializeState()` -- this component never builds (or
/// duplicates) a whole state document itself, so there is exactly one
/// production code path for the `state` topic regardless of command type.
/// @param state Current effective runtime values.
/// @param output Destination buffer.
/// @param capacity Destination capacity, including the trailing NUL.
/// @param size Receives JSON byte count, excluding the trailing NUL.
/// @return ESP_OK, ESP_ERR_NO_MEM, or ESP_ERR_INVALID_SIZE.
esp_err_t serializeRuntimeObject(const RuntimeState &state, char *output, size_t capacity, size_t &size);

/// The `capabilities.runtime_control` object a device must declare, per
/// docs/fixtures/runtime-control/capability-reported.runtime-control.synthetic.json
/// (`{"version":2,"max_command_bytes":n}`), before the backend will ever
/// dispatch a `set_runtime` to it. Version 1 (revision-only, no
/// binding/boot guard) is refused by the backend before dispatch; this
/// build only ever reports version 2.
/// @param max_command_bytes This build's own inbound command buffer limit (kMaxCommandBytes).
/// @param output Destination buffer.
/// @param capacity Destination capacity, including the trailing NUL.
/// @param size Receives JSON byte count, excluding the trailing NUL.
/// @return ESP_OK, ESP_ERR_NO_MEM, or ESP_ERR_INVALID_SIZE.
esp_err_t serializeRuntimeControlCapability(uint32_t max_command_bytes, char *output, size_t capacity,
                                            size_t &size);

/// Narrow boundary this executor needs from the live compositor -- exactly
/// pixels_control::PixelRuntimeBackend's own `apply()`, restated here so
/// this component does not depend on pixels_control_runtime's much larger
/// header (board profile, HTTPS source, NVS staging...). Any
/// pixels_control::PixelRuntimeBackend already satisfies this interface by
/// construction (same method signature); no adapter class is needed.
class CompositorTarget {
public:
    virtual ~CompositorTarget() = default;
    /// Publishes and confirms a scene on the running renderer.
    /// @param scene Materialized scene to adopt.
    /// @return ESP_OK only after frame-boundary adoption is confirmed.
    virtual esp_err_t apply(const esp_pixels_composer::AtScene &scene) = 0;
    /// Returns the current durably-confirmed baseline scene (topology,
    /// geometry, identity) that materialize() overlays volatile values onto.
    virtual const esp_pixels_composer::AtScene &baseline() const = 0;
};

/// Synchronous executor for `set_runtime` only. Owns no task/queue/MQTT
/// knowledge, exactly like pixels_executor::Executor -- one execute() call
/// resolves one command message end to end. Never touches
/// pixels_firmware::DurableStaging: a `set_runtime` outcome is never
/// persisted (ADR-0010 decision 3).
class Executor {
public:
    /// Constructs an executor over the application-owned journal/sink/clock
    /// boundaries and the live runtime state/compositor target.
    /// @param journal Durable terminal-command journal, SHARED with
    ///        pixels_executor::Executor's own instance so command_id dedup
    ///        is global across every command type.
    /// @param event_sink Publishes serialized event bytes (reused interface).
    /// @param timestamp_source Supplies each event's own timestamp (reused interface).
    /// @param device_id This device's own canonical UUID; must outlive the executor.
    /// @param hardware_binding_id This boot's active hardware binding UUID
    ///        (e.g. ApplicationConfig::hardware_binding_id); must outlive the
    ///        executor. Compared verbatim against every command's own field.
    /// @param boot_counter This boot's own counter (e.g.
    ///        TelemetryState::bootCounter()), fixed for the executor's
    ///        lifetime. Compared verbatim against every command's own field.
    /// @param state Live volatile runtime state this executor mutates.
    /// @param compositor Live compositor boundary this executor applies to.
    Executor(pixels_firmware::TerminalJournal &journal, pixels_executor::EventSink &event_sink,
             pixels_executor::TimestampSource &timestamp_source, const char *device_id,
             const char *hardware_binding_id, uint32_t boot_counter, RuntimeState &state,
             CompositorTarget &compositor);

    /// Executes one complete, non-retained `set_runtime` command message.
    ///
    /// Step order: bounded command_id extraction and journal dedup check
    /// (identical mechanism to pixels_executor::Executor::execute(), so a
    /// duplicate command_id -- even one originally handled by the OTHER
    /// executor, is impossible here by construction since type is fixed per
    /// command_id in practice -- replays the stored terminal bytes and
    /// stops); full envelope+patch parse; `command_received`;
    /// `command_accepted`; hardware_binding_id/boot_counter check against
    /// this boot's own identity (`runtime_boot_mismatch` on either
    /// mismatching, matching event-command-failed.boot-mismatch.synthetic.json
    /// exactly -- checked BEFORE base_revision, and before any other check
    /// that could otherwise let a stale command from a different boot slip
    /// through on a coincidentally-equal revision, e.g. 0 after every
    /// reboot); base_revision check against state.revision() (matching
    /// event-command-failed.base-mismatch.synthetic.json exactly);
    /// RuntimeState::apply() builds a candidate without mutating state_
    /// (all-or-nothing; `patch_invalid` on any semantic rejection, matching
    /// event-command-rejected.patch-invalid.synthetic.json; state_ is
    /// untouched); materialize() the CANDIDATE and CompositorTarget::apply()
    /// (`activation_failed` on failure -- state_ is still untouched, so the
    /// next command may retry with the SAME base_revision); only once the
    /// compositor confirms adoption is the candidate promoted into state_;
    /// the terminal `command_applied` record (carrying the new
    /// state_.revision(), equal to the command's own runtime_revision) is
    /// stored BEFORE it is published, exactly like pixels_executor::Executor's
    /// own ordering.
    ///
    /// @param json Raw command envelope bytes.
    /// @param size Exact byte count.
    /// @return ESP_OK once a terminal outcome has been durably stored (and
    ///         an attempt made to publish it), including a replayed
    ///         duplicate. ESP_ERR_INVALID_ARG only when even the envelope's
    ///         own command_id could not be extracted. A storage error when
    ///         the terminal journal itself cannot store a result.
    esp_err_t execute(const char *json, size_t size);

private:
    pixels_firmware::TerminalJournal &journal_;
    pixels_executor::EventSink &event_sink_;
    pixels_executor::TimestampSource &timestamp_source_;
    const char *device_id_;
    const char *hardware_binding_id_;
    uint32_t boot_counter_;
    RuntimeState &state_;
    CompositorTarget &compositor_;

    char event_scratch_[pixels_firmware::kMaxEventBytes]{};
    char replay_scratch_[pixels_firmware::kMaxEventBytes]{};
    pixels_firmware::TerminalRecord terminal_scratch_{};

    esp_err_t storeAndPublishTerminal(pixels_firmware::EventType type, const char *command_id,
                                      uint32_t runtime_revision, const char *reason_code);
    void publishIntermediate(pixels_firmware::EventType type, const char *command_id);
};

} // namespace pixels_runtime
