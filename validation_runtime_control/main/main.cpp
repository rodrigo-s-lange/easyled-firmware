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
        char runtime_fragment[384]{};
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

        char state_buffer[1024]{};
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

        // The compositor was never touched by a rejected command.
        CHECK(readPixel(sink, 0).r == 255 && readPixel(sink, 0).g == 0 && readPixel(sink, 0).b == 0);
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

    std::printf("RUNTIME_CONTROL_VALIDATION checks=%d failures=%d RESULT=%s\n", checks, failures,
               failures == 0 ? "ALL_PASS" : "FAIL");
    for (;;) { vTaskDelay(pdMS_TO_TICKS(1000)); }
}
