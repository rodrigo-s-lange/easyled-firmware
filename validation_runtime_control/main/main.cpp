// Deterministic validation for the first `set_runtime` firmware slice
// (components/pixels_runtime_control), proven against the REAL shared
// fixtures from the easyled-platform backend worktree
// (easyled-platform-runtime-control-20261129, commit 20ec204,
// docs/fixtures/runtime-control/), embedded verbatim below -- never a
// second, hand-typed copy. No real broker, backend, board or secret is used
// anywhere in this target.
#include "firmware_contract.hpp"
#include "pixels_runtime_control.hpp"

#include "esp_pixels_composer.hpp"
#include "esp_pixels_fx.hpp"
#include "esp_pixels_fx_ids.hpp"

#include <cstdio>
#include <cstring>

#include "cJSON.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// The FakeSink test double esp_pixels_composer's own tests use -- see its
// file comment: an in-memory PixelFrameSink, no hardware/RMT. Included by
// relative path (quoted #include searches the including file's own
// directory first); not an IDF component, so no CMake change is needed.
#include "../../dependencies/esp_pixels_composer/test/fake_sink.hpp"

extern "C" {
extern const uint8_t set_runtime_command_synthetic_json_start[] asm(
    "_binary_set_runtime_command_synthetic_json_start");
extern const uint8_t set_runtime_command_synthetic_json_end[] asm(
    "_binary_set_runtime_command_synthetic_json_end");
extern const uint8_t patch_valid_synthetic_json_start[] asm(
    "_binary_patch_valid_synthetic_json_start");
extern const uint8_t patch_valid_synthetic_json_end[] asm(
    "_binary_patch_valid_synthetic_json_end");
extern const uint8_t patch_refusals_synthetic_json_start[] asm(
    "_binary_patch_refusals_synthetic_json_start");
extern const uint8_t patch_refusals_synthetic_json_end[] asm(
    "_binary_patch_refusals_synthetic_json_end");
}

namespace {

using namespace pixels_runtime;

int checks = 0, failures = 0;
void check(bool value, int line)
{
    ++checks;
    if (!value) {
        ++failures;
        std::printf("FAILED check %d (line %d)\n", checks, line);
    }
}
#define CHECK(expr) check((expr), __LINE__)

const char *fixtureBytes(const uint8_t *start) { return reinterpret_cast<const char *>(start); }
size_t fixtureSize(const uint8_t *start, const uint8_t *end)
{
    return static_cast<size_t>(end - start) - 1; // EMBED_TXTFILES' own trailing NUL
}
#define FIXTURE_BYTES(name) fixtureBytes(name##_start)
#define FIXTURE_SIZE(name) fixtureSize(name##_start, name##_end)

// --- Fakes -------------------------------------------------------------

class FakeJournal final : public pixels_firmware::TerminalJournal {
public:
    esp_err_t find(const char *command_id, pixels_firmware::TerminalRecord &record) const override
    {
        for (uint8_t i = 0; i < count_; ++i) {
            if (std::strcmp(records_[i].command_id, command_id) == 0) {
                record = records_[i];
                return ESP_OK;
            }
        }
        return ESP_ERR_NOT_FOUND;
    }
    esp_err_t store(const pixels_firmware::TerminalRecord &record) override
    {
        for (uint8_t i = 0; i < count_; ++i) {
            if (std::strcmp(records_[i].command_id, record.command_id) == 0) {
                return ESP_OK; // immutable once stored, same contract as the real NVS journal
            }
        }
        if (count_ >= kCapacity) { return ESP_ERR_NO_MEM; }
        records_[count_++] = record;
        return ESP_OK;
    }

private:
    static constexpr uint8_t kCapacity = 8;
    pixels_firmware::TerminalRecord records_[kCapacity]{};
    uint8_t count_ = 0;
};

class CapturingEventSink final : public pixels_executor::EventSink {
public:
    esp_err_t publish(const char *event_json, size_t size) override
    {
        last_size_ = size < sizeof(buffer_) ? size : sizeof(buffer_) - 1;
        std::memcpy(buffer_, event_json, last_size_);
        buffer_[last_size_] = '\0';
        ++publish_count_;
        return ESP_OK;
    }
    const char *last() const { return buffer_; }
    size_t lastSize() const { return last_size_; }
    uint32_t publishCount() const { return publish_count_; }

private:
    char buffer_[pixels_firmware::kMaxEventBytes]{};
    size_t last_size_ = 0;
    uint32_t publish_count_ = 0;
};

class FixedTimestampSource final : public pixels_executor::TimestampSource {
public:
    void now(char out[36]) override { std::strcpy(out, "2026-11-29T12:00:05Z"); }
};

// Manual (single-task) compositor target: applyConfig() (control role) then
// renderFrame() once (render role) adopts at that same call -- the same
// "manual, single-task usage" the Composer header's own class doc and
// validation/'s own tests already rely on. No managed task, no start().
class ManualCompositorTarget final : public pixels_runtime::CompositorTarget {
public:
    ManualCompositorTarget(esp_pixels_composer::Composer &composer,
                           const esp_pixels_composer::AtScene &baseline)
        : composer_(composer), baseline_(baseline)
    {
    }

    esp_err_t apply(const esp_pixels_composer::AtScene &scene) override
    {
        esp_err_t err = composer_.applyConfig(scene.segments, scene.count);
        if (err != ESP_OK) { return err; }
        now_ms_ += 100;
        err = composer_.renderFrame(now_ms_);
        if (err != ESP_OK) { return err; }
        composer_.reclaim(); // best-effort; nothing to reclaim is not a failure for this test
        composer_.brightness(scene.brightness);
        return ESP_OK;
    }

    const esp_pixels_composer::AtScene &baseline() const override { return baseline_; }

private:
    esp_pixels_composer::Composer &composer_;
    const esp_pixels_composer::AtScene &baseline_;
    uint32_t now_ms_ = 1000;
};

esp_pixels_fx::CRGB readPixel(const FakeSink &sink, uint16_t index)
{
    return sink.lastSubmitPixel(index);
}

} // namespace

extern "C" void app_main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);

    // =========================================================================
    // Section 1 -- parseRuntimePatch() against every real refusal fixture
    // (docs/fixtures/runtime-control/patch-refusals.synthetic.json,
    // easyled-platform 20ec204): all 16 cases, exact reason codes.
    // =========================================================================
    {
        cJSON *array = cJSON_ParseWithLengthOpts(FIXTURE_BYTES(patch_refusals_synthetic_json),
                                                 FIXTURE_SIZE(patch_refusals_synthetic_json), nullptr,
                                                 false);
        CHECK(cJSON_IsArray(array));
        int cases = 0;
        for (cJSON *entry = array ? array->child : nullptr; entry != nullptr; entry = entry->next) {
            const cJSON *raw = cJSON_GetObjectItemCaseSensitive(entry, "raw");
            const cJSON *reason = cJSON_GetObjectItemCaseSensitive(entry, "reason");
            CHECK(cJSON_IsString(raw) && cJSON_IsString(reason));
            if (!cJSON_IsString(raw) || !cJSON_IsString(reason)) { continue; }
            RuntimePatch patch{};
            PatchError error = PatchError::None;
            const esp_err_t result =
                parseRuntimePatch(raw->valuestring, std::strlen(raw->valuestring), patch, error);
            CHECK(result != ESP_OK);
            CHECK(std::strcmp(patchErrorCode(error), reason->valuestring) == 0);
            ++cases;
        }
        CHECK(cases == 16);
        cJSON_Delete(array);
    }

    // =========================================================================
    // Section 2 -- parseRuntimePatch() against every real valid-patch
    // fixture (patch-valid.synthetic.json): all 8 cases parse and accept.
    // =========================================================================
    {
        cJSON *array = cJSON_ParseWithLengthOpts(FIXTURE_BYTES(patch_valid_synthetic_json),
                                                 FIXTURE_SIZE(patch_valid_synthetic_json), nullptr,
                                                 false);
        CHECK(cJSON_IsArray(array));
        int cases = 0;
        for (cJSON *entry = array ? array->child : nullptr; entry != nullptr; entry = entry->next) {
            const cJSON *body = cJSON_GetObjectItemCaseSensitive(entry, "body");
            CHECK(cJSON_IsObject(body));
            if (!cJSON_IsObject(body)) { continue; }
            char buffer[pixels_runtime::kMaxPatchBytes]{};
            CHECK(cJSON_PrintPreallocated(const_cast<cJSON *>(body), buffer, sizeof(buffer), false));
            RuntimePatch patch{};
            PatchError error = PatchError::None;
            const esp_err_t result = parseRuntimePatch(buffer, std::strlen(buffer), patch, error);
            CHECK(result == ESP_OK);
            CHECK(error == PatchError::None);
            ++cases;
        }
        CHECK(cases == 8);
        cJSON_Delete(array);
    }

    // =========================================================================
    // Section 3 -- dispatch: isSetRuntimeCommand() must route set_runtime
    // away from pixels_executor::Executor and nothing else.
    // =========================================================================
    {
        const char *set_runtime = FIXTURE_BYTES(set_runtime_command_synthetic_json);
        const size_t set_runtime_size = FIXTURE_SIZE(set_runtime_command_synthetic_json);
        CHECK(isSetRuntimeCommand(set_runtime, set_runtime_size));

        static const char apply_config_sample[] =
            "{\"command_id\":\"11111111-1111-4111-8111-111111111111\",\"type\":\"apply_config\"}";
        CHECK(!isSetRuntimeCommand(apply_config_sample, sizeof(apply_config_sample) - 1));

        static const char garbage[] = "not json";
        CHECK(!isSetRuntimeCommand(garbage, sizeof(garbage) - 1));
    }

    // =========================================================================
    // Section 4 -- real Composer + FakeSink baseline: two Solid segments,
    // ids 1/2 (segment_index+1, same convention apply_config uses), id=1
    // red on [0,50), id=2 blue on [50,100) -- a real adopted configuration,
    // not a hand-built AtScene the compositor never saw.
    // =========================================================================
    // FakeSink::MAX_RECORDED_PIXELS caps a single recorded submit at 64
    // pixels (esp_pixels_composer/test/fake_sink.hpp) -- 20 per segment
    // keeps every submit within that fake's own recording buffer.
    static FakeSink sink;
    sink.configure(1, 40, 40);
    static esp_pixels_composer::Composer composer;
    CHECK(composer.build(sink) == ESP_OK);
    esp_pixels_fx::FxParams red_params{};
    red_params.color[0] = {255, 0, 0};
    red_params.color_source = esp_pixels_fx::FX_COLOR_SOURCE_COLORS;
    CHECK(composer.addSegment(0, 20, esp_pixels_fx::FX_SOLID, red_params, 255,
                              esp_pixels_composer::BlendMode::Replace, 255, false, 1) == ESP_OK);
    esp_pixels_fx::FxParams blue_params{};
    blue_params.color[0] = {0, 0, 255};
    blue_params.color_source = esp_pixels_fx::FX_COLOR_SOURCE_COLORS;
    CHECK(composer.addSegment(20, 40, esp_pixels_fx::FX_SOLID, blue_params, 255,
                              esp_pixels_composer::BlendMode::Replace, 255, false, 2) == ESP_OK);
    CHECK(composer.renderFrame(500) == ESP_OK); // adopts the initial two-segment configuration

    esp_pixels_composer::AtScene baseline{};
    baseline.count = 2;
    baseline.brightness = 255;
    baseline.segments[0].is2D = false;
    baseline.segments[0].start = 0;
    baseline.segments[0].stop = 20;
    baseline.segments[0].effect_id = esp_pixels_fx::FX_SOLID;
    baseline.segments[0].params = red_params;
    baseline.segments[0].brightness = 255;
    baseline.segments[0].id = 1;
    baseline.segments[1].is2D = false;
    baseline.segments[1].start = 20;
    baseline.segments[1].stop = 40;
    baseline.segments[1].effect_id = esp_pixels_fx::FX_SOLID;
    baseline.segments[1].params = blue_params;
    baseline.segments[1].brightness = 255;
    baseline.segments[1].id = 2;

    CHECK(readPixel(sink, 0).r == 255 && readPixel(sink, 0).g == 0 && readPixel(sink, 0).b == 0);
    CHECK(readPixel(sink, 20).r == 0 && readPixel(sink, 20).g == 0 && readPixel(sink, 20).b == 255);

    // =========================================================================
    // Section 5 -- end to end, REJECTED: the real shared command fixture
    // (base_revision=12) against a FRESH device state (revision 0) --
    // reproduces event-command-failed.base-mismatch.synthetic.json exactly
    // (event_type=command_failed, reason_code=base_revision_mismatch,
    // payload.runtime_revision=13), using the real fixture bytes verbatim.
    // =========================================================================
    {
        FakeJournal journal;
        CapturingEventSink sink_events;
        FixedTimestampSource clock;
        RuntimeState state;
        state.seed(baseline);
        ManualCompositorTarget target(composer, baseline);
        Executor executor(journal, sink_events, clock, "11111111-1111-4111-8111-111111111111",
                          "44444444-4444-4444-8444-444444444444", 4, state, target);

        const char *command_bytes = FIXTURE_BYTES(set_runtime_command_synthetic_json);
        const size_t command_size = FIXTURE_SIZE(set_runtime_command_synthetic_json);
        std::printf("set_runtime command fixture bytes: %u\n", static_cast<unsigned>(command_size));

        CHECK(state.revision() == 0);
        CHECK(executor.execute(command_bytes, command_size) == ESP_OK);
        CHECK(state.revision() == 0); // a failed command never mutates volatile state

        cJSON *event = cJSON_Parse(sink_events.last());
        CHECK(cJSON_IsObject(event));
        const cJSON *event_type = cJSON_GetObjectItemCaseSensitive(event, "event_type");
        const cJSON *payload = cJSON_GetObjectItemCaseSensitive(event, "payload");
        CHECK(cJSON_IsString(event_type) && std::strcmp(event_type->valuestring, "command_failed") == 0);
        CHECK(cJSON_IsObject(payload));
        const cJSON *reason = cJSON_GetObjectItemCaseSensitive(payload, "reason_code");
        const cJSON *revision = cJSON_GetObjectItemCaseSensitive(payload, "runtime_revision");
        CHECK(cJSON_IsString(reason) && std::strcmp(reason->valuestring, "base_revision_mismatch") == 0);
        CHECK(cJSON_IsNumber(revision) && static_cast<int>(revision->valuedouble) == 13);
        std::printf("command_failed event bytes: %u\n", static_cast<unsigned>(sink_events.lastSize()));
        cJSON_Delete(event);

        // The compositor was never touched by a rejected command.
        CHECK(readPixel(sink, 0).r == 255 && readPixel(sink, 0).g == 0 && readPixel(sink, 0).b == 0);
    }

    // =========================================================================
    // Section 6 -- end to end, ACCEPTED: advance the SAME device to
    // revision 12 (12 trivial accepted patches), then replay the identical
    // real fixture bytes -- reproduces
    // event-command-applied.runtime.synthetic.json (payload.runtime_revision
    // == 13) AND state-runtime-reported.synthetic.json's `runtime` shape,
    // with the compositor's own FakeSink proving the colour genuinely
    // reached rendered pixels (not just that apply() returned ESP_OK).
    // =========================================================================
    {
        FakeJournal journal;
        CapturingEventSink sink_events;
        FixedTimestampSource clock;
        RuntimeState state;
        state.seed(baseline);
        ManualCompositorTarget target(composer, baseline);
        Executor executor(journal, sink_events, clock, "11111111-1111-4111-8111-111111111111",
                          "44444444-4444-4444-8444-444444444444", 4, state, target);

        for (int i = 0; i < 12; ++i) {
            PatchError error = PatchError::None;
            RuntimePatch trivial{};
            trivial.has_on = true;
            trivial.on = true;
            RuntimeState candidate{};
            CHECK(state.apply(trivial, state.revision() + 1, error, candidate) == ESP_OK);
            state = candidate;
        }
        CHECK(state.revision() == 12);

        const char *command_bytes = FIXTURE_BYTES(set_runtime_command_synthetic_json);
        const size_t command_size = FIXTURE_SIZE(set_runtime_command_synthetic_json);
        CHECK(executor.execute(command_bytes, command_size) == ESP_OK);
        CHECK(state.revision() == 13);

        cJSON *event = cJSON_Parse(sink_events.last());
        CHECK(cJSON_IsObject(event));
        const cJSON *event_type = cJSON_GetObjectItemCaseSensitive(event, "event_type");
        const cJSON *payload = cJSON_GetObjectItemCaseSensitive(event, "payload");
        CHECK(cJSON_IsString(event_type) && std::strcmp(event_type->valuestring, "command_applied") == 0);
        const cJSON *revision = payload ? cJSON_GetObjectItemCaseSensitive(payload, "runtime_revision")
                                        : nullptr;
        CHECK(cJSON_IsNumber(revision) && static_cast<int>(revision->valuedouble) == 13);
        std::printf("command_applied event bytes: %u\n", static_cast<unsigned>(sink_events.lastSize()));
        cJSON_Delete(event);

        // The real compositor actually rendered the patch's colour/speed on
        // segment 0 (#FF8000); segment 1 is untouched by this patch.
        const esp_pixels_fx::CRGB pixel0 = readPixel(sink, 0);
        CHECK(pixel0.r == 0xFF && pixel0.g == 0x80 && pixel0.b == 0x00);
        const esp_pixels_fx::CRGB pixel20 = readPixel(sink, 20);
        CHECK(pixel20.r == 0 && pixel20.g == 0 && pixel20.b == 255);

        // Proves the PRODUCTION composition path: pixels_runtime::serializeRuntimeObject()'s
        // fragment, embedded into the real pixels_firmware::StateReport/serializeState()
        // via runtime_json_fragment -- exactly what main.cpp's own periodic state publish
        // does, not a parallel document builder.
        char runtime_fragment[kRuntimeObjectWorstCaseBytes]{};
        size_t runtime_fragment_size = 0;
        CHECK(serializeRuntimeObject(state, runtime_fragment, sizeof(runtime_fragment),
                                     runtime_fragment_size) == ESP_OK);

        pixels_firmware::StateReport report{};
        report.device_id = "11111111-1111-4111-8111-111111111111";
        report.hardware_binding_id = "44444444-4444-4444-8444-444444444444";
        report.generation = 1;
        report.boot_counter = 4;
        report.state_sequence = 129;
        report.reported_at = "2026-11-29T12:00:06Z";
        report.firmware_version = "0.1.0-m0.8187c33.1127.p1";
        report.mode = pixels_firmware::DeviceMode::ConfigActive;
        report.config_version = 1;
        report.last_applied_command_id = nullptr;
        report.runtime_json_fragment = runtime_fragment;

        char state_buffer[pixels_firmware::kMaxStateBytes + kRuntimeObjectWorstCaseBytes]{};
        size_t state_size = 0;
        const esp_err_t state_result =
            pixels_firmware::serializeState(report, state_buffer, sizeof(state_buffer), state_size);
        CHECK(state_result == ESP_OK);
        std::printf("set_runtime state document bytes: %u\n", static_cast<unsigned>(state_size));

        cJSON *state_json = cJSON_ParseWithLengthOpts(state_buffer, state_size, nullptr, false);
        CHECK(cJSON_IsObject(state_json));
        const cJSON *runtime = cJSON_GetObjectItemCaseSensitive(state_json, "runtime");
        CHECK(cJSON_IsObject(runtime));
        const cJSON *runtime_revision = cJSON_GetObjectItemCaseSensitive(runtime, "revision");
        CHECK(cJSON_IsNumber(runtime_revision) && static_cast<int>(runtime_revision->valuedouble) == 13);
        const cJSON *segments = cJSON_GetObjectItemCaseSensitive(runtime, "segments");
        CHECK(cJSON_IsArray(segments) && cJSON_GetArraySize(segments) == 2);
        const cJSON *segment0 = cJSON_GetArrayItem(segments, 0);
        const cJSON *colors0 = segment0 ? cJSON_GetObjectItemCaseSensitive(segment0, "colors") : nullptr;
        const cJSON *color0 = colors0 ? cJSON_GetArrayItem(colors0, 0) : nullptr;
        CHECK(cJSON_IsString(color0) && std::strcmp(color0->valuestring, "#FF8000") == 0);
        cJSON_Delete(state_json);
    }

    // =========================================================================
    // Section 7 -- end to end, REJECTED (semantic): a structurally valid
    // segment_index (within 0..31) that does not exist on THIS device's
    // two-segment baseline -- RuntimeState::apply()'s own additional check,
    // distinct from parseRuntimePatch()'s structural bound. Also
    // reproduces command_rejected/patch_invalid's shape.
    // =========================================================================
    {
        FakeJournal journal;
        CapturingEventSink sink_events;
        FixedTimestampSource clock;
        RuntimeState state;
        state.seed(baseline);
        for (int i = 0; i < 5; ++i) {
            PatchError error = PatchError::None;
            RuntimePatch trivial{};
            trivial.has_on = true;
            trivial.on = true;
            RuntimeState candidate{};
            CHECK(state.apply(trivial, state.revision() + 1, error, candidate) == ESP_OK);
            state = candidate;
        }
        CHECK(state.revision() == 5);
        ManualCompositorTarget target(composer, baseline);
        Executor executor(journal, sink_events, clock, "11111111-1111-4111-8111-111111111111",
                          "44444444-4444-4444-8444-444444444444", 4, state, target);

        static const char nonexistent_segment_command[] =
            "{\"command_id\":\"66666666-6666-4666-8666-666666666666\",\"type\":\"set_runtime\","
            "\"requested_at\":\"2026-11-29T12:00:10Z\",\"requested_by\":{\"actor_type\":"
            "\"tenant-operator\",\"actor_id\":\"55555555-5555-4555-8555-555555555555\"},"
            "\"idempotency_key\":\"77777777-7777-4777-8777-777777777777\",\"payload\":{"
            "\"runtime_revision\":6,\"base_revision\":5,\"base_boot_counter\":4,"
            "\"hardware_binding_id\":\"44444444-4444-4444-8444-444444444444\","
            "\"patch\":{\"segments\":[{\"segment_index\":5,"
            "\"on\":true}]}}}";
        CHECK(executor.execute(nonexistent_segment_command, sizeof(nonexistent_segment_command) - 1) ==
              ESP_OK);
        CHECK(state.revision() == 5); // rejected: unchanged

        cJSON *event = cJSON_Parse(sink_events.last());
        const cJSON *event_type = event ? cJSON_GetObjectItemCaseSensitive(event, "event_type") : nullptr;
        const cJSON *payload = event ? cJSON_GetObjectItemCaseSensitive(event, "payload") : nullptr;
        const cJSON *reason = payload ? cJSON_GetObjectItemCaseSensitive(payload, "reason_code") : nullptr;
        CHECK(cJSON_IsString(event_type) && std::strcmp(event_type->valuestring, "command_rejected") == 0);
        CHECK(cJSON_IsString(reason) && std::strcmp(reason->valuestring, "patch_invalid") == 0);
        cJSON_Delete(event);
    }

    // =========================================================================
    // Section 8 -- capability_reported's runtime_control object, matching
    // capability-reported.runtime-control.synthetic.json's capabilities
    // member exactly (version=2, max_command_bytes=1024).
    // =========================================================================
    {
        char buffer[128]{};
        size_t size = 0;
        CHECK(serializeRuntimeControlCapability(pixels_runtime::kMaxCommandBytes, buffer, sizeof(buffer),
                                                size) == ESP_OK);
        cJSON *capability = cJSON_ParseWithLengthOpts(buffer, size, nullptr, false);
        CHECK(cJSON_IsObject(capability));
        const cJSON *version = cJSON_GetObjectItemCaseSensitive(capability, "version");
        const cJSON *max_bytes = cJSON_GetObjectItemCaseSensitive(capability, "max_command_bytes");
        CHECK(cJSON_IsNumber(version) && static_cast<int>(version->valuedouble) == 2);
        CHECK(cJSON_IsNumber(max_bytes) && static_cast<int>(max_bytes->valuedouble) == 1024);
        cJSON_Delete(capability);
    }

    // =========================================================================
    // Section 9 -- end to end, REJECTED (boot/binding guard, ADR-0010 v2):
    // the real shared command fixture (hardware_binding_id=
    // "44444444-...", base_boot_counter=4) replayed against a device whose
    // OWN current boot_counter is different, on a FRESH (revision 0) state
    // -- reproduces event-command-failed.boot-mismatch.synthetic.json
    // exactly, and proves this check fires even though base_revision=0
    // would otherwise coincidentally match a fresh state (the exact
    // "revision 0 repeats across every reboot" race the guard exists for).
    // =========================================================================
    {
        FakeJournal journal;
        CapturingEventSink sink_events;
        FixedTimestampSource clock;
        RuntimeState state;
        state.seed(baseline);
        ManualCompositorTarget target(composer, baseline);
        // Same hardware_binding_id as the fixture, but a DIFFERENT
        // boot_counter (5, not the fixture's 4) -- simulates a reboot since
        // the command was issued.
        Executor executor(journal, sink_events, clock, "11111111-1111-4111-8111-111111111111",
                          "44444444-4444-4444-8444-444444444444", 5, state, target);

        const char *command_bytes = FIXTURE_BYTES(set_runtime_command_synthetic_json);
        const size_t command_size = FIXTURE_SIZE(set_runtime_command_synthetic_json);

        CHECK(state.revision() == 0);
        CHECK(executor.execute(command_bytes, command_size) == ESP_OK);
        CHECK(state.revision() == 0); // a failed command never mutates volatile state

        cJSON *event = cJSON_Parse(sink_events.last());
        CHECK(cJSON_IsObject(event));
        const cJSON *event_type = cJSON_GetObjectItemCaseSensitive(event, "event_type");
        const cJSON *payload = cJSON_GetObjectItemCaseSensitive(event, "payload");
        CHECK(cJSON_IsString(event_type) && std::strcmp(event_type->valuestring, "command_failed") == 0);
        CHECK(cJSON_IsObject(payload));
        const cJSON *reason = cJSON_GetObjectItemCaseSensitive(payload, "reason_code");
        const cJSON *revision = cJSON_GetObjectItemCaseSensitive(payload, "runtime_revision");
        CHECK(cJSON_IsString(reason) && std::strcmp(reason->valuestring, "runtime_boot_mismatch") == 0);
        CHECK(cJSON_IsNumber(revision) && static_cast<int>(revision->valuedouble) == 13);
        cJSON_Delete(event);

        // The compositor was never touched by THIS rejected command --
        // pixel 0 still reflects whatever Section 6's own (now correctly
        // applied, fixture-driven) #FF8000 patch last rendered, not
        // Section 4's original red; a boot-mismatch rejection here must
        // not disturb it further.
        CHECK(readPixel(sink, 0).r == 0xFF && readPixel(sink, 0).g == 0x80 && readPixel(sink, 0).b == 0x00);
    }

    // =========================================================================
    // Section 10 -- end to end, compositor failure (Codex review,
    // easyled-spi-dma-integration-review-20261203, "Executor::execute
    // altera state_ antes de compositor_.apply; se a adoção falhar, o
    // evento indica activation_failed mas a RAM já mudou"): a compositor
    // that fails on its first apply() call must leave state_/revision
    // completely untouched, publish command_failed/activation_failed, and
    // still allow a SECOND, different command against the SAME
    // (unchanged) base_revision to succeed once the compositor recovers.
    // =========================================================================
    {
        class FlakyCompositorTarget final : public pixels_runtime::CompositorTarget {
        public:
            FlakyCompositorTarget(esp_pixels_composer::Composer &composer,
                                  const esp_pixels_composer::AtScene &baseline, int fail_count)
                : composer_(composer), baseline_(baseline), fail_remaining_(fail_count)
            {
            }
            esp_err_t apply(const esp_pixels_composer::AtScene &scene) override
            {
                if (fail_remaining_ > 0) {
                    --fail_remaining_;
                    return ESP_ERR_INVALID_STATE;
                }
                const esp_err_t err = composer_.applyConfig(scene.segments, scene.count);
                if (err != ESP_OK) { return err; }
                now_ms_ += 100;
                return composer_.renderFrame(now_ms_);
            }
            const esp_pixels_composer::AtScene &baseline() const override { return baseline_; }

        private:
            esp_pixels_composer::Composer &composer_;
            const esp_pixels_composer::AtScene &baseline_;
            int fail_remaining_;
            uint32_t now_ms_ = 2000;
        };

        FakeJournal journal;
        CapturingEventSink sink_events;
        FixedTimestampSource clock;
        RuntimeState state;
        state.seed(baseline);
        FlakyCompositorTarget flaky_target(composer, baseline, /*fail_count=*/1);
        Executor executor(journal, sink_events, clock, "11111111-1111-4111-8111-111111111111",
                          "44444444-4444-4444-8444-444444444444", 4, state, flaky_target);

        static const char first_command[] =
            "{\"command_id\":\"88888888-8888-4888-8888-888888888888\",\"type\":\"set_runtime\","
            "\"requested_at\":\"2026-11-29T12:00:20Z\",\"requested_by\":{\"actor_type\":"
            "\"tenant-operator\",\"actor_id\":\"55555555-5555-4555-8555-555555555555\"},"
            "\"idempotency_key\":\"99999999-9999-4999-8999-999999999999\",\"payload\":{"
            "\"runtime_revision\":1,\"base_revision\":0,\"base_boot_counter\":4,"
            "\"hardware_binding_id\":\"44444444-4444-4444-8444-444444444444\","
            "\"patch\":{\"on\":false}}}";
        CHECK(state.revision() == 0);
        CHECK(executor.execute(first_command, sizeof(first_command) - 1) == ESP_OK);
        CHECK(state.revision() == 0); // compositor failure: state/revision untouched
        CHECK(state.on()); // the patch's own "on":false was never promoted either

        cJSON *first_event = cJSON_Parse(sink_events.last());
        const cJSON *first_type = cJSON_GetObjectItemCaseSensitive(first_event, "event_type");
        const cJSON *first_payload = cJSON_GetObjectItemCaseSensitive(first_event, "payload");
        const cJSON *first_reason =
            first_payload ? cJSON_GetObjectItemCaseSensitive(first_payload, "reason_code") : nullptr;
        CHECK(cJSON_IsString(first_type) && std::strcmp(first_type->valuestring, "command_failed") == 0);
        CHECK(cJSON_IsString(first_reason) &&
             std::strcmp(first_reason->valuestring, "activation_failed") == 0);
        cJSON_Delete(first_event);

        // A SECOND, different command_id against the SAME base_revision (0,
        // unchanged by the failure above) now succeeds once the compositor
        // recovers -- proving the failed attempt never consumed the base.
        static const char second_command[] =
            "{\"command_id\":\"aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaaa\",\"type\":\"set_runtime\","
            "\"requested_at\":\"2026-11-29T12:00:21Z\",\"requested_by\":{\"actor_type\":"
            "\"tenant-operator\",\"actor_id\":\"55555555-5555-4555-8555-555555555555\"},"
            "\"idempotency_key\":\"bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbbbb\",\"payload\":{"
            "\"runtime_revision\":1,\"base_revision\":0,\"base_boot_counter\":4,"
            "\"hardware_binding_id\":\"44444444-4444-4444-8444-444444444444\","
            "\"patch\":{\"on\":false}}}";
        CHECK(executor.execute(second_command, sizeof(second_command) - 1) == ESP_OK);
        CHECK(state.revision() == 1);
        CHECK(!state.on());

        cJSON *second_event = cJSON_Parse(sink_events.last());
        const cJSON *second_type = cJSON_GetObjectItemCaseSensitive(second_event, "event_type");
        CHECK(cJSON_IsString(second_type) &&
             std::strcmp(second_type->valuestring, "command_applied") == 0);
        cJSON_Delete(second_event);
    }

    // =========================================================================
    // Section 11 -- F1 (PARECER-CODEX.md review, 04/12/2026, then its
    // 05/12/2026 follow-up): a brightness-only patch over a palette-sourced
    // segment must NOT disturb its colour source, AND the boot/reseed
    // report must still carry 1..3 real colours (never an empty
    // `colors: []`) regardless. Two distinct bugs, now both fixed:
    // (a) materialize() used to unconditionally switch every seeded segment
    //     to FX_COLOR_SOURCE_COLORS once `color_count > 0` (review probe:
    //     brightness_keeps_color_source=FAIL actual=1 expected=0);
    // (b) separately, seed() used to leave `color_count=0`, so the report
    //     carried `colors: []` at boot/reseed -- the real backend's state
    //     parser (`runtimectl.ParseReported`/`colorsField`,
    //     easyled-platform `20ec204`) requires 1..3 real colour strings on
    //     EVERY segment and rejects an empty array outright
    //     (`state_invalid`). Fixed by decoupling "colours to report"
    //     (`color_count`/`colors[]`, always populated from the baseline by
    //     seed()) from "has a patch overridden the colour SOURCE"
    //     (`color_override`, the only thing materialize() now checks).
    // =========================================================================
    {
        static FakeSink palette_sink;
        palette_sink.configure(1, 20, 20);
        static esp_pixels_composer::Composer palette_composer;
        CHECK(palette_composer.build(palette_sink) == ESP_OK);
        esp_pixels_fx::FxParams palette_params{}; // default: PALETTE source, FX_PAL_RAINBOW
        CHECK(palette_composer.addSegment(0, 20, esp_pixels_fx::FX_SOLID, palette_params, 255,
                                          esp_pixels_composer::BlendMode::Replace, 255, false, 1) ==
             ESP_OK);
        CHECK(palette_composer.renderFrame(100) == ESP_OK);

        esp_pixels_composer::AtScene palette_baseline{};
        palette_baseline.count = 1;
        palette_baseline.brightness = 255;
        palette_baseline.segments[0].start = 0;
        palette_baseline.segments[0].stop = 20;
        palette_baseline.segments[0].effect_id = esp_pixels_fx::FX_SOLID;
        palette_baseline.segments[0].params = palette_params;
        palette_baseline.segments[0].brightness = 255;
        palette_baseline.segments[0].id = 1;

        FakeJournal journal;
        CapturingEventSink sink_events;
        FixedTimestampSource clock;
        RuntimeState state;
        state.seed(palette_baseline);

        // Boot/reseed report, BEFORE any patch: colours must already be
        // 1..3 real strings, matching the backend's strict parser.
        {
            char boot_fragment[kRuntimeObjectWorstCaseBytes]{};
            size_t boot_fragment_size = 0;
            CHECK(serializeRuntimeObject(state, boot_fragment, sizeof(boot_fragment),
                                         boot_fragment_size) == ESP_OK);
            cJSON *boot_json = cJSON_ParseWithLengthOpts(boot_fragment, boot_fragment_size, nullptr,
                                                         false);
            const cJSON *boot_segments =
                boot_json ? cJSON_GetObjectItemCaseSensitive(boot_json, "segments") : nullptr;
            const cJSON *boot_segment0 = boot_segments ? cJSON_GetArrayItem(boot_segments, 0) : nullptr;
            const cJSON *boot_colors =
                boot_segment0 ? cJSON_GetObjectItemCaseSensitive(boot_segment0, "colors") : nullptr;
            CHECK(cJSON_IsArray(boot_colors));
            const int boot_color_count = cJSON_GetArraySize(boot_colors);
            CHECK(boot_color_count >= 1 && boot_color_count <= 3);
            cJSON_Delete(boot_json);
        }

        ManualCompositorTarget target(palette_composer, palette_baseline);
        Executor executor(journal, sink_events, clock, "11111111-1111-4111-8111-111111111111",
                          "44444444-4444-4444-8444-444444444444", 4, state, target);

        static const char brightness_only_command[] =
            "{\"command_id\":\"cccccccc-cccc-4ccc-8ccc-cccccccccccc\",\"type\":\"set_runtime\","
            "\"requested_at\":\"2026-12-04T12:00:00Z\",\"requested_by\":{\"actor_type\":"
            "\"tenant-operator\",\"actor_id\":\"55555555-5555-4555-8555-555555555555\"},"
            "\"idempotency_key\":\"dddddddd-dddd-4ddd-8ddd-dddddddddddd\",\"payload\":{"
            "\"runtime_revision\":1,\"base_revision\":0,\"base_boot_counter\":4,"
            "\"hardware_binding_id\":\"44444444-4444-4444-8444-444444444444\","
            "\"patch\":{\"segments\":[{\"segment_index\":0,\"brightness\":128}]}}}";
        CHECK(executor.execute(brightness_only_command, sizeof(brightness_only_command) - 1) == ESP_OK);
        CHECK(state.revision() == 1);

        esp_pixels_composer::AtScene materialized{};
        state.materialize(palette_baseline, materialized);
        CHECK(materialized.segments[0].params.color_source == esp_pixels_fx::FX_COLOR_SOURCE_PALETTE);
        CHECK(materialized.segments[0].params.palette == esp_pixels_fx::FX_PAL_RAINBOW);
        CHECK(materialized.segments[0].brightness == 128);

        // The report AFTER the brightness-only patch must still carry 1..3
        // real colours (the fix's point (b)), even though the colour
        // SOURCE stayed PALETTE (point (a), already checked above).
        char after_fragment[kRuntimeObjectWorstCaseBytes]{};
        size_t after_fragment_size = 0;
        CHECK(serializeRuntimeObject(state, after_fragment, sizeof(after_fragment),
                                     after_fragment_size) == ESP_OK);
        cJSON *after_json = cJSON_ParseWithLengthOpts(after_fragment, after_fragment_size, nullptr,
                                                      false);
        const cJSON *after_segments =
            after_json ? cJSON_GetObjectItemCaseSensitive(after_json, "segments") : nullptr;
        const cJSON *after_segment0 = after_segments ? cJSON_GetArrayItem(after_segments, 0) : nullptr;
        const cJSON *after_colors =
            after_segment0 ? cJSON_GetObjectItemCaseSensitive(after_segment0, "colors") : nullptr;
        CHECK(cJSON_IsArray(after_colors));
        const int after_color_count = cJSON_GetArraySize(after_colors);
        CHECK(after_color_count >= 1 && after_color_count <= 3);
        cJSON_Delete(after_json);
    }

    // =========================================================================
    // Section 12 -- F1 continued: a three-distinct-colours patch must
    // apply ALL THREE accepted colour slots to the materialized scene and
    // the serialized runtime report, not just colors[0] (review probe:
    // all_three_colors_rendered=FAIL second=00FF00 third=0000FF -- slots
    // 1/2 silently kept the old baseline values).
    // =========================================================================
    {
        static FakeSink three_color_sink;
        three_color_sink.configure(1, 20, 20);
        static esp_pixels_composer::Composer three_color_composer;
        CHECK(three_color_composer.build(three_color_sink) == ESP_OK);
        esp_pixels_fx::FxParams seed_params{};
        seed_params.color[0] = {0, 255, 0};
        seed_params.color[1] = {0, 0, 255};
        seed_params.color[2] = {255, 255, 0};
        seed_params.color_source = esp_pixels_fx::FX_COLOR_SOURCE_COLORS;
        CHECK(three_color_composer.addSegment(0, 20, esp_pixels_fx::FX_SOLID, seed_params, 255,
                                              esp_pixels_composer::BlendMode::Replace, 255, false,
                                              1) == ESP_OK);
        CHECK(three_color_composer.renderFrame(100) == ESP_OK);

        esp_pixels_composer::AtScene three_color_baseline{};
        three_color_baseline.count = 1;
        three_color_baseline.brightness = 255;
        three_color_baseline.segments[0].start = 0;
        three_color_baseline.segments[0].stop = 20;
        three_color_baseline.segments[0].effect_id = esp_pixels_fx::FX_SOLID;
        three_color_baseline.segments[0].params = seed_params;
        three_color_baseline.segments[0].brightness = 255;
        three_color_baseline.segments[0].id = 1;

        FakeJournal journal;
        CapturingEventSink sink_events;
        FixedTimestampSource clock;
        RuntimeState state;
        state.seed(three_color_baseline);
        ManualCompositorTarget target(three_color_composer, three_color_baseline);
        Executor executor(journal, sink_events, clock, "11111111-1111-4111-8111-111111111111",
                          "44444444-4444-4444-8444-444444444444", 4, state, target);

        static const char three_colors_command[] =
            "{\"command_id\":\"eeeeeeee-eeee-4eee-8eee-eeeeeeeeeeee\",\"type\":\"set_runtime\","
            "\"requested_at\":\"2026-12-04T12:00:01Z\",\"requested_by\":{\"actor_type\":"
            "\"tenant-operator\",\"actor_id\":\"55555555-5555-4555-8555-555555555555\"},"
            "\"idempotency_key\":\"ffffffff-ffff-4fff-8fff-ffffffffffff\",\"payload\":{"
            "\"runtime_revision\":1,\"base_revision\":0,\"base_boot_counter\":4,"
            "\"hardware_binding_id\":\"44444444-4444-4444-8444-444444444444\","
            "\"patch\":{\"segments\":[{\"segment_index\":0,"
            "\"colors\":[\"#ABCDEF\",\"#010203\",\"#445566\"]}]}}}";
        CHECK(executor.execute(three_colors_command, sizeof(three_colors_command) - 1) == ESP_OK);
        CHECK(state.revision() == 1);

        esp_pixels_composer::AtScene materialized{};
        state.materialize(three_color_baseline, materialized);
        CHECK(materialized.segments[0].params.color_source == esp_pixels_fx::FX_COLOR_SOURCE_COLORS);
        CHECK(materialized.segments[0].params.color[0].r == 0xAB &&
             materialized.segments[0].params.color[0].g == 0xCD &&
             materialized.segments[0].params.color[0].b == 0xEF);
        CHECK(materialized.segments[0].params.color[1].r == 0x01 &&
             materialized.segments[0].params.color[1].g == 0x02 &&
             materialized.segments[0].params.color[1].b == 0x03);
        CHECK(materialized.segments[0].params.color[2].r == 0x44 &&
             materialized.segments[0].params.color[2].g == 0x55 &&
             materialized.segments[0].params.color[2].b == 0x66);

        // The real compositor actually rendered slot 0 (primary) on the pixels.
        const esp_pixels_fx::CRGB pixel = readPixel(three_color_sink, 0);
        CHECK(pixel.r == 0xAB && pixel.g == 0xCD && pixel.b == 0xEF);

        char fragment[kRuntimeObjectWorstCaseBytes]{};
        size_t fragment_size = 0;
        CHECK(serializeRuntimeObject(state, fragment, sizeof(fragment), fragment_size) == ESP_OK);
        cJSON *runtime_json = cJSON_ParseWithLengthOpts(fragment, fragment_size, nullptr, false);
        const cJSON *segments_json =
            runtime_json ? cJSON_GetObjectItemCaseSensitive(runtime_json, "segments") : nullptr;
        const cJSON *segment0_json = segments_json ? cJSON_GetArrayItem(segments_json, 0) : nullptr;
        const cJSON *colors_json =
            segment0_json ? cJSON_GetObjectItemCaseSensitive(segment0_json, "colors") : nullptr;
        CHECK(cJSON_IsArray(colors_json) && cJSON_GetArraySize(colors_json) == 3);
        CHECK(cJSON_IsString(cJSON_GetArrayItem(colors_json, 1)) &&
             std::strcmp(cJSON_GetArrayItem(colors_json, 1)->valuestring, "#010203") == 0);
        CHECK(cJSON_IsString(cJSON_GetArrayItem(colors_json, 2)) &&
             std::strcmp(cJSON_GetArrayItem(colors_json, 2)->valuestring, "#445566") == 0);
        cJSON_Delete(runtime_json);
    }

    // =========================================================================
    // Section 13 -- F2 (PARECER-CODEX.md review, then its 05/12/2026
    // follow-up): config A -> runtime adjustment -> config/preset B durably
    // lands -> partial adjustment. Reproduces main.cpp's own missing call
    // site: without reseeding RuntimeState against the NEW baseline when a
    // durable apply_config/activate_preset lands, a later set_runtime would
    // materialize A's stale segment count/values onto B's topology.
    //
    // Also proves the CORRECTED revision policy: SeedReason::ConfigChanged
    // leaves revision() completely UNTOUCHED (an earlier revision of this
    // fix advanced it by 1 instead -- a locally-invented revision the
    // backend never issued, which the real backend's
    // ingestion/ingestor.go:handleState rejects outright with
    // "runtime_revision_ahead", PERMANENTLY, since there is no resync path
    // once that check fires; traced against the real backend source,
    // easyled-platform-runtime-control-20261129). This models the
    // backend's own invariant directly: a `desiredRev` the backend would
    // hold on file (here, the revision of the last command it actually
    // issued and the device actually applied) must never be exceeded by
    // what the device reports, across the reconfiguration.
    // =========================================================================
    {
        static FakeSink reconfig_sink;
        reconfig_sink.configure(1, 20, 20);
        static esp_pixels_composer::Composer reconfig_composer;
        CHECK(reconfig_composer.build(reconfig_sink) == ESP_OK);

        esp_pixels_fx::FxParams a_params{};
        a_params.color[0] = {10, 20, 30};
        a_params.color_source = esp_pixels_fx::FX_COLOR_SOURCE_COLORS;
        CHECK(reconfig_composer.addSegment(0, 20, esp_pixels_fx::FX_SOLID, a_params, 255,
                                           esp_pixels_composer::BlendMode::Replace, 255, false,
                                           1) == ESP_OK);
        CHECK(reconfig_composer.renderFrame(100) == ESP_OK);

        // The SAME storage ManualCompositorTarget binds by reference and
        // seed()/materialize() read from -- reassigned in place below to
        // simulate a durable apply_config/activate_preset landing, exactly
        // as main.cpp's own TransactionalPixelActivationTarget::
        // active_scene_ is reassigned and RuntimeCompositorAdapter::
        // baseline() reads it through.
        esp_pixels_composer::AtScene reconfig_baseline{};
        reconfig_baseline.count = 1;
        reconfig_baseline.brightness = 255;
        reconfig_baseline.segments[0].start = 0;
        reconfig_baseline.segments[0].stop = 20;
        reconfig_baseline.segments[0].effect_id = esp_pixels_fx::FX_SOLID;
        reconfig_baseline.segments[0].params = a_params;
        reconfig_baseline.segments[0].brightness = 255;
        reconfig_baseline.segments[0].id = 1;

        FakeJournal journal;
        CapturingEventSink sink_events;
        FixedTimestampSource clock;
        RuntimeState state;
        state.seed(reconfig_baseline); // Boot
        CHECK(state.revision() == 0);
        ManualCompositorTarget target(reconfig_composer, reconfig_baseline);
        Executor executor(journal, sink_events, clock, "11111111-1111-4111-8111-111111111111",
                          "44444444-4444-4444-8444-444444444444", 4, state, target);

        // Config A: one runtime adjustment (global brightness 255 -> 150).
        static const char adjust_a[] =
            "{\"command_id\":\"c1111111-1111-4111-8111-111111111111\",\"type\":\"set_runtime\","
            "\"requested_at\":\"2026-12-04T13:00:00Z\",\"requested_by\":{\"actor_type\":"
            "\"tenant-operator\",\"actor_id\":\"55555555-5555-4555-8555-555555555555\"},"
            "\"idempotency_key\":\"c2222222-2222-4222-8222-222222222222\",\"payload\":{"
            "\"runtime_revision\":1,\"base_revision\":0,\"base_boot_counter\":4,"
            "\"hardware_binding_id\":\"44444444-4444-4444-8444-444444444444\","
            "\"patch\":{\"brightness\":150}}}";
        CHECK(executor.execute(adjust_a, sizeof(adjust_a) - 1) == ESP_OK);
        CHECK(state.revision() == 1);

        // Config/preset B durably lands: two segments, different topology.
        // Reconfigure the real compositor first (as apply_config's own
        // executor would), then reassign the shared baseline storage and
        // reseed.
        esp_pixels_composer::SegmentSpec b_specs[2]{};
        esp_pixels_fx::FxParams b_params0{};
        b_params0.color[0] = {40, 50, 60};
        b_params0.color_source = esp_pixels_fx::FX_COLOR_SOURCE_COLORS;
        b_specs[0].start = 0;
        b_specs[0].stop = 10;
        b_specs[0].effect_id = esp_pixels_fx::FX_SOLID;
        b_specs[0].params = b_params0;
        b_specs[0].brightness = 255;
        b_specs[0].id = 1;
        esp_pixels_fx::FxParams b_params1{};
        b_params1.color[0] = {70, 80, 90};
        b_params1.color_source = esp_pixels_fx::FX_COLOR_SOURCE_COLORS;
        b_specs[1].start = 10;
        b_specs[1].stop = 20;
        b_specs[1].effect_id = esp_pixels_fx::FX_SOLID;
        b_specs[1].params = b_params1;
        b_specs[1].brightness = 255;
        b_specs[1].id = 2;
        CHECK(reconfig_composer.applyConfig(b_specs, 2) == ESP_OK);
        CHECK(reconfig_composer.renderFrame(200) == ESP_OK);

        reconfig_baseline.count = 2;
        reconfig_baseline.brightness = 255;
        reconfig_baseline.segments[0] = b_specs[0];
        reconfig_baseline.segments[1] = b_specs[1];

        state.seed(reconfig_baseline, SeedReason::ConfigChanged);
        // Unchanged by the reseed -- models the real backend's own
        // invariant (ingestion/ingestor.go:handleState,
        // easyled-platform-runtime-control-20261129): `desiredRev` is the
        // revision of the last command the backend actually issued and this
        // device actually applied (1, from adjust_a above); the device must
        // never report a revision exceeding it, or the backend rejects the
        // ENTIRE state message with "runtime_revision_ahead", permanently
        // (no resync path exists once that check fires). An earlier
        // revision of this fix advanced revision() by 1 here instead -- a
        // locally-invented revision the backend never issued, which this
        // exact check would have rejected.
        constexpr uint32_t kDesiredRevOnBackend = 1;
        CHECK(state.revision() == 1);
        CHECK(state.revision() <= kDesiredRevOnBackend);

        // Known residual gap (documented, not solved here -- see
        // docs/RUNTIME-CONTROL-OPEN-QUESTIONS.md): because revision() is
        // left untouched, an already-in-flight command computed against A
        // whose base_revision (1) coincidentally still equals the
        // post-reconfig revision() could still pass Executor::execute()'s
        // base_revision check. A `{"on":false}` global patch has no
        // segment_index for apply()'s own existence check to catch either.
        // This is a genuine backend-contract gap (the backend's own
        // "stale intent" recovery in CreateSetRuntime only protects
        // commands ISSUED after it observes the new topology, not one
        // already outbound when a device-local reconfiguration happens),
        // not something invented or papered over locally.

        // Partial adjustment against B with the CORRECT (unchanged) base
        // succeeds and materializes onto B's topology -- segment index 1
        // exists only in B, proving the reseed updated
        // segment_count_/identity, not just the global brightness/on
        // fields.
        static const char adjust_b[] =
            "{\"command_id\":\"c5555555-5555-4555-8555-555555555555\",\"type\":\"set_runtime\","
            "\"requested_at\":\"2026-12-04T13:00:10Z\",\"requested_by\":{\"actor_type\":"
            "\"tenant-operator\",\"actor_id\":\"55555555-5555-4555-8555-555555555555\"},"
            "\"idempotency_key\":\"c6666666-6666-4666-8666-666666666666\",\"payload\":{"
            "\"runtime_revision\":2,\"base_revision\":1,\"base_boot_counter\":4,"
            "\"hardware_binding_id\":\"44444444-4444-4444-8444-444444444444\","
            "\"patch\":{\"segments\":[{\"segment_index\":1,\"brightness\":42}]}}}";
        CHECK(executor.execute(adjust_b, sizeof(adjust_b) - 1) == ESP_OK);
        CHECK(state.revision() == 2);

        cJSON *applied_event = cJSON_Parse(sink_events.last());
        const cJSON *applied_type = cJSON_GetObjectItemCaseSensitive(applied_event, "event_type");
        CHECK(cJSON_IsString(applied_type) &&
             std::strcmp(applied_type->valuestring, "command_applied") == 0);
        cJSON_Delete(applied_event);

        esp_pixels_composer::AtScene materialized_final{};
        state.materialize(reconfig_baseline, materialized_final);
        CHECK(materialized_final.count == 2);
        CHECK(materialized_final.segments[1].brightness == 42);
        CHECK(materialized_final.segments[0].brightness == 255); // B's own baseline, untouched
    }

    // =========================================================================
    // Section 14 -- F3 (PARECER-CODEX.md review): a full
    // esp_pixels_composer::MAX_SEGMENTS runtime object must fit
    // kRuntimeObjectWorstCaseBytes, and the complete StateReport embedding
    // it must fit the same worst-case budget pixels_control_runtime.hpp's
    // MqttTelemetrySink::buffer_ now uses (computed here from the same
    // public constants, without a new dependency on that component) --
    // the exact ESP_ERR_INVALID_SIZE the review probe hit at only 3
    // segments (384-byte buffer, 384-byte output) must not recur at the
    // declared capability ceiling.
    // =========================================================================
    {
        // Mirrors pixels_control_runtime.hpp's kStateWithRuntimeWorstCaseBytes
        // without depending on that component (see this file's own header
        // comment on why no second, hand-built state document path exists).
        constexpr size_t kStateBufferBytesForTest =
            pixels_firmware::kMaxStateBytes + kRuntimeObjectWorstCaseBytes;

        esp_pixels_composer::AtScene full_baseline{};
        full_baseline.count = esp_pixels_composer::MAX_SEGMENTS;
        full_baseline.brightness = 255;
        for (uint8_t i = 0; i < esp_pixels_composer::MAX_SEGMENTS; ++i) {
            full_baseline.segments[i].start = static_cast<uint16_t>(i);
            full_baseline.segments[i].stop = static_cast<uint16_t>(i + 1);
            full_baseline.segments[i].effect_id = esp_pixels_fx::FX_SOLID;
            full_baseline.segments[i].brightness = 255;
            full_baseline.segments[i].id = static_cast<uint32_t>(i + 1);
        }

        RuntimeState full_state;
        full_state.seed(full_baseline);
        // Every segment gets 3 colours (the worst case the budget accounts
        // for) via a real patch, exactly as a backend command would send.
        RuntimePatch full_patch{};
        full_patch.segment_count = esp_pixels_composer::MAX_SEGMENTS;
        for (uint8_t i = 0; i < esp_pixels_composer::MAX_SEGMENTS; ++i) {
            SegmentPatch &sp = full_patch.segments[i];
            sp.segment_index = i;
            sp.has_on = true;
            sp.on = true;
            sp.has_brightness = true;
            sp.brightness = 255;
            sp.has_effect_id = true;
            sp.effect_id = 255;
            sp.color_count = 3;
            std::memcpy(sp.colors[0], "#FFFFFF", kColorTextBytes);
            std::memcpy(sp.colors[1], "#FFFFFF", kColorTextBytes);
            std::memcpy(sp.colors[2], "#FFFFFF", kColorTextBytes);
            sp.has_speed = true;
            sp.speed = 255;
            sp.has_intensity = true;
            sp.intensity = 255;
        }
        PatchError full_error = PatchError::None;
        RuntimeState full_candidate{};
        CHECK(full_state.apply(full_patch, 0xFFFFFFFFu, full_error, full_candidate) == ESP_OK);
        full_state = full_candidate;

        char full_fragment[kRuntimeObjectWorstCaseBytes]{};
        size_t full_fragment_size = 0;
        CHECK(serializeRuntimeObject(full_state, full_fragment, sizeof(full_fragment),
                                     full_fragment_size) == ESP_OK);
        std::printf("32-segment runtime fragment bytes: %u (budget %u)\n",
                   static_cast<unsigned>(full_fragment_size),
                   static_cast<unsigned>(kRuntimeObjectWorstCaseBytes));
        CHECK(full_fragment_size < kRuntimeObjectWorstCaseBytes);

        pixels_firmware::StateReport full_report{};
        full_report.device_id = "11111111-1111-4111-8111-111111111111";
        full_report.hardware_binding_id = "44444444-4444-4444-8444-444444444444";
        full_report.generation = 1;
        full_report.boot_counter = 4;
        full_report.state_sequence = 1;
        full_report.reported_at = "2026-12-04T13:30:00Z";
        full_report.firmware_version = "0.1.0-m0.8187c33.1127.p1";
        full_report.mode = pixels_firmware::DeviceMode::ConfigActive;
        full_report.config_version = 1;
        full_report.last_applied_command_id = nullptr;
        full_report.runtime_json_fragment = full_fragment;

        static char full_state_buffer[kStateBufferBytesForTest]{};
        size_t full_state_size = 0;
        const esp_err_t full_state_result = pixels_firmware::serializeState(
            full_report, full_state_buffer, sizeof(full_state_buffer), full_state_size);
        CHECK(full_state_result == ESP_OK);
        std::printf("32-segment state document bytes: %u (budget %u)\n",
                   static_cast<unsigned>(full_state_size),
                   static_cast<unsigned>(kStateBufferBytesForTest));
        CHECK(full_state_size < kStateBufferBytesForTest);

        cJSON *full_state_json =
            cJSON_ParseWithLengthOpts(full_state_buffer, full_state_size, nullptr, false);
        CHECK(cJSON_IsObject(full_state_json));
        const cJSON *full_runtime = cJSON_GetObjectItemCaseSensitive(full_state_json, "runtime");
        const cJSON *full_segments =
            full_runtime ? cJSON_GetObjectItemCaseSensitive(full_runtime, "segments") : nullptr;
        CHECK(cJSON_IsArray(full_segments) &&
             cJSON_GetArraySize(full_segments) == esp_pixels_composer::MAX_SEGMENTS);
        cJSON_Delete(full_state_json);
    }

    // =========================================================================
    // Section 15 -- F4 (PARECER-CODEX.md review): three more scenarios the
    // review asked for directly -- a 0->3 revision jump followed by a
    // base=3 adjustment, a missing-required-field envelope, and a wrong
    // hardware_binding_id (Section 9 only varies boot_counter).
    // =========================================================================
    {
        // (a) 0 -> 3 jump (matching the review's separate probes/ target:
        // "PROBE backend_revision_exact=PASS revision=3 apply_rc=0"),
        // followed by a base=3 adjustment -- apply() adopts the backend's
        // runtime_revision verbatim even across a multi-step jump.
        {
            FakeJournal journal;
            CapturingEventSink sink_events;
            FixedTimestampSource clock;
            RuntimeState state;
            state.seed(baseline);
            ManualCompositorTarget target(composer, baseline);
            Executor executor(journal, sink_events, clock, "11111111-1111-4111-8111-111111111111",
                              "44444444-4444-4444-8444-444444444444", 4, state, target);

            static const char jump_command[] =
                "{\"command_id\":\"d1111111-1111-4111-8111-111111111111\",\"type\":\"set_runtime\","
                "\"requested_at\":\"2026-12-04T14:00:00Z\",\"requested_by\":{\"actor_type\":"
                "\"tenant-operator\",\"actor_id\":\"55555555-5555-4555-8555-555555555555\"},"
                "\"idempotency_key\":\"d2222222-2222-4222-8222-222222222222\",\"payload\":{"
                "\"runtime_revision\":3,\"base_revision\":0,\"base_boot_counter\":4,"
                "\"hardware_binding_id\":\"44444444-4444-4444-8444-444444444444\","
                "\"patch\":{\"on\":true}}}";
            CHECK(state.revision() == 0);
            CHECK(executor.execute(jump_command, sizeof(jump_command) - 1) == ESP_OK);
            CHECK(state.revision() == 3);

            static const char follow_up[] =
                "{\"command_id\":\"d3333333-3333-4333-8333-333333333333\",\"type\":\"set_runtime\","
                "\"requested_at\":\"2026-12-04T14:00:01Z\",\"requested_by\":{\"actor_type\":"
                "\"tenant-operator\",\"actor_id\":\"55555555-5555-4555-8555-555555555555\"},"
                "\"idempotency_key\":\"d4444444-4444-4444-8444-444444444444\",\"payload\":{"
                "\"runtime_revision\":4,\"base_revision\":3,\"base_boot_counter\":4,"
                "\"hardware_binding_id\":\"44444444-4444-4444-8444-444444444444\","
                "\"patch\":{\"brightness\":200}}}";
            CHECK(executor.execute(follow_up, sizeof(follow_up) - 1) == ESP_OK);
            CHECK(state.revision() == 4);
            CHECK(state.brightness() == 200);
        }

        // (b) a missing required field (hardware_binding_id absent
        // entirely) is an invalid envelope, not a boot/binding mismatch --
        // rejected before any guard check, state untouched.
        {
            FakeJournal journal;
            CapturingEventSink sink_events;
            FixedTimestampSource clock;
            RuntimeState state;
            state.seed(baseline);
            ManualCompositorTarget target(composer, baseline);
            Executor executor(journal, sink_events, clock, "11111111-1111-4111-8111-111111111111",
                              "44444444-4444-4444-8444-444444444444", 4, state, target);

            static const char missing_fields_command[] =
                "{\"command_id\":\"d5555555-5555-4555-8555-555555555555\",\"type\":\"set_runtime\","
                "\"requested_at\":\"2026-12-04T14:00:02Z\",\"requested_by\":{\"actor_type\":"
                "\"tenant-operator\",\"actor_id\":\"55555555-5555-4555-8555-555555555555\"},"
                "\"idempotency_key\":\"d6666666-6666-4666-8666-666666666666\",\"payload\":{"
                "\"runtime_revision\":1,\"base_revision\":0,"
                "\"patch\":{\"on\":true}}}";
            CHECK(state.revision() == 0);
            CHECK(executor.execute(missing_fields_command, sizeof(missing_fields_command) - 1) ==
                 ESP_OK);
            CHECK(state.revision() == 0);

            cJSON *event = cJSON_Parse(sink_events.last());
            const cJSON *event_type = cJSON_GetObjectItemCaseSensitive(event, "event_type");
            CHECK(cJSON_IsString(event_type) &&
                 std::strcmp(event_type->valuestring, "command_rejected") == 0);
            cJSON_Delete(event);
        }

        // (c) wrong hardware_binding_id, correct boot_counter -- the other
        // half of the boot/binding guard Section 9 did not cover.
        {
            FakeJournal journal;
            CapturingEventSink sink_events;
            FixedTimestampSource clock;
            RuntimeState state;
            state.seed(baseline);
            ManualCompositorTarget target(composer, baseline);
            Executor executor(journal, sink_events, clock, "11111111-1111-4111-8111-111111111111",
                              "44444444-4444-4444-8444-444444444444", 4, state, target);

            static const char wrong_binding_command[] =
                "{\"command_id\":\"d7777777-7777-4777-8777-777777777777\",\"type\":\"set_runtime\","
                "\"requested_at\":\"2026-12-04T14:00:03Z\",\"requested_by\":{\"actor_type\":"
                "\"tenant-operator\",\"actor_id\":\"55555555-5555-4555-8555-555555555555\"},"
                "\"idempotency_key\":\"d8888888-8888-4888-8888-888888888888\",\"payload\":{"
                "\"runtime_revision\":1,\"base_revision\":0,\"base_boot_counter\":4,"
                "\"hardware_binding_id\":\"99999999-9999-4999-8999-999999999999\","
                "\"patch\":{\"on\":true}}}";
            CHECK(state.revision() == 0);
            CHECK(executor.execute(wrong_binding_command, sizeof(wrong_binding_command) - 1) == ESP_OK);
            CHECK(state.revision() == 0);

            cJSON *event = cJSON_Parse(sink_events.last());
            const cJSON *event_type = cJSON_GetObjectItemCaseSensitive(event, "event_type");
            const cJSON *payload = cJSON_GetObjectItemCaseSensitive(event, "payload");
            const cJSON *reason =
                payload ? cJSON_GetObjectItemCaseSensitive(payload, "reason_code") : nullptr;
            CHECK(cJSON_IsString(event_type) &&
                 std::strcmp(event_type->valuestring, "command_failed") == 0);
            CHECK(cJSON_IsString(reason) &&
                 std::strcmp(reason->valuestring, "runtime_boot_mismatch") == 0);
            cJSON_Delete(event);
        }
    }

    std::printf("RUNTIME_CONTROL_VALIDATION checks=%d failures=%d RESULT=%s\n", checks, failures,
               failures == 0 ? "ALL_PASS" : "FAIL");
    for (;;) { vTaskDelay(pdMS_TO_TICKS(1000)); }
}
