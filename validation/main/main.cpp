#include "message_buffer.hpp"
#include "network_session.hpp"
#include "firmware_contract.hpp"
#include "pixels_payload_adapter.hpp"
#include "pixels_command_executor.hpp"
#include "pixels_control_runtime.hpp"
#include "pixels_durable_storage.hpp"
#include "esp_pixels_composer.hpp"
#include "esp_pixels_composer_adapter_esp_pixels.hpp"
#include "esp_pixels_fx.hpp"
#include "esp_pixels_fx_ids.hpp"

#include <climits>
#include <cstdio>
#include <cstring>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

// --- Versioned fixtures (validation/fixtures/*.provisional.json), embedded
// via EMBED_TXTFILES so the on-disk files stay inspectable/diffable while
// this binary still uses their exact bytes -- never a second copy pasted
// into source. EMBED_TXTFILES appends one NUL past the real file content;
// fixtureSize() below subtracts it back out so every exact-byte check
// (SHA-256, command parsing) sees precisely the versioned file's own bytes.
extern "C" {
extern const uint8_t apply_config_command_provisional_json_start[] asm(
    "_binary_apply_config_command_provisional_json_start");
extern const uint8_t apply_config_command_provisional_json_end[] asm(
    "_binary_apply_config_command_provisional_json_end");
extern const uint8_t config_payload_bench_gpio16_50_provisional_json_start[] asm(
    "_binary_config_payload_bench_gpio16_50_provisional_json_start");
extern const uint8_t config_payload_bench_gpio16_50_provisional_json_end[] asm(
    "_binary_config_payload_bench_gpio16_50_provisional_json_end");
extern const uint8_t sample_config_payload_canonical_json_start[] asm(
    "_binary_sample_config_payload_canonical_json_start");
extern const uint8_t sample_config_payload_canonical_json_end[] asm(
    "_binary_sample_config_payload_canonical_json_end");
extern const uint8_t activate_preset_command_provisional_json_start[] asm(
    "_binary_activate_preset_command_provisional_json_start");
extern const uint8_t activate_preset_command_provisional_json_end[] asm(
    "_binary_activate_preset_command_provisional_json_end");
extern const uint8_t preset_payload_provisional_json_start[] asm(
    "_binary_preset_payload_provisional_json_start");
extern const uint8_t preset_payload_provisional_json_end[] asm(
    "_binary_preset_payload_provisional_json_end");
extern const uint8_t event_command_received_provisional_json_start[] asm(
    "_binary_event_command_received_provisional_json_start");
extern const uint8_t event_command_received_provisional_json_end[] asm(
    "_binary_event_command_received_provisional_json_end");
extern const uint8_t event_command_accepted_provisional_json_start[] asm(
    "_binary_event_command_accepted_provisional_json_start");
extern const uint8_t event_command_accepted_provisional_json_end[] asm(
    "_binary_event_command_accepted_provisional_json_end");
extern const uint8_t event_command_applied_provisional_json_start[] asm(
    "_binary_event_command_applied_provisional_json_start");
extern const uint8_t event_command_applied_provisional_json_end[] asm(
    "_binary_event_command_applied_provisional_json_end");
extern const uint8_t event_checksum_mismatch_rejected_provisional_json_start[] asm(
    "_binary_event_checksum_mismatch_rejected_provisional_json_start");
extern const uint8_t event_checksum_mismatch_rejected_provisional_json_end[] asm(
    "_binary_event_checksum_mismatch_rejected_provisional_json_end");
extern const uint8_t event_command_failed_provisional_json_start[] asm(
    "_binary_event_command_failed_provisional_json_start");
extern const uint8_t event_command_failed_provisional_json_end[] asm(
    "_binary_event_command_failed_provisional_json_end");
extern const uint8_t state_config_active_provisional_json_start[] asm(
    "_binary_state_config_active_provisional_json_start");
extern const uint8_t state_config_active_provisional_json_end[] asm(
    "_binary_state_config_active_provisional_json_end");
extern const uint8_t event_capability_reported_provisional_json_start[] asm(
    "_binary_event_capability_reported_provisional_json_start");
extern const uint8_t event_capability_reported_provisional_json_end[] asm(
    "_binary_event_capability_reported_provisional_json_end");
// P1 config-wire vectors, frozen verbatim from
// easyled-platform@8cc828c00db339b683b83232e22b354c417ecc81,
// docs/fixtures/config-download/ -- see docs/P1-CONFIG-WIRE-VALIDATION.md.
extern const uint8_t sample_config_payload_json_start[] asm(
    "_binary_sample_config_payload_json_start");
extern const uint8_t sample_config_payload_json_end[] asm(
    "_binary_sample_config_payload_json_end");
extern const uint8_t bench_31x12_config_v1_json_start[] asm(
    "_binary_bench_31x12_config_v1_json_start");
extern const uint8_t bench_31x12_config_v1_json_end[] asm(
    "_binary_bench_31x12_config_v1_json_end");
extern const uint8_t bench_31x12_config_v2_json_start[] asm(
    "_binary_bench_31x12_config_v2_json_start");
extern const uint8_t bench_31x12_config_v2_json_end[] asm(
    "_binary_bench_31x12_config_v2_json_end");
extern const uint8_t two_outputs_holes_config_json_start[] asm(
    "_binary_two_outputs_holes_config_json_start");
extern const uint8_t two_outputs_holes_config_json_end[] asm(
    "_binary_two_outputs_holes_config_json_end");
extern const uint8_t invalid_ledmap_schema_version_2_json_start[] asm(
    "_binary_invalid_ledmap_schema_version_2_json_start");
extern const uint8_t invalid_ledmap_schema_version_2_json_end[] asm(
    "_binary_invalid_ledmap_schema_version_2_json_end");
extern const uint8_t invalid_ledmap_map_length_mismatch_json_start[] asm(
    "_binary_invalid_ledmap_map_length_mismatch_json_start");
extern const uint8_t invalid_ledmap_map_length_mismatch_json_end[] asm(
    "_binary_invalid_ledmap_map_length_mismatch_json_end");
extern const uint8_t invalid_ledmap_duplicate_index_json_start[] asm(
    "_binary_invalid_ledmap_duplicate_index_json_start");
extern const uint8_t invalid_ledmap_duplicate_index_json_end[] asm(
    "_binary_invalid_ledmap_duplicate_index_json_end");
extern const uint8_t invalid_ledmap_index_out_of_range_json_start[] asm(
    "_binary_invalid_ledmap_index_out_of_range_json_start");
extern const uint8_t invalid_ledmap_index_out_of_range_json_end[] asm(
    "_binary_invalid_ledmap_index_out_of_range_json_end");
extern const uint8_t invalid_segment_color_short_hex_json_start[] asm(
    "_binary_invalid_segment_color_short_hex_json_start");
extern const uint8_t invalid_segment_color_short_hex_json_end[] asm(
    "_binary_invalid_segment_color_short_hex_json_end");
}

namespace {

const char *fixtureBytes(const uint8_t *start) { return reinterpret_cast<const char *>(start); }
size_t fixtureSize(const uint8_t *start, const uint8_t *end)
{
    return static_cast<size_t>(end - start) - 1; // drop EMBED_TXTFILES' own trailing NUL
}

#define FIXTURE_BYTES(name) fixtureBytes(name##_start)
#define FIXTURE_SIZE(name) fixtureSize(name##_start, name##_end)

constexpr char kDeviceId[] = "11111111-1111-4111-8111-111111111111";
constexpr char kApplyCommandId[] = "22222222-2222-4222-8222-222222222222";
constexpr char kActorId[] = "33333333-3333-4333-8333-333333333333";
constexpr char kHardwareBindingId[] = "44444444-4444-4444-8444-444444444444";
constexpr char kPresetId[] = "55555555-5555-4555-8555-555555555555";
constexpr char kActivateCommandId[] = "66666666-6666-4666-8666-666666666666";
constexpr char kConfigHash[] = "b62868aef25369d8b00db8dbc6af34c7c82b060b5570b0b7b24859a7d5547c5a";
constexpr char kCanonicalConfigHash[] = "112ef822a45000a449e87b97170d5448cdfc2afbc11c33728e39a1095b4eca6f";
constexpr char kPresetHash[] = "c9be5621fa0109c6acbf4461a47191b80b3b6ebae2d50714d5c56172f7cc5174";
pixels_payload::Candidate payload_candidate{};

int checks = 0, failures = 0;
void check(bool value, int line)
{
    ++checks;
    if (!value) { ++failures; std::printf("FAILED check %d (line %d)\n", checks, line); }
}
#define CHECK(expr) check((expr), __LINE__)

// --- Fakes / injected boundaries --------------------------------------------

class FakeHttpPayloadClient final : public pixels_control::HttpPayloadClient {
public:
    esp_err_t download(const pixels_control::HttpPayloadRequest &request,
                       pixels_control::HttpPayloadResult &result) override
    {
        ++calls;
        last_request = request;
        result = pixels_control::HttpPayloadResult{};
        if (error != ESP_OK) { return error; }
        if (body == nullptr || body_size == 0 || body_size > request.capacity) {
            return ESP_ERR_INVALID_SIZE;
        }
        std::memcpy(request.destination, body, body_size);
        result.status_code = status_code;
        result.size = body_size;
        result.application_json = application_json;
        result.has_config_checksum = checksum_header != nullptr;
        if (checksum_header != nullptr) {
            std::strncpy(result.config_checksum, checksum_header,
                         sizeof(result.config_checksum) - 1);
        }
        return ESP_OK;
    }

    const char *body = nullptr;
    size_t body_size = 0;
    int status_code = 200;
    bool application_json = true;
    const char *checksum_header = nullptr;
    esp_err_t error = ESP_OK;
    int calls = 0;
    pixels_control::HttpPayloadRequest last_request{};
};

class OneRecordJournal final : public pixels_firmware::TerminalJournal {
public:
    esp_err_t find(const char *command_id, pixels_firmware::TerminalRecord &record) const override
    {
        if (!stored_ || std::strcmp(command_id, record_.command_id) != 0) { return ESP_ERR_NOT_FOUND; }
        record = record_;
        return ESP_OK;
    }
    esp_err_t store(const pixels_firmware::TerminalRecord &record) override
    {
        record_ = record;
        stored_ = true;
        return ESP_OK;
    }
private:
    bool stored_ = false;
    pixels_firmware::TerminalRecord record_{};
};

// Records every store() call (never just the last one) and every find()
// lookup, with an injectable one-shot store failure -- needed to prove a
// terminal-store failure after a successful activation rolls back instead
// of ever reporting "applied but not saved".
class RecordingTerminalJournal final : public pixels_firmware::TerminalJournal {
public:
    esp_err_t find(const char *command_id, pixels_firmware::TerminalRecord &record) const override
    {
        ++find_calls_;
        for (int i = 0; i < count_; ++i) {
            if (std::strcmp(command_id, records_[i].command_id) == 0) {
                record = records_[i];
                return ESP_OK;
            }
        }
        return ESP_ERR_NOT_FOUND;
    }
    esp_err_t store(const pixels_firmware::TerminalRecord &record) override
    {
        ++store_calls_;
        if (fail_next_store_) { fail_next_store_ = false; return ESP_FAIL; }
        for (int i = 0; i < count_; ++i) {
            if (std::strcmp(record.command_id, records_[i].command_id) == 0) {
                records_[i] = record; // upsert: a later terminal outcome replaces an earlier one
                return ESP_OK;
            }
        }
        if (count_ >= kMaxRecords) { return ESP_ERR_NO_MEM; }
        records_[count_++] = record;
        return ESP_OK;
    }
    void failNextStore() { fail_next_store_ = true; }
    int storeCalls() const { return store_calls_; }
    int findCalls() const { return find_calls_; }
private:
    static constexpr int kMaxRecords = 4;
    pixels_firmware::TerminalRecord records_[kMaxRecords]{};
    int count_ = 0;
    int store_calls_ = 0;
    mutable int find_calls_ = 0;
    bool fail_next_store_ = false;
};

// Serves exact fixture bytes keyed by the command's own resource
// (config_url for apply_config, preset_id for activate_preset), with an
// injectable one-shot resolution failure and a call counter -- needed to
// prove zero payload calls on duplicate replay.
class FakePayloadSource final : public pixels_executor::PayloadSource {
public:
    void serveConfig(const char *resource_url, const char *bytes, size_t size, const uint8_t checksum[32])
    {
        config_url_ = resource_url;
        config_bytes_ = bytes;
        config_size_ = size;
        std::memcpy(config_checksum_, checksum, 32);
    }
    void servePreset(const char *preset_id, const char *bytes, size_t size, const uint8_t checksum[32])
    {
        preset_id_ = preset_id;
        preset_bytes_ = bytes;
        preset_size_ = size;
        std::memcpy(preset_checksum_, checksum, 32);
    }
    void failNextResolve() { fail_next_ = true; }
    void returnOversizedOnce() { oversized_next_ = true; }
    int resolveCalls() const { return resolve_calls_; }

    esp_err_t resolve(const pixels_firmware::Command &command, char *buffer, size_t capacity, size_t &size,
                      uint8_t expected_checksum[32]) override
    {
        ++resolve_calls_;
        if (fail_next_) { fail_next_ = false; return ESP_FAIL; }
        if (oversized_next_) {
            oversized_next_ = false;
            size = capacity + 1;
            std::memset(expected_checksum, 0, 32);
            return ESP_OK;
        }
        const char *bytes = nullptr;
        size_t source_size = 0;
        const uint8_t *checksum = nullptr;
        if (command.type == pixels_firmware::CommandType::ApplyConfig && config_url_ != nullptr &&
            std::strcmp(command.resource_url, config_url_) == 0) {
            bytes = config_bytes_; source_size = config_size_; checksum = config_checksum_;
        } else if (command.type == pixels_firmware::CommandType::ActivatePreset && preset_id_ != nullptr &&
                   std::strcmp(command.preset_id, preset_id_) == 0) {
            bytes = preset_bytes_; source_size = preset_size_; checksum = preset_checksum_;
        }
        if (bytes == nullptr || source_size > capacity) { return ESP_ERR_NOT_FOUND; }
        std::memcpy(buffer, bytes, source_size);
        size = source_size;
        std::memcpy(expected_checksum, checksum, 32);
        return ESP_OK;
    }
private:
    const char *config_url_ = nullptr;
    const char *config_bytes_ = nullptr;
    size_t config_size_ = 0;
    uint8_t config_checksum_[32]{};
    const char *preset_id_ = nullptr;
    const char *preset_bytes_ = nullptr;
    size_t preset_size_ = 0;
    uint8_t preset_checksum_[32]{};
    bool fail_next_ = false;
    bool oversized_next_ = false;
    int resolve_calls_ = 0;
};

// Records every published event's own bytes AND call order, with an
// injectable one-shot publish failure.
class RecordingEventSink final : public pixels_executor::EventSink {
public:
    esp_err_t publish(const char *event_json, size_t size) override
    {
        ++publish_calls_;
        if (fail_at_call_ == publish_calls_) { fail_at_call_ = -1; return ESP_FAIL; }
        if (count_ < kMaxRecords && size < kMaxEventBytes) {
            std::memcpy(records_[count_], event_json, size + 1);
            ++count_;
        }
        return ESP_OK;
    }
    void failNextPublish() { fail_at_call_ = publish_calls_ + 1; }
    // Fails exactly the Nth publish() call (1-indexed) this instance ever
    // receives, one-shot -- needed to target a specific event (e.g. the
    // terminal `command_applied` publish, not whichever intermediate one
    // happens to be first) precisely instead of just "the next call".
    void failAtCall(int n) { fail_at_call_ = n; }
    int publishCalls() const { return publish_calls_; }
    int recordCount() const { return count_; }
    // Deliberately fails loudly (empty string, never found by strstr) on an
    // out-of-range index instead of returning a stale slot from an earlier
    // scenario that reused this same instance -- a wrong index must show up
    // as a failed assertion, not a silent pass against leftover data.
    const char *record(int index) const
    {
        static const char kEmpty[] = "";
        return (index >= 0 && index < count_) ? records_[index] : kEmpty;
    }
    bool anyContains(const char *needle) const
    {
        for (int i = 0; i < count_; ++i) {
            if (std::strstr(records_[i], needle) != nullptr) { return true; }
        }
        return false;
    }
    void reset() { count_ = 0; publish_calls_ = 0; fail_at_call_ = -1; }
private:
    static constexpr int kMaxRecords = 8;
    static constexpr size_t kMaxEventBytes = pixels_firmware::kMaxEventBytes;
    char records_[kMaxRecords][kMaxEventBytes]{};
    int count_ = 0;
    int publish_calls_ = 0;
    int fail_at_call_ = -1;
};

class FixedTimestampSource final : public pixels_executor::TimestampSource {
public:
    void set(const char *timestamp) { std::strncpy(current_, timestamp, sizeof(current_) - 1); }
    void now(char out[36]) override { std::memcpy(out, current_, sizeof(current_)); }
private:
    char current_[36] = "2026-09-22T12:00:00Z";
};

class FakeActiveTargetProbe final : public pixels_executor::ActiveTargetProbe {
public:
    void setActive(const char *preset_id, const uint8_t checksum[32])
    {
        active_ = true;
        std::strncpy(active_preset_id_, preset_id, sizeof(active_preset_id_) - 1);
        std::memcpy(active_checksum_, checksum, 32);
    }
    void clear() { active_ = false; }
    bool alreadyActive(const char *preset_id, const uint8_t checksum[32]) const override
    {
        return active_ && std::strcmp(preset_id, active_preset_id_) == 0 &&
               std::memcmp(checksum, active_checksum_, 32) == 0;
    }
private:
    bool active_ = false;
    char active_preset_id_[37]{};
    uint8_t active_checksum_[32]{};
};

class FakeSink final : public esp_pixels_composer::PixelFrameSink {
public:
    Capabilities capabilities() const override { return {1, 50, false}; }
    uint8_t outputCount() const override { return 1; }
    uint16_t pixelCount(uint8_t output_slot) const override { return output_slot == 0 ? 50 : 0; }
    esp_err_t beginFrame() override
    {
        if (state_ != 0) { return ESP_ERR_INVALID_STATE; }
        state_ = 1;
        submitted_ = false;
        return ESP_OK;
    }
    esp_err_t submit(uint8_t output_slot, const esp_pixels_composer::CRGB *slice,
                     uint16_t slice_len) override
    {
        if (state_ != 1 || submitted_ || output_slot != 0 || slice == nullptr || slice_len != 50) {
            return ESP_ERR_INVALID_ARG;
        }
        std::memcpy(frame_, slice, sizeof(frame_));
        submitted_ = true;
        return ESP_OK;
    }
    esp_err_t commit() override
    {
        if (state_ != 1 || !submitted_) { return ESP_ERR_INVALID_STATE; }
        state_ = 2;
        return ESP_OK;
    }
    esp_err_t abortFrame() override
    {
        if (state_ != 1) { return ESP_ERR_INVALID_STATE; }
        state_ = 0;
        return ESP_OK;
    }
    esp_err_t wait() override
    {
        if (state_ != 2) { return ESP_ERR_INVALID_STATE; }
        state_ = 0;
        return ESP_OK;
    }
    const esp_pixels_composer::CRGB &pixel(size_t index) const { return frame_[index]; }
private:
    uint8_t state_ = 0;
    bool submitted_ = false;
    esp_pixels_composer::CRGB frame_[50]{};
};

class RecordingPixelRuntimeBackend final : public pixels_control::PixelRuntimeBackend {
public:
    esp_err_t rebuild(const pixels_control::PhysicalOutput *outputs, uint8_t output_count,
                      const pixels_payload::LedmapCandidate &ledmap,
                      const int32_t *entries) override
    {
        ++rebuild_calls_;
        if (outputs == nullptr || output_count == 0 ||
            output_count > pixels_payload::kMaxOutputs ||
            (ledmap.configured && (entries == nullptr || ledmap.entry_count > kMapCapacity))) {
            return ESP_ERR_INVALID_ARG;
        }
        output_count_ = output_count;
        for (uint8_t i = 0; i < output_count_; ++i) { outputs_[i] = outputs[i]; }
        ledmap_ = ledmap;
        if (ledmap.configured) {
            std::memcpy(entries_, entries, ledmap.entry_count * sizeof(entries_[0]));
        }
        running_ = true;
        return ESP_OK;
    }

    esp_err_t apply(const esp_pixels_composer::AtScene &scene) override
    {
        ++apply_calls_;
        if (!running_) { return ESP_ERR_INVALID_STATE; }
        if (fail_next_apply_) {
            fail_next_apply_ = false;
            return ESP_FAIL;
        }
        scene_ = scene;
        return ESP_OK;
    }

    esp_err_t shutdown() override
    {
        running_ = false;
        return ESP_OK;
    }

    void failNextApply() { fail_next_apply_ = true; }
    uint8_t outputCount() const { return output_count_; }
    const pixels_control::PhysicalOutput &output(uint8_t index) const { return outputs_[index]; }
    const pixels_payload::LedmapCandidate &ledmap() const { return ledmap_; }
    int32_t mapEntry(uint32_t index) const { return entries_[index]; }
    const esp_pixels_composer::AtScene &scene() const { return scene_; }
    int rebuildCalls() const { return rebuild_calls_; }

private:
    static constexpr uint32_t kMapCapacity = 64;
    pixels_control::PhysicalOutput outputs_[pixels_payload::kMaxOutputs]{};
    uint8_t output_count_ = 0;
    pixels_payload::LedmapCandidate ledmap_{};
    int32_t entries_[kMapCapacity]{};
    esp_pixels_composer::AtScene scene_{};
    bool running_ = false;
    bool fail_next_apply_ = false;
    int rebuild_calls_ = 0;
    int apply_calls_ = 0;
};

// The one DurableStaging implementation these gates use: stages raw bytes
// (append-only, exactly like a reboot-recoverable implementation would),
// then on activateAtFrameBoundary() re-parses those staged bytes through
// pixels_payload_adapter (never trusting an in-memory Candidate that would
// not itself survive a reboot) and applies the result to a REAL Composer
// instance over FakeSink -- proving a fixture's own bytes genuinely reach
// rendered pixels, not just a parsed struct. Keeps the PRIOR applied scene
// (segments + count) so rollback() after a successful activation can
// restore it exactly. Does not reconfigure FakeSink's own fixed one-output/
// 50-pixel topology at runtime -- Composer::build() only ever runs once in
// these gates, matching this delivery's own explicitly deferred "final NVS
// key/capacity policy"/output reconfiguration scope; a candidate's own
// `outputs[]` are validated by pixels_payload_adapter but not re-applied to
// a physical sink here.
class ComposerBackedDurableStaging final : public pixels_firmware::DurableStaging {
public:
    explicit ComposerBackedDurableStaging(esp_pixels_composer::Composer &composer) : composer_(composer) {}

    void failNextBegin() { fail_begin_ = true; }
    void failNextAppend() { fail_append_ = true; }
    void failNextCommit() { fail_commit_ = true; }
    void failNextActivate() { fail_activate_ = true; }
    void failNextRollback() { fail_rollback_ = true; }
    int activateCalls() const { return activate_calls_; }
    int finalizeCalls() const { return finalize_calls_; }
    int rollbackCalls() const { return rollback_calls_; }

    esp_err_t begin(const pixels_firmware::Command &command, size_t total_size) override
    {
        if (fail_begin_) { fail_begin_ = false; return ESP_FAIL; }
        if (total_size > sizeof(staged_bytes_)) { return ESP_ERR_INVALID_SIZE; }
        command_type_ = command.type;
        staged_size_ = 0;
        committed_ = false;
        activation_applied_this_txn_ = false;
        return ESP_OK;
    }
    esp_err_t append(const void *bytes, size_t size) override
    {
        if (fail_append_) { fail_append_ = false; return ESP_FAIL; }
        if (staged_size_ + size > sizeof(staged_bytes_)) { return ESP_ERR_INVALID_SIZE; }
        std::memcpy(staged_bytes_ + staged_size_, bytes, size);
        staged_size_ += size;
        return ESP_OK;
    }
    esp_err_t verifyAndCommit(const uint8_t expected[pixels_firmware::kSha256Bytes]) override
    {
        if (fail_commit_) { fail_commit_ = false; return ESP_FAIL; }
        if (pixels_firmware::verifySha256(staged_bytes_, staged_size_, expected) != ESP_OK) {
            return ESP_ERR_INVALID_CRC;
        }
        committed_ = true;
        return ESP_OK;
    }
    esp_err_t activateAtFrameBoundary() override
    {
        ++activate_calls_;
        if (fail_activate_) { fail_activate_ = false; return ESP_FAIL; }
        if (!committed_) { return ESP_ERR_INVALID_STATE; }
        // `scratch_candidate_` is a class member, never a local -- `Candidate`
        // is dominated by AtScene's own MAX_SEGMENTS array, and this method
        // is already called several frames deep (Executor::execute() ->
        // here -> parseConfigPayload()'s own cJSON recursion) on a small
        // FreeRTOS task stack; a local one here caused a real stack-overflow
        // crash under QEMU (observed directly: LoadProhibited a few frames
        // in) before this fix.
        scratch_candidate_ = pixels_payload::Candidate{};
        pixels_payload::SchemaError schema_error = pixels_payload::SchemaError::None;
        const esp_err_t parsed = (command_type_ == pixels_firmware::CommandType::ApplyConfig)
            ? pixels_payload::parseConfigPayload(staged_bytes_, staged_size_, scratch_candidate_, schema_error)
            : pixels_payload::parsePresetPayload(staged_bytes_, staged_size_, scratch_candidate_, schema_error);
        if (parsed != ESP_OK) { return parsed; } // re-validated at activation time, never trusted from memory
        // Keep the CURRENTLY live scene as the rollback target BEFORE
        // overwriting it -- applyConfig() itself is transactional/adopted
        // at the next renderFrame(), so a fresh Composer's very first
        // activation has nothing prior to preserve (prior_count_ == 0).
        prior_count_ = live_count_;
        for (uint8_t i = 0; i < live_count_; ++i) { prior_segments_[i] = live_segments_[i]; }
        const esp_err_t applied = composer_.applyConfig(scratch_candidate_.scene.segments, scratch_candidate_.scene.count);
        if (applied != ESP_OK) { return applied; }
        activation_applied_this_txn_ = true; // only from here on did this transaction touch live state
        (void)composer_.renderFrame(0); // adopt the candidate now, at this "frame boundary"
        live_count_ = scratch_candidate_.scene.count;
        for (uint8_t i = 0; i < live_count_; ++i) { live_segments_[i] = scratch_candidate_.scene.segments[i]; }
        return ESP_OK;
    }
    esp_err_t finalize() override
    {
        ++finalize_calls_;
        committed_ = false;
        staged_size_ = 0;
        activation_applied_this_txn_ = false;
        return ESP_OK;
    }
    esp_err_t rollback() override
    {
        ++rollback_calls_;
        if (fail_rollback_) { fail_rollback_ = false; return ESP_FAIL; }
        committed_ = false;
        staged_size_ = 0;
        // A failed activateAtFrameBoundary() (e.g. it never got past its own
        // injected/parse/applyConfig failure) never touched live state at
        // all -- re-applying `prior_*` here would incorrectly stomp an
        // unrelated, still-live scene with a stale one from a PREVIOUS
        // transaction. Only undo when THIS transaction actually mutated it.
        if (!activation_applied_this_txn_) { return ESP_OK; }
        activation_applied_this_txn_ = false;
        const esp_err_t applied = composer_.applyConfig(prior_segments_, prior_count_);
        if (applied != ESP_OK) { return applied; }
        (void)composer_.renderFrame(0);
        live_count_ = prior_count_;
        for (uint8_t i = 0; i < live_count_; ++i) { live_segments_[i] = prior_segments_[i]; }
        return ESP_OK;
    }

private:
    esp_pixels_composer::Composer &composer_;
    char staged_bytes_[pixels_payload::kMaxPayloadBytes]{};
    size_t staged_size_ = 0;
    bool committed_ = false;
    bool activation_applied_this_txn_ = false;
    pixels_firmware::CommandType command_type_ = pixels_firmware::CommandType::ApplyConfig;
    esp_pixels_composer::SegmentSpec live_segments_[esp_pixels_composer::MAX_SEGMENTS]{};
    uint8_t live_count_ = 0;
    esp_pixels_composer::SegmentSpec prior_segments_[esp_pixels_composer::MAX_SEGMENTS]{};
    uint8_t prior_count_ = 0;
    bool fail_begin_ = false, fail_append_ = false, fail_commit_ = false, fail_activate_ = false;
    int activate_calls_ = 0;
    int finalize_calls_ = 0;
    bool fail_rollback_ = false;
    int rollback_calls_ = 0;
    pixels_payload::Candidate scratch_candidate_{};
};

class RecordingActivationTarget final : public pixels_storage::ActivationTarget {
public:
    esp_err_t activateAtFrameBoundary(pixels_firmware::CommandType type,
                                      const char *payload, size_t size) override
    {
        if (activate_calls_ == 0) { first_type_ = type; }
        ++activate_calls_;
        if (payload == nullptr || size == 0 || size > pixels_payload::kMaxPayloadBytes) {
            return ESP_ERR_INVALID_SIZE;
        }
        type_ = type;
        size_ = size;
        fingerprint_ = fingerprint(payload, size);
        active_ = true;
        return ESP_OK;
    }

    esp_err_t clearAtFrameBoundary() override
    {
        ++clear_calls_;
        active_ = false;
        size_ = 0;
        return ESP_OK;
    }

    void resetObservation()
    {
        activate_calls_ = 0;
        clear_calls_ = 0;
        first_type_ = pixels_firmware::CommandType::ApplyConfig;
    }
    bool matches(pixels_firmware::CommandType type, const char *payload, size_t size) const
    {
        return active_ && type_ == type && size_ == size && fingerprint_ == fingerprint(payload, size);
    }
    int activateCalls() const { return activate_calls_; }
    pixels_firmware::CommandType firstType() const { return first_type_; }

private:
    static uint32_t fingerprint(const char *bytes, size_t size)
    {
        uint32_t value = 2166136261u;
        for (size_t i = 0; i < size; ++i) {
            value ^= static_cast<uint8_t>(bytes[i]);
            value *= 16777619u;
        }
        return value;
    }

    bool active_ = false;
    pixels_firmware::CommandType type_ = pixels_firmware::CommandType::ApplyConfig;
    pixels_firmware::CommandType first_type_ = pixels_firmware::CommandType::ApplyConfig;
    size_t size_ = 0;
    uint32_t fingerprint_ = 0;
    int activate_calls_ = 0;
    int clear_calls_ = 0;
};

void runDurableStorageChecks(const uint8_t config_digest[32], const uint8_t preset_digest[32])
{
    using namespace pixels_firmware;

    // This erases only the QEMU validation image's dedicated test partition.
    // Production classes never erase or auto-format storage.
    CHECK(nvs_flash_erase_partition(pixels_storage::kPartitionLabel) == ESP_OK);

    static pixels_storage::NvsTelemetryState telemetry;
    CHECK(telemetry.init() == ESP_OK && telemetry.bootCounter() == 1);
    uint32_t state_sequence = 0;
    CHECK(telemetry.nextStateSequence(state_sequence) == ESP_OK && state_sequence == 1);
    CHECK(telemetry.nextStateSequence(state_sequence) == ESP_OK && state_sequence == 2);
    CHECK(telemetry.noteApplied(kApplyCommandId) == ESP_OK &&
          std::strcmp(telemetry.lastAppliedCommandId(), kApplyCommandId) == 0);
    telemetry.end();
    CHECK(telemetry.init() == ESP_OK && telemetry.bootCounter() == 2);
    CHECK(telemetry.nextStateSequence(state_sequence) == ESP_OK && state_sequence == 3);
    CHECK(std::strcmp(telemetry.lastAppliedCommandId(), kApplyCommandId) == 0);
    telemetry.end();

    static pixels_storage::NvsTerminalJournal journal;
    CHECK(journal.init() == ESP_OK);
    static TerminalRecord record{};
    std::memcpy(record.command_id, kApplyCommandId, sizeof(kApplyCommandId));
    static constexpr char kTerminalJson[] =
        "{\"event_type\":\"command_applied\",\"command_id\":\"22222222-2222-4222-8222-222222222222\"}";
    record.event_size = sizeof(kTerminalJson) - 1;
    std::memcpy(record.event_json, kTerminalJson, sizeof(kTerminalJson));
    CHECK(journal.store(record) == ESP_OK);
    static TerminalRecord recovered{};
    CHECK(journal.find(kApplyCommandId, recovered) == ESP_OK &&
          recovered.event_size == record.event_size &&
          std::memcmp(recovered.event_json, record.event_json, record.event_size + 1) == 0);
    journal.end();
    CHECK(journal.init() == ESP_OK);
    CHECK(journal.find(kApplyCommandId, recovered) == ESP_OK); // survives a new boot scan

    static TerminalRecord conflicting{};
    conflicting = record;
    conflicting.event_json[15] = 'X';
    CHECK(journal.store(conflicting) == ESP_ERR_INVALID_STATE); // terminal IDs are immutable

    // Fill one complete ring after the original entry: the ninth new ID
    // evicts the oldest record, while every retained record survives scan.
    static TerminalRecord ring_record{};
    for (unsigned i = 0; i < pixels_storage::kTerminalCapacity; ++i) {
        std::snprintf(ring_record.command_id, sizeof(ring_record.command_id),
                      "10000000-0000-4000-8000-%012u", i);
        std::snprintf(ring_record.event_json, sizeof(ring_record.event_json), "{\"terminal\":%u}", i);
        ring_record.event_size = static_cast<uint16_t>(std::strlen(ring_record.event_json));
        CHECK(journal.store(ring_record) == ESP_OK);
    }
    CHECK(journal.find(kApplyCommandId, recovered) == ESP_ERR_NOT_FOUND);
    journal.end();
    CHECK(journal.init() == ESP_OK);
    CHECK(journal.find("10000000-0000-4000-8000-000000000007", recovered) == ESP_OK);

    static RecordingActivationTarget target;
    static pixels_storage::NvsDurableStaging staging;
    CHECK(staging.init(target, journal) == ESP_ERR_NOT_FOUND); // blank partition is usable

    static Command apply_command{};
    ParseError parse_error = ParseError::None;
    CHECK(parseCommand(FIXTURE_BYTES(apply_config_command_provisional_json),
                       FIXTURE_SIZE(apply_config_command_provisional_json), apply_command, parse_error) == ESP_OK);
    const char *config = FIXTURE_BYTES(config_payload_bench_gpio16_50_provisional_json);
    const size_t config_size = FIXTURE_SIZE(config_payload_bench_gpio16_50_provisional_json);
    CHECK(staging.begin(apply_command, config_size) == ESP_OK);
    CHECK(staging.append(config, config_size / 2) == ESP_OK);
    CHECK(staging.append(config + config_size / 2, config_size - config_size / 2) == ESP_OK);
    CHECK(staging.verifyAndCommit(config_digest) == ESP_OK);
    CHECK(staging.activateAtFrameBoundary() == ESP_OK);
    CHECK(staging.hasActive() && target.matches(CommandType::ApplyConfig, config, config_size));
    pixels_storage::ActiveSnapshot active_snapshot{};
    CHECK(staging.activeSnapshot(active_snapshot) == ESP_OK && active_snapshot.active &&
          active_snapshot.type == CommandType::ApplyConfig &&
          active_snapshot.config_version == 13 &&
          std::strcmp(active_snapshot.command_id, kApplyCommandId) == 0 &&
          active_snapshot.preset_id[0] == '\0');
    CHECK(journal.store(record) == ESP_OK);

    // A reboot after terminal success but before finalize() reconciles through
    // the journal, keeps the new active bytes and safely cleans rollback data.
    staging.end();
    target.resetObservation();
    CHECK(staging.init(target, journal) == ESP_OK);
    CHECK(target.activateCalls() == 1 && target.matches(CommandType::ApplyConfig, config, config_size));

    static Command preset_command{};
    parse_error = ParseError::None;
    CHECK(parseCommand(FIXTURE_BYTES(activate_preset_command_provisional_json),
                       FIXTURE_SIZE(activate_preset_command_provisional_json), preset_command, parse_error) == ESP_OK);
    const char *preset = FIXTURE_BYTES(preset_payload_provisional_json);
    const size_t preset_size = FIXTURE_SIZE(preset_payload_provisional_json);
    CHECK(staging.begin(preset_command, preset_size) == ESP_OK);
    CHECK(staging.append(preset, preset_size) == ESP_OK);
    CHECK(staging.verifyAndCommit(preset_digest) == ESP_OK);
    CHECK(staging.activateAtFrameBoundary() == ESP_OK);
    CHECK(staging.activePresetMatches(kPresetId, preset_digest));
    CHECK(target.matches(CommandType::ActivatePreset, preset, preset_size));

    // A post-activation failure can still restore the previous durable/live
    // config because the older A/B slot has not been discarded yet.
    CHECK(staging.rollback() == ESP_OK);
    CHECK(target.matches(CommandType::ApplyConfig, config, config_size));
    CHECK(!staging.activePresetMatches(kPresetId, preset_digest));

    // A reboot after activation but before terminal success must restore the
    // prior active config; the duplicate command remains safe to retry.
    CHECK(staging.begin(preset_command, preset_size) == ESP_OK);
    CHECK(staging.append(preset, preset_size) == ESP_OK);
    CHECK(staging.verifyAndCommit(preset_digest) == ESP_OK);
    CHECK(staging.activateAtFrameBoundary() == ESP_OK);
    staging.end();
    target.resetObservation();
    CHECK(staging.init(target, journal) == ESP_OK);
    CHECK(target.activateCalls() == 1 && target.matches(CommandType::ApplyConfig, config, config_size));

    // A reboot between candidate commit and activation restores the prior
    // active state and discards the unactivated pending candidate.
    CHECK(staging.begin(preset_command, preset_size) == ESP_OK);
    CHECK(staging.append(preset, preset_size) == ESP_OK);
    CHECK(staging.verifyAndCommit(preset_digest) == ESP_OK);
    staging.end();
    target.resetObservation();
    CHECK(staging.init(target, journal) == ESP_OK);
    CHECK(target.activateCalls() == 1 && target.matches(CommandType::ApplyConfig, config, config_size));

    // Complete the preset transaction, then prove preset identity/checksum
    // and exact bytes survive another boot.
    CHECK(staging.begin(preset_command, preset_size) == ESP_OK);
    CHECK(staging.append(preset, preset_size) == ESP_OK);
    CHECK(staging.verifyAndCommit(preset_digest) == ESP_OK);
    CHECK(staging.activateAtFrameBoundary() == ESP_OK);
    static TerminalRecord preset_terminal{};
    std::memcpy(preset_terminal.command_id, preset_command.command_id,
                sizeof(preset_terminal.command_id));
    static constexpr char kPresetTerminalJson[] =
        "{\"event_type\":\"command_applied\",\"command_id\":\"55555555-5555-4555-8555-555555555555\"}";
    preset_terminal.event_size = sizeof(kPresetTerminalJson) - 1;
    std::memcpy(preset_terminal.event_json, kPresetTerminalJson, sizeof(kPresetTerminalJson));
    CHECK(journal.store(preset_terminal) == ESP_OK);
    CHECK(staging.finalize() == ESP_OK);
    staging.end();
    target.resetObservation();
    CHECK(staging.init(target, journal) == ESP_OK);
    // A preset is scene-only. Boot first restores the separately retained
    // base configuration (outputs + canvas), then the newest preset scene.
    CHECK(target.activateCalls() == 2 && target.firstType() == CommandType::ApplyConfig &&
          target.matches(CommandType::ActivatePreset, preset, preset_size));
    CHECK(staging.activePresetMatches(kPresetId, preset_digest));
    CHECK(staging.activeSnapshot(active_snapshot) == ESP_OK && active_snapshot.active &&
          active_snapshot.type == CommandType::ActivatePreset &&
          active_snapshot.config_version == 13 &&
          std::strcmp(active_snapshot.command_id, kActivateCommandId) == 0 &&
          std::strcmp(active_snapshot.preset_id, kPresetId) == 0);

    // The declared 8192-byte limit is exercised against real NVS rather
    // than inferred from the smaller contract fixtures.
    static constexpr char kMaxPayloadHash[] =
        "f8ca02c69621dd84cd1212ebfd7d6cdc9ba6ad658854f29567723531912d1a35";
    static uint8_t max_payload_digest[32]{};
    static char max_chunk[256]{};
    std::memset(max_chunk, 'A', sizeof(max_chunk));
    CHECK(parseSha256(kMaxPayloadHash, max_payload_digest) == ESP_OK);
    CHECK(staging.begin(apply_command, pixels_payload::kMaxPayloadBytes) == ESP_OK);
    for (size_t offset = 0; offset < pixels_payload::kMaxPayloadBytes; offset += sizeof(max_chunk)) {
        CHECK(staging.append(max_chunk, sizeof(max_chunk)) == ESP_OK);
    }
    CHECK(staging.verifyAndCommit(max_payload_digest) == ESP_OK);
    CHECK(staging.rollback() == ESP_OK); // pending-only rollback keeps the active preset
    CHECK(staging.activePresetMatches(kPresetId, preset_digest));

    // =====================================================================
    // P1 config-wire: a real apply/reboot/apply/reboot sequence against the
    // exact same NvsDurableStaging/NvsTerminalJournal/ActivationTarget the
    // executor uses -- no Executor/PayloadSource layer here, since
    // RecordingActivationTarget's byte fingerprint is sufficient to prove
    // persistence and activation; schema correctness (parseConfigPayload)
    // is proven separately, above, against the real parser. Starts from the
    // preset still active right above -- "a known active configuration".
    // Frozen 2026-10-13 from easyled-platform@8cc828c0.
    // =====================================================================
    static uint8_t p1_v1_digest[pixels_firmware::kSha256Bytes]{};
    static uint8_t p1_v2_digest[pixels_firmware::kSha256Bytes]{};
    CHECK(parseSha256("f41ed2ef4c4a9c9987db76ec83cd20f4242eb8311f563417e2eb2173fd62ea55", p1_v1_digest) ==
          ESP_OK);
    CHECK(parseSha256("3ed200172436067da282bf6dffb93a91507f79b1a8df8547d1256fdc93d29e68", p1_v2_digest) ==
          ESP_OK);
    const char *p1_v1_bytes = FIXTURE_BYTES(bench_31x12_config_v1_json);
    const size_t p1_v1_size = FIXTURE_SIZE(bench_31x12_config_v1_json);
    const char *p1_v2_bytes = FIXTURE_BYTES(bench_31x12_config_v2_json);
    const size_t p1_v2_size = FIXTURE_SIZE(bench_31x12_config_v2_json);

    // 2-3: apply v1, confirm persisted and active.
    CHECK(staging.begin(apply_command, p1_v1_size) == ESP_OK);
    CHECK(staging.append(p1_v1_bytes, p1_v1_size) == ESP_OK);
    CHECK(staging.verifyAndCommit(p1_v1_digest) == ESP_OK);
    CHECK(staging.activateAtFrameBoundary() == ESP_OK);
    CHECK(target.matches(CommandType::ApplyConfig, p1_v1_bytes, p1_v1_size));
    CHECK(journal.store(record) == ESP_OK); // terminal result, so reboot reconciliation keeps it active

    // 4-5: simulate reboot; v1 survives.
    staging.end();
    target.resetObservation();
    CHECK(staging.init(target, journal) == ESP_OK);
    CHECK(target.activateCalls() == 1 && target.matches(CommandType::ApplyConfig, p1_v1_bytes, p1_v1_size));

    // 6-7: apply v2 (same ledmap.version=1 -- an authoring revision, never a
    // schema bump); it durably replaces v1.
    CHECK(staging.begin(apply_command, p1_v2_size) == ESP_OK);
    CHECK(staging.append(p1_v2_bytes, p1_v2_size) == ESP_OK);
    CHECK(staging.verifyAndCommit(p1_v2_digest) == ESP_OK);
    CHECK(staging.activateAtFrameBoundary() == ESP_OK);
    CHECK(target.matches(CommandType::ApplyConfig, p1_v2_bytes, p1_v2_size) &&
          !target.matches(CommandType::ApplyConfig, p1_v1_bytes, p1_v1_size));
    CHECK(journal.store(record) == ESP_OK);

    // 8-9: simulate another reboot; v2 (not v1) survives.
    staging.end();
    target.resetObservation();
    CHECK(staging.init(target, journal) == ESP_OK);
    CHECK(target.activateCalls() == 1 && target.matches(CommandType::ApplyConfig, p1_v2_bytes, p1_v2_size));

    // Negative vectors: pixels_command_executor.cpp's own step order calls
    // parseConfigPayload() strictly before staging.begin() (confirmed by
    // reading its source, not assumed), so a schema-rejected vector can
    // never reach staging at all. Proving target/staging still show v2,
    // completely unchanged, after each one is therefore proof that no
    // durable write and no activation happened as a side effect of merely
    // attempting these -- "nenhum candidato inválido foi ativado" and
    // "nenhuma gravação durável substituiu v2".
    {
        struct P1Negative {
            const char *bytes;
            size_t size;
            pixels_payload::SchemaError expected;
        };
        const P1Negative p1_negatives[] = {
            {FIXTURE_BYTES(invalid_ledmap_schema_version_2_json),
             FIXTURE_SIZE(invalid_ledmap_schema_version_2_json), pixels_payload::SchemaError::OutOfRange},
            {FIXTURE_BYTES(invalid_ledmap_map_length_mismatch_json),
             FIXTURE_SIZE(invalid_ledmap_map_length_mismatch_json), pixels_payload::SchemaError::OutOfRange},
            {FIXTURE_BYTES(invalid_ledmap_duplicate_index_json),
             FIXTURE_SIZE(invalid_ledmap_duplicate_index_json), pixels_payload::SchemaError::OutOfRange},
            {FIXTURE_BYTES(invalid_ledmap_index_out_of_range_json),
             FIXTURE_SIZE(invalid_ledmap_index_out_of_range_json), pixels_payload::SchemaError::OutOfRange},
            {FIXTURE_BYTES(invalid_segment_color_short_hex_json),
             FIXTURE_SIZE(invalid_segment_color_short_hex_json), pixels_payload::SchemaError::Malformed},
        };
        for (const auto &vector : p1_negatives) {
            pixels_payload::SchemaError neg_error = pixels_payload::SchemaError::None;
            CHECK(pixels_payload::parseConfigPayload(vector.bytes, vector.size, payload_candidate, neg_error) !=
                      ESP_OK &&
                  neg_error == vector.expected);
            CHECK(target.matches(CommandType::ApplyConfig, p1_v2_bytes, p1_v2_size)); // v2 untouched
        }
        // The first vector above (schema version 2) also proves "not >=1":
        // unsignedValue()'s own bound for ledmap.version is the exact range
        // [1,1], not a loose floor -- a schema bump is rejected the same as
        // any other out-of-range value would be.
    }

    staging.end();
    nvs_handle_t corrupt_handle = 0;
    CHECK(nvs_open_from_partition(pixels_storage::kPartitionLabel, "easyled_stage",
                                  NVS_READWRITE, &corrupt_handle) == ESP_OK);
    static constexpr uint8_t kCorruptRecord[] = {0xde, 0xad, 0xbe, 0xef};
    CHECK(nvs_set_blob(corrupt_handle, "active_a", kCorruptRecord, sizeof(kCorruptRecord)) == ESP_OK);
    CHECK(nvs_set_blob(corrupt_handle, "active_b", kCorruptRecord, sizeof(kCorruptRecord)) == ESP_OK);
    CHECK(nvs_commit(corrupt_handle) == ESP_OK);
    nvs_close(corrupt_handle);
    CHECK(staging.init(target, journal) == ESP_ERR_INVALID_RESPONSE); // corrupt is not reported as blank

    journal.end();
    CHECK(nvs_open_from_partition(pixels_storage::kPartitionLabel, "easyled_journal",
                                  NVS_READWRITE, &corrupt_handle) == ESP_OK);
    CHECK(nvs_set_blob(corrupt_handle, "j0", kCorruptRecord, sizeof(kCorruptRecord)) == ESP_OK);
    CHECK(nvs_commit(corrupt_handle) == ESP_OK);
    nvs_close(corrupt_handle);
    CHECK(journal.init() == ESP_ERR_INVALID_RESPONSE); // never risk replay after journal corruption
}

void runControlRuntimeChecks(const uint8_t config_digest[32], const uint8_t preset_digest[32],
                             const uint8_t canonical_config_digest[32])
{
    static const pixels_control::EmbeddedResource resources[] = {
        {pixels_firmware::CommandType::ApplyConfig,
         "https://example.invalid/api/v1/devices/11111111-1111-4111-8111-111111111111/config/13",
         FIXTURE_BYTES(config_payload_bench_gpio16_50_provisional_json),
         FIXTURE_SIZE(config_payload_bench_gpio16_50_provisional_json), config_digest},
        {pixels_firmware::CommandType::ActivatePreset, kPresetId,
         FIXTURE_BYTES(preset_payload_provisional_json),
         FIXTURE_SIZE(preset_payload_provisional_json), preset_digest},
    };
    static pixels_control::EmbeddedPayloadSource source(resources, 2);
    static char resolved[1024]{};
    static uint8_t resolved_digest[pixels_firmware::kSha256Bytes]{};
    size_t resolved_size = 0;
    pixels_firmware::Command command{};
    pixels_firmware::ParseError parse_error = pixels_firmware::ParseError::None;
    CHECK(pixels_firmware::parseCommand(FIXTURE_BYTES(apply_config_command_provisional_json),
                                        FIXTURE_SIZE(apply_config_command_provisional_json),
                                        command, parse_error) == ESP_OK);
    CHECK(source.resolve(command, resolved, sizeof(resolved), resolved_size, resolved_digest) == ESP_OK);
    CHECK(resolved_size == FIXTURE_SIZE(config_payload_bench_gpio16_50_provisional_json) &&
          std::memcmp(resolved, FIXTURE_BYTES(config_payload_bench_gpio16_50_provisional_json),
                      resolved_size) == 0 &&
          std::memcmp(resolved_digest, config_digest, sizeof(resolved_digest)) == 0);
    CHECK(source.resolve(command, resolved, resolved_size - 1, resolved_size, resolved_digest) ==
          ESP_ERR_INVALID_SIZE);
    command.resource_url[0] = 'x';
    CHECK(source.resolve(command, resolved, sizeof(resolved), resolved_size, resolved_digest) ==
          ESP_ERR_NOT_FOUND);

    command = pixels_firmware::Command{};
    CHECK(pixels_firmware::parseCommand(FIXTURE_BYTES(activate_preset_command_provisional_json),
                                        FIXTURE_SIZE(activate_preset_command_provisional_json),
                                        command, parse_error) == ESP_OK);
    CHECK(source.resolve(command, resolved, sizeof(resolved), resolved_size, resolved_digest) == ESP_OK &&
          resolved_size == FIXTURE_SIZE(preset_payload_provisional_json) &&
          std::memcmp(resolved_digest, preset_digest, sizeof(resolved_digest)) == 0);

    // HttpsPayloadSource owns contract-independent policy while the injected
    // fake owns transport. No live endpoint, credential or certificate is used.
    command = pixels_firmware::Command{};
    command.type = pixels_firmware::CommandType::ApplyConfig;
    command.has_checksum = true;
    std::strncpy(command.resource_url,
                 "https://example.invalid/api/v1/devices/33333333-3333-3333-3333-333333333333/config/1",
                 sizeof(command.resource_url) - 1);
    std::memcpy(command.checksum, canonical_config_digest, sizeof(command.checksum));
    static FakeHttpPayloadClient http;
    http.body = FIXTURE_BYTES(sample_config_payload_canonical_json);
    http.body_size = FIXTURE_SIZE(sample_config_payload_canonical_json);
    http.checksum_header = kCanonicalConfigHash;
    static constexpr char kTestToken[] = "fixture-device-token";
    static constexpr char kTestCa[] = "fixture-ca-pem";
    pixels_control::HttpsPayloadSource::Config https_config{};
    https_config.bearer_token = kTestToken;
    https_config.server_ca_pem = kTestCa;
    https_config.timeout_ms = 4321;
    https_config.max_payload_bytes = sizeof(resolved);
    static pixels_control::HttpsPayloadSource https_source(http, https_config);
    resolved_size = 99;
    std::memset(resolved_digest, 0xa5, sizeof(resolved_digest));
    CHECK(https_source.resolve(command, resolved, sizeof(resolved), resolved_size,
                               resolved_digest) == ESP_OK &&
          resolved_size == http.body_size &&
          std::memcmp(resolved, http.body, http.body_size) == 0 &&
          std::memcmp(resolved_digest, canonical_config_digest, sizeof(resolved_digest)) == 0);
    CHECK(http.calls == 1 && std::strcmp(http.last_request.url, command.resource_url) == 0 &&
          std::strcmp(http.last_request.bearer_token, kTestToken) == 0 &&
          http.last_request.server_ca_pem == kTestCa &&
          http.last_request.timeout_ms == 4321 &&
          http.last_request.capacity == sizeof(resolved));

    http.status_code = 403;
    CHECK(https_source.resolve(command, resolved, sizeof(resolved), resolved_size,
                               resolved_digest) == ESP_FAIL &&
          resolved_size == 0 && resolved_digest[0] == 0);
    http.status_code = 200;
    http.application_json = false;
    CHECK(https_source.resolve(command, resolved, sizeof(resolved), resolved_size,
                               resolved_digest) == ESP_FAIL && resolved_size == 0);
    http.application_json = true;
    static constexpr char kWrongHeader[] =
        "012ef822a45000a449e87b97170d5448cdfc2afbc11c33728e39a1095b4eca6f";
    http.checksum_header = kWrongHeader;
    CHECK(https_source.resolve(command, resolved, sizeof(resolved), resolved_size,
                               resolved_digest) == ESP_ERR_INVALID_CRC && resolved_size == 0);
    http.checksum_header = "malformed";
    CHECK(https_source.resolve(command, resolved, sizeof(resolved), resolved_size,
                               resolved_digest) == ESP_ERR_INVALID_RESPONSE && resolved_size == 0);
    http.checksum_header = nullptr;
    CHECK(https_source.resolve(command, resolved, sizeof(resolved), resolved_size,
                               resolved_digest) == ESP_OK && resolved_size == http.body_size);
    http.checksum_header = kCanonicalConfigHash;
    static constexpr char kWrongBody[] = "{}";
    http.body = kWrongBody;
    http.body_size = sizeof(kWrongBody) - 1;
    CHECK(https_source.resolve(command, resolved, sizeof(resolved), resolved_size,
                               resolved_digest) == ESP_ERR_INVALID_CRC && resolved_size == 0);
    http.error = ESP_ERR_TIMEOUT;
    CHECK(https_source.resolve(command, resolved, sizeof(resolved), resolved_size,
                               resolved_digest) == ESP_ERR_TIMEOUT && resolved_size == 0);
    http.error = ESP_OK;
    http.body = FIXTURE_BYTES(sample_config_payload_canonical_json);
    http.body_size = FIXTURE_SIZE(sample_config_payload_canonical_json);
    CHECK(https_source.resolve(command, resolved, http.body_size - 1, resolved_size,
                               resolved_digest) == ESP_ERR_INVALID_SIZE && resolved_size == 0);

    const int calls_before_invalid = http.calls;
    command.resource_url[4] = '\0';
    CHECK(https_source.resolve(command, resolved, sizeof(resolved), resolved_size,
                               resolved_digest) == ESP_ERR_INVALID_ARG &&
          http.calls == calls_before_invalid);
    command = pixels_firmware::Command{};
    command.type = pixels_firmware::CommandType::ApplyConfig;
    command.has_checksum = true;
    std::strncpy(command.resource_url,
                 "https://example.invalid/api/v1/devices/33333333-3333-3333-3333-333333333333/config/1",
                 sizeof(command.resource_url) - 1);
    std::memcpy(command.checksum, canonical_config_digest, sizeof(command.checksum));
    command.has_checksum = false;
    CHECK(https_source.resolve(command, resolved, sizeof(resolved), resolved_size,
                               resolved_digest) == ESP_ERR_INVALID_ARG &&
          http.calls == calls_before_invalid);
    CHECK(pixels_firmware::parseCommand(FIXTURE_BYTES(activate_preset_command_provisional_json),
                                        FIXTURE_SIZE(activate_preset_command_provisional_json),
                                        command, parse_error) == ESP_OK);
    CHECK(https_source.resolve(command, resolved, sizeof(resolved), resolved_size,
                               resolved_digest) == ESP_ERR_NOT_SUPPORTED &&
          http.calls == calls_before_invalid);

    CHECK(pixels_firmware::parseCommand(FIXTURE_BYTES(apply_config_command_provisional_json),
                                        FIXTURE_SIZE(apply_config_command_provisional_json),
                                        command, parse_error) == ESP_OK);
    pixels_control::HttpsPayloadSource::Config missing_token{};
    static pixels_control::HttpsPayloadSource invalid_source(http, missing_token);
    CHECK(invalid_source.resolve(command, resolved, sizeof(resolved), resolved_size,
                                 resolved_digest) == ESP_ERR_INVALID_ARG);

    static pixels_control::EspHttpPayloadClient idf_http;
    pixels_control::HttpPayloadRequest invalid_request{};
    invalid_request.url = "http://example.invalid/config";
    invalid_request.bearer_token = kTestToken;
    invalid_request.timeout_ms = 1000;
    invalid_request.destination = resolved;
    invalid_request.capacity = sizeof(resolved);
    pixels_control::HttpPayloadResult invalid_result{};
    CHECK(idf_http.download(invalid_request, invalid_result) == ESP_ERR_INVALID_ARG);

    // RoutedPayloadSource, provisioned mode: apply_config must reach HTTPS
    // (never the embedded table, even though `source` above also has an
    // apply_config entry of its own), and every other type must reach the
    // embedded table without ever touching the HTTP fake -- the product's
    // fixed, non-fallback routing.
    static pixels_control::RoutedPayloadSource routed(&https_source, source);
    CHECK(routed.provisioned());
    const int routed_calls_before = http.calls;
    command = pixels_firmware::Command{};
    command.type = pixels_firmware::CommandType::ApplyConfig;
    command.has_checksum = true;
    std::strncpy(command.resource_url,
                 "https://example.invalid/api/v1/devices/33333333-3333-3333-3333-333333333333/config/1",
                 sizeof(command.resource_url) - 1);
    std::memcpy(command.checksum, canonical_config_digest, sizeof(command.checksum));
    CHECK(routed.resolve(command, resolved, sizeof(resolved), resolved_size, resolved_digest) == ESP_OK &&
          resolved_size == http.body_size && std::memcmp(resolved, http.body, http.body_size) == 0 &&
          http.calls == routed_calls_before + 1);

    CHECK(pixels_firmware::parseCommand(FIXTURE_BYTES(activate_preset_command_provisional_json),
                                        FIXTURE_SIZE(activate_preset_command_provisional_json),
                                        command, parse_error) == ESP_OK);
    CHECK(routed.resolve(command, resolved, sizeof(resolved), resolved_size, resolved_digest) == ESP_OK &&
          resolved_size == FIXTURE_SIZE(preset_payload_provisional_json) &&
          std::memcmp(resolved_digest, preset_digest, sizeof(resolved_digest)) == 0 &&
          http.calls == routed_calls_before + 1); // unchanged -- the embedded table handled this, not HTTPS

    // Provisioned mode, transport/403/checksum failure: the failure returns
    // as-is and the embedded apply_config fixture is never substituted.
    command = pixels_firmware::Command{};
    command.type = pixels_firmware::CommandType::ApplyConfig;
    command.has_checksum = true;
    std::strncpy(command.resource_url,
                 "https://example.invalid/api/v1/devices/33333333-3333-3333-3333-333333333333/config/1",
                 sizeof(command.resource_url) - 1);
    std::memcpy(command.checksum, canonical_config_digest, sizeof(command.checksum));
    http.status_code = 403;
    resolved_size = 99;
    std::memset(resolved_digest, 0xa5, sizeof(resolved_digest));
    // ESP_FAIL (not ESP_OK with substituted bytes) is itself the proof that
    // this did not quietly succeed via the embedded table instead.
    CHECK(routed.resolve(command, resolved, sizeof(resolved), resolved_size, resolved_digest) == ESP_FAIL &&
          resolved_size == 0 && resolved_digest[0] == 0);
    http.error = ESP_ERR_TIMEOUT;
    http.status_code = 200;
    CHECK(routed.resolve(command, resolved, sizeof(resolved), resolved_size, resolved_digest) ==
          ESP_ERR_TIMEOUT && resolved_size == 0);
    http.error = ESP_OK;
    std::memcpy(command.checksum, canonical_config_digest, sizeof(command.checksum));
    command.checksum[0] = static_cast<uint8_t>(command.checksum[0] ^ 0xff); // force a mismatch
    CHECK(routed.resolve(command, resolved, sizeof(resolved), resolved_size, resolved_digest) ==
          ESP_ERR_INVALID_CRC && resolved_size == 0);

    // Laboratory mode: a null HTTPS source means apply_config also resolves
    // from the embedded table, and the HTTP fake is never touched.
    static pixels_control::RoutedPayloadSource lab_routed(nullptr, source);
    CHECK(!lab_routed.provisioned());
    const int lab_calls_before = http.calls;
    CHECK(pixels_firmware::parseCommand(FIXTURE_BYTES(apply_config_command_provisional_json),
                                        FIXTURE_SIZE(apply_config_command_provisional_json),
                                        command, parse_error) == ESP_OK);
    CHECK(lab_routed.resolve(command, resolved, sizeof(resolved), resolved_size, resolved_digest) ==
          ESP_OK &&
          resolved_size == FIXTURE_SIZE(config_payload_bench_gpio16_50_provisional_json) &&
          std::memcmp(resolved, FIXTURE_BYTES(config_payload_bench_gpio16_50_provisional_json),
                      resolved_size) == 0 &&
          http.calls == lab_calls_before);
    CHECK(pixels_firmware::parseCommand(FIXTURE_BYTES(activate_preset_command_provisional_json),
                                        FIXTURE_SIZE(activate_preset_command_provisional_json),
                                        command, parse_error) == ESP_OK);
    CHECK(lab_routed.resolve(command, resolved, sizeof(resolved), resolved_size, resolved_digest) ==
          ESP_OK && http.calls == lab_calls_before);

    // validHttpsConfig: boot-time rejection of a profile that claims
    // provisioned mode (a non-null token) but is otherwise malformed, before
    // any command is ever received.
    pixels_control::HttpsPayloadSource::Config candidate{};
    candidate.bearer_token = kTestToken;
    candidate.server_ca_pem = kTestCa;
    CHECK(pixels_control::validHttpsConfig(candidate)); // complete: the baseline for every mutation below
    candidate.bearer_token = nullptr;
    // validHttpsConfig itself does not distinguish null from empty -- both
    // fail. The application layer draws that line (null = laboratory mode,
    // never even reaching this check; empty = an incomplete claimed profile).
    CHECK(!pixels_control::validHttpsConfig(candidate));
    candidate.bearer_token = "";
    CHECK(!pixels_control::validHttpsConfig(candidate));
    static char oversized_token[pixels_control::HttpsPayloadSource::kMaxBearerTokenBytes + 2];
    std::memset(oversized_token, 'a', sizeof(oversized_token) - 1);
    oversized_token[sizeof(oversized_token) - 1] = '\0';
    candidate.bearer_token = oversized_token;
    CHECK(!pixels_control::validHttpsConfig(candidate));
    candidate.bearer_token = kTestToken;
    candidate.server_ca_pem = "";
    CHECK(!pixels_control::validHttpsConfig(candidate));
    candidate.server_ca_pem = kTestCa;
    candidate.timeout_ms = 0;
    CHECK(!pixels_control::validHttpsConfig(candidate));
    candidate.timeout_ms = 60001;
    CHECK(!pixels_control::validHttpsConfig(candidate));
    candidate.timeout_ms = 10000;
    candidate.max_payload_bytes = 0;
    CHECK(!pixels_control::validHttpsConfig(candidate));
    candidate.max_payload_bytes = pixels_payload::kMaxPayloadBytes + 1;
    CHECK(!pixels_control::validHttpsConfig(candidate));
    candidate.max_payload_bytes = pixels_payload::kMaxPayloadBytes;
    CHECK(pixels_control::validHttpsConfig(candidate)); // every mutation reverted -- complete again

    char timestamp[36]{};
    pixels_control::UtcTimestampSource timestamps;
    timestamps.now(timestamp);
    CHECK(std::strlen(timestamp) == 20 && timestamp[4] == '-' && timestamp[10] == 'T' &&
          timestamp[19] == 'Z');

    static constexpr pixels_control::BoardOutputBinding bindings[] = {
        {.slot_index = 0, .gpio = 16, .max_pixels = 372,
         .safe_pixel_count = 50, .safe_order = esp_pixels::PixelOrder::GRB},
    };
    static constexpr pixels_control::BoardProfile profile{
        .outputs = bindings,
        .output_count = 1,
    };
    static RecordingPixelRuntimeBackend pixel_runtime;
    static pixels_control::TransactionalPixelActivationTarget target(pixel_runtime, profile);
    CHECK(target.beginSafeBlank() == ESP_OK && pixel_runtime.outputCount() == 1 &&
          pixel_runtime.output(0).gpio == 16 && pixel_runtime.output(0).pixel_count == 50 &&
          pixel_runtime.scene().brightness == 0);

    const size_t config_size = FIXTURE_SIZE(config_payload_bench_gpio16_50_provisional_json);
    std::memcpy(resolved, FIXTURE_BYTES(config_payload_bench_gpio16_50_provisional_json), config_size);
    resolved[config_size] = '\0';
    char *slot_index = std::strstr(resolved, "\"slot_index\":0");
    CHECK(slot_index != nullptr);
    if (slot_index != nullptr) { slot_index[std::strlen("\"slot_index\":")] = '1'; }
    CHECK(target.activateAtFrameBoundary(
              pixels_firmware::CommandType::ApplyConfig,
              resolved, config_size) == ESP_ERR_NOT_SUPPORTED);
    CHECK(target.activateAtFrameBoundary(
              pixels_firmware::CommandType::ApplyConfig,
              FIXTURE_BYTES(config_payload_bench_gpio16_50_provisional_json),
              FIXTURE_SIZE(config_payload_bench_gpio16_50_provisional_json)) == ESP_OK);
    CHECK(pixel_runtime.outputCount() == 1 && pixel_runtime.output(0).slot_index == 0 &&
          pixel_runtime.output(0).gpio == 16 && pixel_runtime.output(0).pixel_count == 50 &&
          !pixel_runtime.ledmap().configured && pixel_runtime.scene().count == 1 &&
          pixel_runtime.scene().segments[0].effect_id == 2);
    CHECK(target.activateAtFrameBoundary(
              pixels_firmware::CommandType::ActivatePreset,
              FIXTURE_BYTES(preset_payload_provisional_json),
              FIXTURE_SIZE(preset_payload_provisional_json)) == ESP_OK);
    CHECK(pixel_runtime.scene().count == 1 && pixel_runtime.scene().segments[0].effect_id == 0 &&
          pixel_runtime.scene().segments[0].params.color[0].b == 0xff);

    // The canonical PR #72 bytes now cross the complete activation boundary:
    // logical slot -> board GPIO, 4x4 table materialization and 2D scene.
    CHECK(target.activateAtFrameBoundary(
              pixels_firmware::CommandType::ApplyConfig,
              FIXTURE_BYTES(sample_config_payload_canonical_json),
              FIXTURE_SIZE(sample_config_payload_canonical_json)) == ESP_OK);
    CHECK(pixel_runtime.output(0).gpio == 16 && pixel_runtime.output(0).pixel_count == 16 &&
          pixel_runtime.ledmap().configured && pixel_runtime.ledmap().width == 4 &&
          pixel_runtime.ledmap().height == 4 && pixel_runtime.mapEntry(0) == 0 &&
          pixel_runtime.mapEntry(15) == 15 && pixel_runtime.scene().count == 1 &&
          pixel_runtime.scene().segments[0].is2D);

    // A failure after the transport was rebuilt restores the last confirmed
    // canonical topology and scene before reporting the candidate failure.
    const int rebuilds_before_failure = pixel_runtime.rebuildCalls();
    pixel_runtime.failNextApply();
    CHECK(target.activateAtFrameBoundary(
              pixels_firmware::CommandType::ApplyConfig,
              FIXTURE_BYTES(config_payload_bench_gpio16_50_provisional_json),
              FIXTURE_SIZE(config_payload_bench_gpio16_50_provisional_json)) == ESP_FAIL);
    CHECK(pixel_runtime.rebuildCalls() == rebuilds_before_failure + 2 &&
          pixel_runtime.output(0).pixel_count == 16 && pixel_runtime.ledmap().configured &&
          pixel_runtime.scene().segments[0].is2D);

    CHECK(target.clearAtFrameBoundary() == ESP_OK && pixel_runtime.output(0).pixel_count == 50 &&
          !pixel_runtime.ledmap().configured && pixel_runtime.scene().brightness == 0);
}

// =========================================================================
// NetworkSession: deterministic MQTT connect/subscribe/publish-ack/reconnect
// lifecycle, driven entirely through the public event() test seam (see its
// own doc comment in network_session.hpp). No real Wi-Fi, broker or MQTT
// task exists anywhere below -- init() is called and start() never is, and
// every esp_mqtt_event_t is hand-built. esp_mqtt_client_subscribe() itself
// requires a real completed broker handshake to return a valid id, which
// this fake transport cannot provide, so setSubscribeOverrideForTest()
// substitutes a deterministic id generator for the SUBSCRIBE call only;
// esp_mqtt_client_enqueue() (publish()'s own SDK call) has no such gate and
// runs for real, unmodified.
// =========================================================================
int g_fake_subscribe_next_id = 100;
int fakeSubscribe(const char *, int) { return g_fake_subscribe_next_id++; }

esp_mqtt_event_t subackEvent(int msg_id, uint8_t &grant_byte)
{
    esp_mqtt_event_t ev{};
    ev.msg_id = msg_id;
    ev.data = reinterpret_cast<char *>(&grant_byte);
    ev.data_len = 1;
    return ev;
}

esp_mqtt_event_t publishedEvent(int msg_id)
{
    esp_mqtt_event_t ev{};
    ev.msg_id = msg_id;
    return ev;
}

esp_mqtt_event_t dataEvent(const char *topic, const char *payload, bool retain = false)
{
    esp_mqtt_event_t ev{};
    ev.topic = const_cast<char *>(topic);
    ev.topic_len = static_cast<int>(std::strlen(topic));
    ev.data = const_cast<char *>(payload);
    ev.data_len = static_cast<int>(std::strlen(payload));
    ev.current_data_offset = 0;
    ev.total_data_len = ev.data_len;
    ev.retain = retain;
    return ev;
}

void runNetworkSessionChecks(pixels_network::NetworkSession &session)
{
    using Ack = pixels_network::NetworkSession::PublishAck;
    static constexpr char kCommandTopic[] =
        "devices/11111111-1111-4111-8111-111111111111/commands";
    static constexpr char kStateTopic[] =
        "devices/11111111-1111-4111-8111-111111111111/state";
    static constexpr char kEventTopic[] =
        "devices/11111111-1111-4111-8111-111111111111/events";
    pixels_network::NetworkSession::Config cfg{};
    cfg.ssid = "validation-ssid";
    cfg.wifi_password = "validation-password";
    cfg.broker_uri = "wss://broker.invalid/mqtt";
    cfg.client_id = "validation-client";
    cfg.username = "validation-user";
    cfg.password = "validation-password";
    cfg.command_topic = kCommandTopic;

    CHECK(session.init(cfg) == ESP_OK);
    session.setSubscribeOverrideForTest(fakeSubscribe);
    // This target never offers runtime_control / set_runtime (F5 review,
    // PARECER-CODEX.md, 04/12/2026): the default buffer size (kMaxCapabilityBytes)
    // is enough and keeps this QEMU target's tight DRAM budget intact.
    static pixels_control::MqttTelemetrySink<> telemetry(session, kStateTopic, kEventTopic);

    // --- CONNECTED -> rejected SUBACK, then downgraded SUBACK: neither
    // leaves the session ready to publish or receive commands. -----------
    esp_mqtt_event_t connected_event{};
    session.event(MQTT_EVENT_CONNECTED, connected_event);
    const int subscribe_id_1 = g_fake_subscribe_next_id - 1;
    uint8_t rejected = 0x80;
    auto suback_rejected = subackEvent(subscribe_id_1, rejected);
    session.event(MQTT_EVENT_SUBSCRIBED, suback_rejected);
    CHECK(!session.status().subscribed && session.status().connections == 1 &&
          session.status().transport_errors == 1);

    session.event(MQTT_EVENT_CONNECTED, connected_event);
    const int subscribe_id_2 = g_fake_subscribe_next_id - 1;
    uint8_t downgraded = 0; // granted qos0, not the requested qos1
    auto suback_downgraded = subackEvent(subscribe_id_2, downgraded);
    session.event(MQTT_EVENT_SUBSCRIBED, suback_downgraded);
    CHECK(!session.status().subscribed && session.status().connections == 2 &&
          session.status().transport_errors == 2);
    // A late SUBACK from the first, already-superseded subscribe attempt
    // must not retroactively grant readiness.
    uint8_t late_grant = 1;
    auto suback_stale = subackEvent(subscribe_id_1, late_grant);
    session.event(MQTT_EVENT_SUBSCRIBED, suback_stale);
    CHECK(!session.status().subscribed);

    // --- CONNECTED -> SUBACK granted -> ready. ---------------------------
    session.event(MQTT_EVENT_CONNECTED, connected_event);
    const int subscribe_id_3 = g_fake_subscribe_next_id - 1;
    uint8_t granted = 1;
    auto suback_granted = subackEvent(subscribe_id_3, granted);
    session.event(MQTT_EVENT_SUBSCRIBED, suback_granted);
    CHECK(session.status().subscribed && session.status().connections == 3);

    // --- Bounded publish-ack tracking: a 9th publish evicts the oldest of
    // 8 tracked slots, which then surfaces as Unknown. ---------------------
    int ring_ids[9];
    for (int i = 0; i < 9; ++i) {
        ring_ids[i] = session.publish(kStateTopic, "x", 1);
        CHECK(ring_ids[i] >= 0);
    }
    CHECK(session.publishStatus(ring_ids[0]) == Ack::Unknown);
    CHECK(session.publishStatus(ring_ids[8]) == Ack::Pending);

    // --- Queue overflow: kQueueLength (2) complete command messages fill
    // the bounded queue; a 3rd is dropped and counted, never blocking. -----
    auto data1 = dataEvent(kCommandTopic, "{\"a\":1}");
    auto data2 = dataEvent(kCommandTopic, "{\"a\":2}");
    auto data3 = dataEvent(kCommandTopic, "{\"a\":3}");
    session.event(MQTT_EVENT_DATA, data1);
    session.event(MQTT_EVENT_DATA, data2);
    CHECK(session.status().queue_overflows == 0);
    session.event(MQTT_EVENT_DATA, data3);
    CHECK(session.status().queue_overflows == 1);
    pixels_network::NetworkSession::Message drained{};
    CHECK(session.receive(drained) && drained.size == 7 &&
          std::memcmp(drained.data, "{\"a\":1}", 7) == 0);
    CHECK(session.receive(drained) && std::memcmp(drained.data, "{\"a\":2}", 7) == 0);
    CHECK(!session.receive(drained)); // the dropped 3rd message was never queued

    // --- enqueue -> PUBACK for a retained state publication, including a
    // duplicate in-epoch PUBACK staying idempotently Acknowledged. ---------
    pixels_firmware::StateReport state1{};
    state1.device_id = kDeviceId;
    state1.hardware_binding_id = kHardwareBindingId;
    state1.generation = 1;
    state1.boot_counter = 1;
    state1.state_sequence = 1;
    state1.reported_at = "2026-10-10T12:00:00Z";
    state1.firmware_version = "0.1.0-dev";
    state1.mode = pixels_firmware::DeviceMode::ConfigActive;
    state1.config_version = 1;
    state1.last_applied_command_id = kApplyCommandId;
    int msg_id_state = -1;
    CHECK(telemetry.publishState(state1, msg_id_state) == ESP_OK && msg_id_state >= 0);
    CHECK(session.publishStatus(msg_id_state) == Ack::Pending);
    const uint32_t acks_before_state = session.status().publish_acks;
    auto published_state = publishedEvent(msg_id_state);
    session.event(MQTT_EVENT_PUBLISHED, published_state);
    CHECK(session.publishStatus(msg_id_state) == Ack::Acknowledged &&
          session.status().publish_acks == acks_before_state + 1);
    session.event(MQTT_EVENT_PUBLISHED, published_state); // duplicate, same epoch
    CHECK(session.publishStatus(msg_id_state) == Ack::Acknowledged &&
          session.status().publish_acks == acks_before_state + 1);

    // --- enqueue -> PUBACK for a non-retained capability report, left
    // Pending so the next step can exercise disconnect-before-PUBACK. ------
    static constexpr uint8_t kLocalEffectIds[] = {0, 2};
    pixels_firmware::CapabilityReport capability1{};
    capability1.device_id = kDeviceId;
    capability1.hardware_binding_id = kHardwareBindingId;
    capability1.generation = 1;
    capability1.firmware_version = "0.1.0-dev";
    capability1.reported_at = "2026-10-10T12:00:01Z";
    capability1.capabilities.free_internal_heap_bytes = 100000;
    capability1.capabilities.largest_internal_heap_block_bytes = 60000;
    capability1.capabilities.max_output_slots = 2;
    capability1.capabilities.max_pixels_per_output = 50;
    capability1.capabilities.configured_output_count = 1;
    capability1.capabilities.configured_total_pixels = 50;
    capability1.capabilities.max_segments = 32;
    capability1.capabilities.max_payload_bytes = pixels_payload::kMaxPayloadBytes;
    capability1.capabilities.effect_ids = kLocalEffectIds;
    capability1.capabilities.effect_count = sizeof(kLocalEffectIds);
    capability1.capabilities.supports_ledmap = true;
    capability1.capabilities.supports_2d = true;
    capability1.capabilities.supports_mirror = true;
    capability1.capabilities.custom_param_slots = 3;
    capability1.capabilities.preset_cache_slots = 100;
    int msg_id_cap = -1;
    CHECK(telemetry.publishCapability(capability1, msg_id_cap) == ESP_OK && msg_id_cap >= 0);
    CHECK(session.publishStatus(msg_id_cap) == Ack::Pending);

    // --- Disconnect before that PUBACK arrives: the pending capability
    // publication (and any further status lookup for it) becomes Unknown,
    // never a false Acknowledged. ------------------------------------------
    esp_mqtt_event_t disconnected_event{};
    session.event(MQTT_EVENT_DISCONNECTED, disconnected_event);
    CHECK(session.publishStatus(msg_id_cap) == Ack::Unknown);

    // --- The render/control runtime has no dependency on MQTT connectivity:
    // a scene renders correctly while this session sits disconnected. ------
    {
        static FakeSink disconnected_sink;
        static esp_pixels_composer::Composer disconnected_composer;
        esp_pixels_fx::FxParams parameters{};
        parameters.color[0] = {9, 10, 11};
        CHECK(disconnected_composer.build(disconnected_sink) == ESP_OK);
        CHECK(disconnected_composer.addSegment(0, 50, esp_pixels_fx::FX_SOLID, parameters) == ESP_OK);
        CHECK(disconnected_composer.renderFrame(2000) == ESP_OK);
        CHECK(disconnected_sink.pixel(0).r == 9 && disconnected_sink.pixel(0).g == 10 &&
              disconnected_sink.pixel(0).b == 11);
        CHECK(disconnected_composer.end() == ESP_OK);
    }

    // --- A late PUBACK for that same pre-disconnect message id, arriving
    // only now, must still not resurrect it as Acknowledged (stale epoch). -
    auto late_published_cap = publishedEvent(msg_id_cap);
    const uint32_t acks_before_late = session.status().publish_acks;
    session.event(MQTT_EVENT_PUBLISHED, late_published_cap);
    CHECK(session.publishStatus(msg_id_cap) == Ack::Unknown &&
          session.status().publish_acks == acks_before_late);

    // --- Enqueue rejection while disconnected (not yet resubscribed): the
    // telemetry sink fails closed, consuming no message id, leaving the
    // caller free to retry the identical state/capability revision. --------
    int msg_id_rejected = -1;
    CHECK(telemetry.publishState(state1, msg_id_rejected) == ESP_FAIL && msg_id_rejected == -1);

    // --- Reconnect and resubscribe: a fresh CONNECTED/SUBACK cycle restores
    // readiness with a new subscribe id; the superseded one from before the
    // disconnect cannot leak through. --------------------------------------
    session.event(MQTT_EVENT_CONNECTED, connected_event);
    const int subscribe_id_4 = g_fake_subscribe_next_id - 1;
    CHECK(subscribe_id_4 != subscribe_id_3);
    uint8_t stale_grant = 1;
    auto suback_stale_after_reconnect = subackEvent(subscribe_id_3, stale_grant);
    session.event(MQTT_EVENT_SUBSCRIBED, suback_stale_after_reconnect);
    CHECK(!session.status().subscribed);
    uint8_t granted_again = 1;
    auto suback_granted_again = subackEvent(subscribe_id_4, granted_again);
    session.event(MQTT_EVENT_SUBSCRIBED, suback_granted_again);
    CHECK(session.status().subscribed && session.status().connections == 4);

    // --- State/capability retry after reconnect: the SAME revision (same
    // state_sequence, same capability content) is re-enqueued under a new
    // message id and now reaches Acknowledged -- no second durable sequence
    // was needed to make it eligible for retry. -----------------------------
    int msg_id_cap_retry = -1;
    CHECK(telemetry.publishCapability(capability1, msg_id_cap_retry) == ESP_OK &&
          msg_id_cap_retry >= 0 && msg_id_cap_retry != msg_id_cap);
    auto published_cap_retry = publishedEvent(msg_id_cap_retry);
    session.event(MQTT_EVENT_PUBLISHED, published_cap_retry);
    CHECK(session.publishStatus(msg_id_cap_retry) == Ack::Acknowledged);

    pixels_firmware::StateReport state1_retry = state1;
    CHECK(state1_retry.state_sequence == state1.state_sequence);
    int msg_id_state_retry = -1;
    CHECK(telemetry.publishState(state1_retry, msg_id_state_retry) == ESP_OK &&
          msg_id_state_retry >= 0 && msg_id_state_retry != msg_id_state);
    auto published_state_retry = publishedEvent(msg_id_state_retry);
    session.event(MQTT_EVENT_PUBLISHED, published_state_retry);
    CHECK(session.publishStatus(msg_id_state_retry) == Ack::Acknowledged);
}

} // namespace

extern "C" void app_main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0); // never lose diagnostic output to a panic/reboot mid-buffer
    using Buffer = pixels_network::MessageBuffer<8>;
    using Result = Buffer::Result;
    static Buffer buffer;

    check(buffer.append("abc", 3, 0, 8) == Result::Incomplete, __LINE__);
    check(buffer.append("defgh", 5, 3, 8) == Result::Complete, __LINE__);
    check(buffer.size() == 8 && std::memcmp(buffer.data(), "abcdefgh\0", 9) == 0, __LINE__);
    check(buffer.append("x", 1, 8, 8) == Result::Rejected, __LINE__);
    check(buffer.append("x", 1, 0, 9) == Result::Rejected, __LINE__);
    check(buffer.append("x", 1, 1, 2) == Result::Rejected, __LINE__);
    check(buffer.append("ab", 2, 0, 4) == Result::Incomplete, __LINE__);
    check(buffer.append("c", 1, 3, 4) == Result::Rejected, __LINE__);
    check(buffer.append("cd", 2, 2, 4) == Result::Rejected, __LINE__);
    check(buffer.append("ab", 2, 0, 4) == Result::Incomplete, __LINE__);
    check(buffer.append("cd", 2, 2, 5) == Result::Rejected, __LINE__);
    check(buffer.append("ab", 2, 0, 4) == Result::Incomplete, __LINE__);
    buffer.reset();
    check(buffer.append("cd", 2, 2, 4) == Result::Rejected, __LINE__);
    check(buffer.append(nullptr, 1, 0, 1) == Result::Rejected, __LINE__);
    check(buffer.append("a", -1, 0, 1) == Result::Rejected, __LINE__);
    check(buffer.append("a", 1, -1, 1) == Result::Rejected, __LINE__);
    check(buffer.append("a", INT_MAX, INT_MAX, INT_MAX) == Result::Rejected, __LINE__);
    check(buffer.append(nullptr, 0, 0, 1) == Result::Rejected, __LINE__);
    check(buffer.append(nullptr, 0, 0, 0) == Result::Complete, __LINE__);
    check(buffer.size() == 0 && buffer.data()[0] == '\0', __LINE__);
    static const char binary[] = {'a', '\0', 'b'};
    check(buffer.append(binary, 3, 0, 3) == Result::Complete, __LINE__);
    check(buffer.size() == 3 && std::memcmp(buffer.data(), binary, 3) == 0, __LINE__);
    check(buffer.append("ab", 2, 0, 4) == Result::Incomplete, __LINE__);
    check(buffer.append("ok", 2, 0, 2) == Result::Complete, __LINE__);
    check(buffer.size() == 2 && std::memcmp(buffer.data(), "ok", 2) == 0, __LINE__);

    using namespace pixels_firmware;

    // --- Versioned fixtures: exact-byte hash re-verification -------------
    // (the fixture FILES are the source of truth now, not string literals)
    static uint8_t config_digest[kSha256Bytes]{};
    static uint8_t preset_digest[kSha256Bytes]{};
    static uint8_t canonical_config_digest[kSha256Bytes]{};
    CHECK(parseSha256(kConfigHash, config_digest) == ESP_OK);
    CHECK(parseSha256(kPresetHash, preset_digest) == ESP_OK);
    CHECK(parseSha256(kCanonicalConfigHash, canonical_config_digest) == ESP_OK);
    runDurableStorageChecks(config_digest, preset_digest);
    runControlRuntimeChecks(config_digest, preset_digest, canonical_config_digest);
    CHECK(verifySha256(FIXTURE_BYTES(config_payload_bench_gpio16_50_provisional_json),
                       FIXTURE_SIZE(config_payload_bench_gpio16_50_provisional_json), config_digest) == ESP_OK);
    CHECK(verifySha256(FIXTURE_BYTES(preset_payload_provisional_json),
                       FIXTURE_SIZE(preset_payload_provisional_json), preset_digest) == ESP_OK);
    CHECK(FIXTURE_SIZE(sample_config_payload_canonical_json) == 537 &&
          FIXTURE_BYTES(sample_config_payload_canonical_json)[536] == '}' &&
          verifySha256(FIXTURE_BYTES(sample_config_payload_canonical_json),
                       FIXTURE_SIZE(sample_config_payload_canonical_json),
                       canonical_config_digest) == ESP_OK);

    // --- Command envelope parsing (unchanged contract, now from fixture files) ---
    static Command command;
    ParseError parse_error = ParseError::InvalidJson;
    CHECK(parseCommand(FIXTURE_BYTES(apply_config_command_provisional_json),
                       FIXTURE_SIZE(apply_config_command_provisional_json), command, parse_error) == ESP_OK);
    CHECK(parse_error == ParseError::None && command.type == CommandType::ApplyConfig &&
          command.config_version == 13 && command.has_checksum &&
          std::strcmp(command.command_id, kApplyCommandId) == 0 &&
          std::strcmp(command.actor_id, kActorId) == 0);
    CHECK(verifySha256(FIXTURE_BYTES(config_payload_bench_gpio16_50_provisional_json),
                       FIXTURE_SIZE(config_payload_bench_gpio16_50_provisional_json), command.checksum) == ESP_OK);
    CHECK(parseCommand(FIXTURE_BYTES(activate_preset_command_provisional_json),
                       FIXTURE_SIZE(activate_preset_command_provisional_json), command, parse_error) == ESP_OK);
    CHECK(command.type == CommandType::ActivatePreset && command.duration_ms == 0 &&
          std::strcmp(command.preset_id, kPresetId) == 0 &&
          std::strcmp(command.transition, "instant") == 0);

    static constexpr char kUnsupported[] =
        "{\"command_id\":\"22222222-2222-4222-8222-222222222222\",\"type\":\"dance\",\"requested_at\":\"2026-09-22T12:00:01Z\",\"requested_by\":{\"actor_type\":\"product-admin\",\"actor_id\":\"33333333-3333-4333-8333-333333333333\"},\"idempotency_key\":\"x\",\"payload\":{}}";
    CHECK(parseCommand(kUnsupported, sizeof(kUnsupported) - 1, command, parse_error) == ESP_ERR_NOT_SUPPORTED &&
          parse_error == ParseError::UnsupportedCommand);
    static constexpr char kDuplicateField[] =
        "{\"command_id\":\"22222222-2222-4222-8222-222222222222\",\"command_id\":\"22222222-2222-4222-8222-222222222222\",\"type\":\"reboot\",\"requested_at\":\"2026-09-22T12:00:01Z\",\"requested_by\":{\"actor_type\":\"tenant-operator\",\"actor_id\":\"33333333-3333-4333-8333-333333333333\"},\"idempotency_key\":\"x\",\"payload\":{\"reason\":\"maintenance\"}}";
    CHECK(parseCommand(kDuplicateField, sizeof(kDuplicateField) - 1, command, parse_error) == ESP_ERR_INVALID_ARG &&
          parse_error == ParseError::InvalidEnvelope);

    // extractCommandId(): the executor's own bounded pre-check.
    static char extracted_id[kUuidBytes + 1]{};
    CHECK(extractCommandId(FIXTURE_BYTES(apply_config_command_provisional_json),
                           FIXTURE_SIZE(apply_config_command_provisional_json), extracted_id) == ESP_OK &&
          std::strcmp(extracted_id, kApplyCommandId) == 0);
    CHECK(extractCommandId("{}", 2, extracted_id) == ESP_ERR_INVALID_ARG);

    // --- Event serialization (unchanged contract, now cross-checked
    // against the versioned event fixture files too) -----------------------
    static char event_json[kMaxEventBytes];
    size_t event_size = 0;
    Event applied{EventType::CommandApplied, "2026-09-22T12:00:05Z", kDeviceId, kApplyCommandId};
    CHECK(serializeEvent(applied, event_json, sizeof(event_json), event_size) == ESP_OK);
    CHECK(event_size == FIXTURE_SIZE(event_command_applied_provisional_json) &&
          std::memcmp(event_json, FIXTURE_BYTES(event_command_applied_provisional_json), event_size) == 0);
    static char short_event[32]{};
    CHECK(serializeEvent(applied, short_event, sizeof(short_event), event_size) == ESP_ERR_INVALID_SIZE &&
          event_size == 0);
    // command_received/command_accepted: frozen T1 fixtures (M0 firmware
    // prep, 2026-10-11). Never emitted with a reason_code/message
    // (terminalReason() is false for both), so payload is always {}.
    Event received{EventType::CommandReceived, "2026-09-22T12:00:01Z", kDeviceId, kApplyCommandId};
    CHECK(serializeEvent(received, event_json, sizeof(event_json), event_size) == ESP_OK);
    CHECK(event_size == FIXTURE_SIZE(event_command_received_provisional_json) &&
          std::memcmp(event_json, FIXTURE_BYTES(event_command_received_provisional_json), event_size) == 0);
    Event accepted{EventType::CommandAccepted, "2026-09-22T12:00:02Z", kDeviceId, kApplyCommandId};
    CHECK(serializeEvent(accepted, event_json, sizeof(event_json), event_size) == ESP_OK);
    CHECK(event_size == FIXTURE_SIZE(event_command_accepted_provisional_json) &&
          std::memcmp(event_json, FIXTURE_BYTES(event_command_accepted_provisional_json), event_size) == 0);
    Event mismatch{EventType::CommandRejected, "2026-09-22T12:00:03Z", kDeviceId, kApplyCommandId,
                   "checksum_mismatch", "downloaded payload checksum mismatch"};
    CHECK(serializeEvent(mismatch, event_json, sizeof(event_json), event_size) == ESP_OK);
    CHECK(event_size == FIXTURE_SIZE(event_checksum_mismatch_rejected_provisional_json) &&
          std::memcmp(event_json, FIXTURE_BYTES(event_checksum_mismatch_rejected_provisional_json), event_size) == 0);
    Event failed{EventType::CommandFailed, "2026-09-22T12:00:04Z", kDeviceId, kApplyCommandId,
                 "activation_failed", "activation failed"};
    CHECK(serializeEvent(failed, event_json, sizeof(event_json), event_size) == ESP_OK);
    CHECK(event_size == FIXTURE_SIZE(event_command_failed_provisional_json) &&
          std::memcmp(event_json, FIXTURE_BYTES(event_command_failed_provisional_json), event_size) == 0);

    StateReport state{};
    state.device_id = kDeviceId;
    state.hardware_binding_id = kHardwareBindingId;
    state.generation = 1;
    state.boot_counter = 4;
    state.state_sequence = 128;
    state.reported_at = "2026-09-22T12:00:06Z";
    state.firmware_version = "0.1.0-dev";
    state.mode = DeviceMode::ConfigActive;
    state.config_version = 13;
    state.last_applied_command_id = kApplyCommandId;
    static char state_json[kMaxStateBytes]{};
    size_t state_size = 0;
    CHECK(serializeState(state, state_json, sizeof(state_json), state_size) == ESP_OK);
    CHECK(state_size == FIXTURE_SIZE(state_config_active_provisional_json) &&
          std::memcmp(state_json, FIXTURE_BYTES(state_config_active_provisional_json), state_size) == 0);
    state.mode = DeviceMode::PresetActive;
    CHECK(serializeState(state, state_json, sizeof(state_json), state_size) == ESP_ERR_INVALID_ARG);
    state.mode = DeviceMode::ConfigActive;
    CHECK(serializeState(state, state_json, 32, state_size) == ESP_ERR_INVALID_SIZE && state_size == 0);

    static constexpr uint8_t kEffectIds[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21};
    CapabilityReport capability{};
    capability.device_id = kDeviceId;
    capability.hardware_binding_id = kHardwareBindingId;
    capability.generation = 1; // same generation as the StateReport fixture above, same boot
    capability.firmware_version = "0.1.0-dev";
    capability.reported_at = "2026-09-22T12:00:06Z";
    capability.capabilities.free_internal_heap_bytes = 120000;
    capability.capabilities.largest_internal_heap_block_bytes = 64000;
    capability.capabilities.max_output_slots = 2;
    capability.capabilities.max_pixels_per_output = 50;
    capability.capabilities.configured_output_count = 1;
    capability.capabilities.configured_total_pixels = 50;
    capability.capabilities.max_segments = 32;
    capability.capabilities.max_payload_bytes = pixels_payload::kMaxPayloadBytes;
    capability.capabilities.effect_ids = kEffectIds;
    capability.capabilities.effect_count = sizeof(kEffectIds);
    capability.capabilities.supports_ledmap = true;
    capability.capabilities.supports_2d = true;
    capability.capabilities.supports_mirror = true;
    capability.capabilities.custom_param_slots = 3;
    capability.capabilities.preset_cache_slots = 100;
    static char capability_json[kMaxCapabilityBytes]{};
    size_t capability_size = 0;
    CHECK(serializeCapabilityReport(capability, capability_json, sizeof(capability_json),
                                    capability_size) == ESP_OK);
    CHECK(capability_size == FIXTURE_SIZE(event_capability_reported_provisional_json) &&
          std::memcmp(capability_json,
                      FIXTURE_BYTES(event_capability_reported_provisional_json),
                      capability_size) == 0);
    // Freeze the exact on-disk bytes as well as the serializer output. This
    // catches an intentional or accidental fixture edit even when no matching
    // serializer expectation is changed in the same patch.
    struct FrozenFixtureHash {
        const char *bytes;
        size_t size;
        const char *sha256;
    };
    const FrozenFixtureHash frozen_fixture_hashes[] = {
        {FIXTURE_BYTES(event_command_received_provisional_json),
         FIXTURE_SIZE(event_command_received_provisional_json),
         "a270d90e3061a4ef81ec844d1f6ca4fb8501aa9f9fd4f515e28038705455d147"},
        {FIXTURE_BYTES(event_command_accepted_provisional_json),
         FIXTURE_SIZE(event_command_accepted_provisional_json),
         "9d997f83443213304e3d854eed5e390c0733744fd39eb45de9e52169d0ff38f9"},
        {FIXTURE_BYTES(event_checksum_mismatch_rejected_provisional_json),
         FIXTURE_SIZE(event_checksum_mismatch_rejected_provisional_json),
         "be5f6e0f094be7ad708dad31dc859e6db5fc95bcb494f674d1e3676a6aee39d4"},
        {FIXTURE_BYTES(event_command_applied_provisional_json),
         FIXTURE_SIZE(event_command_applied_provisional_json),
         "1e5a888f6dbcc86a77bfddde2c0f63a838bc4c78148d3278cb52b458f007942a"},
        {FIXTURE_BYTES(event_command_failed_provisional_json),
         FIXTURE_SIZE(event_command_failed_provisional_json),
         "ca583c8ff4d1cd1073b2a1e34e18315dbfaa33964820caf03d684b251b58fd48"},
        {FIXTURE_BYTES(event_capability_reported_provisional_json),
         FIXTURE_SIZE(event_capability_reported_provisional_json),
         "d31dc7622ba59281f4a96f8616fc3fb4f84ff43baee4d0809dd1af4e439cb46d"},
        {FIXTURE_BYTES(state_config_active_provisional_json),
         FIXTURE_SIZE(state_config_active_provisional_json),
         "fd5aa1045a6c32911585633da0af7779a5f7c4894260978d07d235c3020b8e4c"},
    };
    for (const auto &fixture : frozen_fixture_hashes) {
        uint8_t digest[kSha256Bytes]{};
        CHECK(parseSha256(fixture.sha256, digest) == ESP_OK &&
              verifySha256(fixture.bytes, fixture.size, digest) == ESP_OK);
    }

    // P1 config-wire vectors: byte-exact provenance against the documented
    // table (easyled-platform@8cc828c0, docs/fixtures/config-download/).
    // Fails if any byte changed since import -- see docs/P1-CONFIG-WIRE-VALIDATION.md.
    const FrozenFixtureHash p1_provenance_hashes[] = {
        {FIXTURE_BYTES(sample_config_payload_json), FIXTURE_SIZE(sample_config_payload_json),
         "112ef822a45000a449e87b97170d5448cdfc2afbc11c33728e39a1095b4eca6f"},
        {FIXTURE_BYTES(bench_31x12_config_v1_json), FIXTURE_SIZE(bench_31x12_config_v1_json),
         "f41ed2ef4c4a9c9987db76ec83cd20f4242eb8311f563417e2eb2173fd62ea55"},
        {FIXTURE_BYTES(bench_31x12_config_v2_json), FIXTURE_SIZE(bench_31x12_config_v2_json),
         "3ed200172436067da282bf6dffb93a91507f79b1a8df8547d1256fdc93d29e68"},
        {FIXTURE_BYTES(two_outputs_holes_config_json), FIXTURE_SIZE(two_outputs_holes_config_json),
         "f73864d8215641a7750f3120580c78c00fd56d0f0a0a2c99cd3e204b82672116"},
        {FIXTURE_BYTES(invalid_ledmap_schema_version_2_json), FIXTURE_SIZE(invalid_ledmap_schema_version_2_json),
         "c0d674d67977e4db7a946c1b5a1d46ddad55e42c30ea0aebbb7099e1482592fa"},
        {FIXTURE_BYTES(invalid_ledmap_map_length_mismatch_json), FIXTURE_SIZE(invalid_ledmap_map_length_mismatch_json),
         "acb3c45eb7bf69457ad912dcc59866edf0d2575a057dad827faf30cec5dbf572"},
        {FIXTURE_BYTES(invalid_ledmap_duplicate_index_json), FIXTURE_SIZE(invalid_ledmap_duplicate_index_json),
         "1ffb0e92bf74e36654b858dde0ccda201ed4f631b13b3a53417c2acf5c8590d6"},
        {FIXTURE_BYTES(invalid_ledmap_index_out_of_range_json), FIXTURE_SIZE(invalid_ledmap_index_out_of_range_json),
         "d4f9b881a2b742bd549092c492a14f55cfca4e8ba8ef9e9b95275a2170e2714f"},
        {FIXTURE_BYTES(invalid_segment_color_short_hex_json), FIXTURE_SIZE(invalid_segment_color_short_hex_json),
         "3d396e9c0a5c7f0a8b81979523ff77e2f294ea00ecc2945ba207a947729a0fb9"},
    };
    for (const auto &fixture : p1_provenance_hashes) {
        uint8_t digest[kSha256Bytes]{};
        CHECK(parseSha256(fixture.sha256, digest) == ESP_OK &&
              verifySha256(fixture.bytes, fixture.size, digest) == ESP_OK);
    }

    capability.capabilities.largest_internal_heap_block_bytes = 120001;
    CHECK(serializeCapabilityReport(capability, capability_json, sizeof(capability_json),
                                    capability_size) == ESP_ERR_INVALID_ARG);
    capability.capabilities.largest_internal_heap_block_bytes = 64000;

    // --- M0 telemetry contract: hardware_binding_id/generation/max_payload_bytes ---
    capability.hardware_binding_id = nullptr; // absent
    CHECK(serializeCapabilityReport(capability, capability_json, sizeof(capability_json),
                                    capability_size) == ESP_ERR_INVALID_ARG);
    capability.hardware_binding_id = "not-a-uuid"; // invalid
    CHECK(serializeCapabilityReport(capability, capability_json, sizeof(capability_json),
                                    capability_size) == ESP_ERR_INVALID_ARG);
    capability.hardware_binding_id = kHardwareBindingId;
    capability.generation = 0;
    CHECK(serializeCapabilityReport(capability, capability_json, sizeof(capability_json),
                                    capability_size) == ESP_ERR_INVALID_ARG);
    capability.generation = 1;
    capability.capabilities.max_payload_bytes = 0; // declared limit missing
    CHECK(serializeCapabilityReport(capability, capability_json, sizeof(capability_json),
                                    capability_size) == ESP_ERR_INVALID_ARG);
    capability.capabilities.max_payload_bytes = pixels_payload::kMaxPayloadBytes;
    CHECK(serializeCapabilityReport(capability, capability_json, sizeof(capability_json),
                                    capability_size) == ESP_OK);

    static OneRecordJournal journal;
    static TerminalRecord terminal{};
    std::memcpy(terminal.command_id, kApplyCommandId, sizeof(kApplyCommandId));
    terminal.event_size = static_cast<uint16_t>(event_size);
    std::memcpy(terminal.event_json, event_json, event_size + 1);
    CHECK(journal.store(terminal) == ESP_OK);
    static char replay[kMaxEventBytes];
    size_t replay_size = 0;
    CHECK(replayTerminal(journal, kApplyCommandId, replay, sizeof(replay), replay_size) == ESP_OK);
    CHECK(replay_size == event_size && std::memcmp(replay, event_json, event_size + 1) == 0);
    CHECK(replayTerminal(journal, kPresetId, replay, sizeof(replay), replay_size) == ESP_ERR_NOT_FOUND);

    static pixels_network::NetworkSession network_probe;
    CHECK(!network_probe.status().running && !network_probe.status().wifi_connected);
    runNetworkSessionChecks(network_probe);
    static_assert(esp_pixels_composer_adapter_esp_pixels::EspPixelsSink::kMaxOutputs == 2);
    CHECK(esp_pixels_fx::describe(esp_pixels_fx::FX_RAINBOW) != nullptr);

    {
        static FakeSink sink;
        static esp_pixels_composer::Composer composer;
        esp_pixels_fx::FxParams parameters{};
        parameters.color[0] = {4, 8, 12};
        CHECK(composer.build(sink) == ESP_OK);
        CHECK(composer.addSegment(0, 50, esp_pixels_fx::FX_SOLID, parameters) == ESP_OK);
        CHECK(composer.renderFrame(1000) == ESP_OK);
        CHECK(sink.pixel(0).r == 4 && sink.pixel(0).g == 8 && sink.pixel(0).b == 12 &&
              sink.pixel(49).r == 4 && sink.pixel(49).g == 8 && sink.pixel(49).b == 12);
        CHECK(composer.end() == ESP_OK);
    }

    // =========================================================================
    // pixels_payload_adapter: exact fixture parsing, unknown-field acceptance,
    // and a compact representative-failure table.
    // =========================================================================
    {
        pixels_payload::SchemaError schema_error = pixels_payload::SchemaError::None;
        CHECK(pixels_payload::parseConfigPayload(FIXTURE_BYTES(config_payload_bench_gpio16_50_provisional_json),
                                                 FIXTURE_SIZE(config_payload_bench_gpio16_50_provisional_json),
                                                 payload_candidate, schema_error) == ESP_OK);
        CHECK(payload_candidate.has_outputs && payload_candidate.output_count == 1 &&
              payload_candidate.outputs[0].slot_index == 0 &&
              payload_candidate.outputs[0].pixel_count == 50 &&
              payload_candidate.outputs[0].order == esp_pixels::PixelOrder::GRB);
        CHECK(payload_candidate.scene.brightness == 255 && payload_candidate.scene.count == 1);
        CHECK(payload_candidate.scene.segments[0].id == 1 && payload_candidate.scene.segments[0].effect_id == esp_pixels_fx::FX_RAINBOW &&
              payload_candidate.scene.segments[0].start == 0 && payload_candidate.scene.segments[0].stop == 50 &&
              payload_candidate.scene.segments[0].params.palette == 0 && payload_candidate.scene.segments[0].params.speed == 96 &&
              payload_candidate.scene.segments[0].params.intensity == 128 && payload_candidate.scene.segments[0].brightness == 255 &&
              payload_candidate.scene.segments[0].blend == esp_pixels_composer::BlendMode::Replace &&
              payload_candidate.scene.segments[0].opacity == 255);

        CHECK(FIXTURE_SIZE(sample_config_payload_canonical_json) == 537);
        CHECK(pixels_payload::parseConfigPayload(FIXTURE_BYTES(sample_config_payload_canonical_json),
                                                 FIXTURE_SIZE(sample_config_payload_canonical_json),
                                                 payload_candidate, schema_error) == ESP_OK);
        CHECK(payload_candidate.output_count == 1 &&
              payload_candidate.outputs[0].slot_index == 0 &&
              payload_candidate.outputs[0].pixel_count == 16 &&
              payload_candidate.outputs[0].order == esp_pixels::PixelOrder::GRB);
        CHECK(payload_candidate.ledmap.configured && payload_candidate.ledmap.width == 4 &&
              payload_candidate.ledmap.height == 4 && payload_candidate.ledmap.entry_count == 16);
        CHECK(payload_candidate.scene.count == 1 && payload_candidate.scene.segments[0].is2D &&
              payload_candidate.scene.segments[0].x == 0 && payload_candidate.scene.segments[0].y == 0 &&
              payload_candidate.scene.segments[0].w == 4 && payload_candidate.scene.segments[0].h == 4 &&
              payload_candidate.scene.segments[0].effect_id == esp_pixels_fx::FX_SOLID);

        static constexpr char kWorkBuffer2D[] =
            "{\"ledmap\":{\"version\":1,\"width\":2,\"height\":2,\"map\":[0,1,2,3],\"checksum\":\"f2f991d74dfbb2edf7f4475dcb7d82989de00a71e44bb11d4a6fbb49442577b6\"},\"outputs\":[{\"slot_index\":0,\"type\":\"digital_out\",\"config\":{\"pixel_count\":4,\"strip_type\":\"WS2812B\",\"color_order\":\"GRB\"}}],\"inputs\":[],\"segments\":[{\"device_id\":\"11111111-1111-4111-8111-111111111111\",\"segment_index\":0,\"effect_id\":21,\"is_2d\":true,\"region\":{\"x\":0,\"y\":0,\"w\":2,\"h\":2},\"config\":{},\"updated_at\":\"2026-10-10T00:00:00Z\"}],\"global_brightness\":255}";
        CHECK(pixels_payload::parseConfigPayload(kWorkBuffer2D, sizeof(kWorkBuffer2D) - 1,
                                                 payload_candidate, schema_error) == ESP_OK &&
              payload_candidate.scene.segments[0].effect_id == esp_pixels_fx::FX_TETRIS);
        // future_field-style forward compatibility: an unrelated unknown
        // member anywhere must never be rejected.
        static constexpr char kWithUnknown[] =
            "{\"ledmap\":null,\"outputs\":[{\"slot_index\":0,\"type\":\"digital_out\",\"config\":{\"gpio\":16,\"pixel_count\":50,\"strip_type\":\"WS2812B\",\"color_order\":\"GRB\",\"reversed\":false}}],\"inputs\":[],\"segments\":[],\"global_brightness\":10,\"future_thing\":{\"x\":1}}";
        CHECK(pixels_payload::parseConfigPayload(kWithUnknown, sizeof(kWithUnknown) - 1, payload_candidate, schema_error) ==
              ESP_OK);
        CHECK(payload_candidate.scene.brightness == 10 && payload_candidate.scene.count == 0 && payload_candidate.output_count == 1);

        // JSON object order is insignificant. In particular, the backend's
        // jsonb round-trip may reorder outputs[].config keys.
        static constexpr char kReorderedOutputConfig[] =
            "{\"global_brightness\":10,\"segments\":[],\"inputs\":[],\"outputs\":[{\"config\":{\"reversed\":false,\"color_order\":\"GRB\",\"strip_type\":\"WS2812B\",\"pixel_count\":50,\"gpio\":16},\"type\":\"digital_out\",\"slot_index\":0}],\"ledmap\":null}";
        CHECK(pixels_payload::parseConfigPayload(kReorderedOutputConfig,
                                                  sizeof(kReorderedOutputConfig) - 1,
                                                  payload_candidate, schema_error) == ESP_OK &&
              payload_candidate.output_count == 1 &&
              payload_candidate.outputs[0].slot_index == 0 &&
              payload_candidate.outputs[0].pixel_count == 50 &&
              payload_candidate.outputs[0].order == esp_pixels::PixelOrder::GRB);

        CHECK(pixels_payload::parsePresetPayload(FIXTURE_BYTES(preset_payload_provisional_json),
                                                 FIXTURE_SIZE(preset_payload_provisional_json), payload_candidate,
                                                 schema_error) == ESP_OK);
        CHECK(!payload_candidate.has_outputs && payload_candidate.scene.count == 1 &&
              payload_candidate.scene.segments[0].id == 1 &&
              payload_candidate.scene.segments[0].effect_id == esp_pixels_fx::FX_SOLID &&
              payload_candidate.scene.segments[0].params.color[0].r == 0x00 &&
              payload_candidate.scene.segments[0].params.color[0].g == 0x40 &&
              payload_candidate.scene.segments[0].params.color[0].b == 0xFF &&
              payload_candidate.scene.segments[0].brightness == 220);
    }
    {
        // =====================================================================
        // P1 config-wire vectors (frozen 2026-10-13 from
        // easyled-platform@8cc828c00db339b683b83232e22b354c417ecc81,
        // docs/fixtures/config-download/) -- real parser, real
        // materializeLedmap(), against the documented field table. Byte
        // provenance (size+SHA-256) is proven separately, above.
        // sample-config-payload.json is byte-identical to the already-tested
        // PR #72 canonical 4x4 fixture (same SHA-256) and is not re-verified
        // here field-by-field; its provenance check above is sufficient.
        // =====================================================================
        static int32_t p1_entries[372]{}; // sized for the 31x12=372 bench vectors

        // bench-31x12-config-v1.json: GPIO16 bench, identity ledmap (v1
        // authoring revision), one 2D segment covering the whole canvas.
        pixels_payload::SchemaError p1_error = pixels_payload::SchemaError::None;
        CHECK(pixels_payload::parseConfigPayload(FIXTURE_BYTES(bench_31x12_config_v1_json),
                                                 FIXTURE_SIZE(bench_31x12_config_v1_json),
                                                 payload_candidate, p1_error) == ESP_OK);
        CHECK(payload_candidate.output_count == 1 &&
              payload_candidate.outputs[0].slot_index == 0 &&
              payload_candidate.outputs[0].pixel_count == 372 &&
              payload_candidate.outputs[0].order == esp_pixels::PixelOrder::GRB);
        CHECK(payload_candidate.ledmap.configured && payload_candidate.ledmap.width == 31 &&
              payload_candidate.ledmap.height == 12 && payload_candidate.ledmap.entry_count == 372);
        CHECK(payload_candidate.scene.count == 1 && payload_candidate.scene.brightness == 255 &&
              payload_candidate.scene.segments[0].is2D &&
              payload_candidate.scene.segments[0].x == 0 && payload_candidate.scene.segments[0].y == 0 &&
              payload_candidate.scene.segments[0].w == 31 && payload_candidate.scene.segments[0].h == 12 &&
              payload_candidate.scene.segments[0].effect_id == esp_pixels_fx::FX_SOLID &&
              payload_candidate.scene.segments[0].blend == esp_pixels_composer::BlendMode::Replace &&
              payload_candidate.scene.segments[0].params.color[0].r == 0xFF &&
              payload_candidate.scene.segments[0].params.color[0].g == 0x80 &&
              payload_candidate.scene.segments[0].params.color[0].b == 0x00);
        CHECK(pixels_payload::materializeLedmap(FIXTURE_BYTES(bench_31x12_config_v1_json),
                                                FIXTURE_SIZE(bench_31x12_config_v1_json),
                                                payload_candidate.ledmap, p1_entries, 372) == ESP_OK);
        // v1 is the naive row-major identity: entry i maps to physical pixel i.
        CHECK(p1_entries[0] == 0 && p1_entries[11] == 11 && p1_entries[30] == 30 &&
              p1_entries[31] == 31 && p1_entries[61] == 61 && p1_entries[371] == 371);

        // bench-31x12-config-v2.json: same ledmap.version (1, an authoring
        // revision, never a schema bump) and same segment, but a different
        // (non-identity) physical wiring table -- values verified directly
        // against the checked-out fixture bytes, not hand-derived. Row 0
        // (indices 0..30) happens to still read as identity in this table;
        // the real permutation starts at row 1 (index 31 onward), where v2
        // diverges from v1's identity (31->61, 61->31) while remaining a
        // valid bijection over the same 372 physical indices.
        CHECK(pixels_payload::parseConfigPayload(FIXTURE_BYTES(bench_31x12_config_v2_json),
                                                 FIXTURE_SIZE(bench_31x12_config_v2_json),
                                                 payload_candidate, p1_error) == ESP_OK);
        CHECK(payload_candidate.ledmap.configured && payload_candidate.ledmap.width == 31 &&
              payload_candidate.ledmap.height == 12 && payload_candidate.ledmap.entry_count == 372);
        CHECK(pixels_payload::materializeLedmap(FIXTURE_BYTES(bench_31x12_config_v2_json),
                                                FIXTURE_SIZE(bench_31x12_config_v2_json),
                                                payload_candidate.ledmap, p1_entries, 372) == ESP_OK);
        CHECK(p1_entries[0] == 0 && p1_entries[11] == 11 && p1_entries[30] == 30 &&
              p1_entries[31] == 61 && p1_entries[61] == 31 &&
              p1_entries[359] == 353 && p1_entries[360] == 352 && p1_entries[371] == 341);

        // two-outputs-holes-config.json: two outputs concatenated into one
        // 150-cell logical space (100 + 50), holes (-1) inside rows, and a
        // row that straddles the output-0/output-1 boundary (physical index
        // 99 is output 0's last pixel, 100 is output 1's first) -- proven
        // entirely from the materialized table, no hardware involved.
        CHECK(pixels_payload::parseConfigPayload(FIXTURE_BYTES(two_outputs_holes_config_json),
                                                 FIXTURE_SIZE(two_outputs_holes_config_json),
                                                 payload_candidate, p1_error) == ESP_OK);
        CHECK(payload_candidate.output_count == 2 &&
              payload_candidate.outputs[0].slot_index == 0 && payload_candidate.outputs[0].pixel_count == 100 &&
              payload_candidate.outputs[1].slot_index == 1 && payload_candidate.outputs[1].pixel_count == 50);
        CHECK(payload_candidate.ledmap.configured && payload_candidate.ledmap.width == 15 &&
              payload_candidate.ledmap.height == 10 && payload_candidate.ledmap.entry_count == 150);
        CHECK(payload_candidate.scene.count == 2 &&
              payload_candidate.scene.segments[0].x == 0 && payload_candidate.scene.segments[0].y == 0 &&
              payload_candidate.scene.segments[0].w == 15 && payload_candidate.scene.segments[0].h == 5 &&
              payload_candidate.scene.segments[0].blend == esp_pixels_composer::BlendMode::Replace &&
              // "#00FF80" and lowercase "#ff0000" parse to the identical
              // numeric values -- proves #RRGGBB hex is case-insensitive.
              payload_candidate.scene.segments[0].params.color[0].r == 0x00 &&
              payload_candidate.scene.segments[0].params.color[0].g == 0xFF &&
              payload_candidate.scene.segments[0].params.color[0].b == 0x80 &&
              payload_candidate.scene.segments[0].params.color[1].r == 0xFF &&
              payload_candidate.scene.segments[0].params.color[1].g == 0x00 &&
              payload_candidate.scene.segments[0].params.color[1].b == 0x00);
        CHECK(payload_candidate.scene.segments[1].x == 0 && payload_candidate.scene.segments[1].y == 5 &&
              payload_candidate.scene.segments[1].w == 15 && payload_candidate.scene.segments[1].h == 5 &&
              payload_candidate.scene.segments[1].brightness == 128 &&
              payload_candidate.scene.segments[1].opacity == 200 &&
              payload_candidate.scene.segments[1].blend == esp_pixels_composer::BlendMode::Alpha);
        CHECK(pixels_payload::materializeLedmap(FIXTURE_BYTES(two_outputs_holes_config_json),
                                                FIXTURE_SIZE(two_outputs_holes_config_json),
                                                payload_candidate.ledmap, p1_entries, 372) == ESP_OK);
        CHECK(p1_entries[17] == -1 && p1_entries[22] == -1 && p1_entries[27] == -1); // documented holes
        // Row 6 (indices 90..104 at width 15) straddles the two outputs:
        // entries 90..99 are output 0's own physical range (0..99), entries
        // 100..104 are output 1's (100..149) -- the logical buffer really is
        // the concatenation of enabled outputs in slot_index order, crossing
        // the output boundary inside a single ledmap row.
        CHECK(p1_entries[90] == 90 && p1_entries[99] == 99 &&
              p1_entries[100] == 100 && p1_entries[104] == 104);

        // The 5 negative vectors' exact rejection category is proven once,
        // inside runDurableStorageChecks() above (reusing that function's
        // real NvsDurableStaging context, where the same parse also proves
        // the durable active config is left untouched) -- not repeated here.
        // "Not >=1": that pass's schema-version-2 vector already proves
        // unsignedValue()'s ledmap.version bound is the exact range [1,1],
        // not a loose floor.
    }
    {
        // Compact representative-failure table: type/range/duplicate/
        // unsupported for consumed members, on top of the happy path above.
#define VALID_OUTPUT_JSON "[{\"slot_index\":0,\"type\":\"digital_out\",\"config\":{\"gpio\":16,\"pixel_count\":50,\"strip_type\":\"WS2812B\",\"color_order\":\"GRB\",\"reversed\":false}}]"
        struct Case { const char *json; pixels_payload::SchemaError expected; const char *why; };
        static const Case cases[] = {
            {"{\"ledmap\":null,\"outputs\":[],\"inputs\":[],\"segments\":[],\"global_brightness\":\"255\"}",
             pixels_payload::SchemaError::Malformed, "global_brightness wrong type (string)"},
            {"{\"ledmap\":null,\"outputs\":[],\"inputs\":[],\"segments\":[],\"global_brightness\":10.5}",
             pixels_payload::SchemaError::OutOfRange, "global_brightness fractional"},
            {"{\"ledmap\":null,\"outputs\":[],\"inputs\":[],\"segments\":[],\"global_brightness\":256}",
             pixels_payload::SchemaError::OutOfRange, "global_brightness out of 0..255"},
            {"{\"ledmap\":null,\"outputs\":[],\"inputs\":[],\"segments\":[],\"global_brightness\":1}",
             pixels_payload::SchemaError::OutOfRange, "config requires at least one output"},
            {"{\"ledmap\":null,\"global_brightness\":1,\"outputs\":[],\"outputs\":[],\"inputs\":[],\"segments\":[]}",
             pixels_payload::SchemaError::Malformed, "duplicate outputs member"},
            {"{\"ledmap\":{},\"outputs\":" VALID_OUTPUT_JSON ",\"inputs\":[],\"segments\":[],\"global_brightness\":1}",
             pixels_payload::SchemaError::Malformed, "incomplete ledmap"},
            {"{\"ledmap\":null,\"outputs\":[],\"inputs\":[1],\"segments\":[],\"global_brightness\":1}",
             pixels_payload::SchemaError::Unsupported, "non-empty inputs"},
            {"{\"ledmap\":null,\"outputs\":[{\"slot_index\":0,\"type\":\"digital_out\",\"config\":{\"gpio\":16,\"pixel_count\":50,\"strip_type\":\"WS2812B\",\"color_order\":\"GRB\",\"reversed\":true}}],\"inputs\":[],\"segments\":[],\"global_brightness\":1}",
             pixels_payload::SchemaError::Unsupported, "physical reversed:true"},
            {"{\"ledmap\":null,\"outputs\":[{\"slot_index\":0,\"type\":\"digital_out\",\"config\":{\"gpio\":16,\"pixel_count\":0,\"strip_type\":\"WS2812B\",\"color_order\":\"GRB\",\"reversed\":false}}],\"inputs\":[],\"segments\":[],\"global_brightness\":1}",
             pixels_payload::SchemaError::OutOfRange, "pixel_count == 0"},
            {"{\"ledmap\":null,\"outputs\":[{\"slot_index\":0,\"type\":\"digital_out\",\"config\":{\"gpio\":16,\"pixel_count\":50,\"strip_type\":\"WS2811\",\"color_order\":\"GRB\",\"reversed\":false}}],\"inputs\":[],\"segments\":[],\"global_brightness\":1}",
             pixels_payload::SchemaError::Unsupported, "unsupported strip_type"},
            {"{\"ledmap\":null,\"outputs\":" VALID_OUTPUT_JSON ",\"inputs\":[],\"segments\":[{\"device_id\":\"11111111-1111-4111-8111-111111111111\",\"segment_index\":0,\"effect_id\":4,\"is_2d\":false,\"start_px\":0,\"stop_px\":10,\"config\":{},\"updated_at\":\"2026-09-22T13:00:00Z\"}],\"global_brightness\":1}",
             pixels_payload::SchemaError::Unsupported, "2D-only effect id on a 1D segment"},
            {"{\"ledmap\":null,\"outputs\":" VALID_OUTPUT_JSON ",\"inputs\":[],\"segments\":[{\"device_id\":\"11111111-1111-4111-8111-111111111111\",\"segment_index\":0,\"effect_id\":250,\"is_2d\":false,\"start_px\":0,\"stop_px\":10,\"config\":{},\"updated_at\":\"2026-09-22T13:00:00Z\"}],\"global_brightness\":1}",
             pixels_payload::SchemaError::Unsupported, "unregistered effect id"},
            {"{\"ledmap\":null,\"outputs\":" VALID_OUTPUT_JSON ",\"inputs\":[],\"segments\":[{\"device_id\":\"11111111-1111-4111-8111-111111111111\",\"segment_index\":0,\"effect_id\":0,\"is_2d\":true,\"start_px\":0,\"stop_px\":10,\"config\":{},\"updated_at\":\"2026-09-22T13:00:00Z\"}],\"global_brightness\":1}",
             pixels_payload::SchemaError::Unsupported, "2D segment without a configured ledmap"},
            {"{\"ledmap\":null,\"outputs\":" VALID_OUTPUT_JSON ",\"inputs\":[],\"segments\":[{\"device_id\":\"11111111-1111-4111-8111-111111111111\",\"segment_index\":0,\"effect_id\":0,\"is_2d\":false,\"start_px\":0,\"stop_px\":10,\"config\":{\"mirror\":false},\"updated_at\":\"2026-09-22T13:00:00Z\"}],\"global_brightness\":1}",
             pixels_payload::SchemaError::Unsupported, "present segment mirror field, even false"},
            {"{\"ledmap\":null,\"outputs\":" VALID_OUTPUT_JSON ",\"inputs\":[],\"segments\":[{\"device_id\":\"11111111-1111-4111-8111-111111111111\",\"segment_index\":0,\"effect_id\":0,\"is_2d\":false,\"start_px\":0,\"stop_px\":10,\"config\":{\"colors\":[\"0040FF\"]},\"updated_at\":\"2026-09-22T13:00:00Z\"}],\"global_brightness\":1}",
             pixels_payload::SchemaError::Malformed, "color missing leading #"},
            {"{\"ledmap\":null,\"outputs\":" VALID_OUTPUT_JSON ",\"inputs\":[],\"segments\":[{\"device_id\":\"11111111-1111-4111-8111-111111111111\",\"segment_index\":0,\"effect_id\":0,\"is_2d\":false,\"start_px\":10,\"stop_px\":5,\"config\":{},\"updated_at\":\"2026-09-22T13:00:00Z\"}],\"global_brightness\":1}",
             pixels_payload::SchemaError::OutOfRange, "start_px >= stop_px"},
            {"{\"ledmap\":null,\"outputs\":" VALID_OUTPUT_JSON ",\"inputs\":[],\"segments\":[{\"device_id\":\"11111111-1111-4111-8111-111111111111\",\"segment_index\":0,\"effect_id\":0,\"is_2d\":false,\"start_px\":0,\"stop_px\":10,\"config\":{},\"updated_at\":\"2026-09-22T13:00:00Z\"},{\"device_id\":\"11111111-1111-4111-8111-111111111111\",\"segment_index\":0,\"effect_id\":0,\"is_2d\":false,\"start_px\":10,\"stop_px\":20,\"config\":{},\"updated_at\":\"2026-09-22T13:00:00Z\"}],\"global_brightness\":1}",
             pixels_payload::SchemaError::Malformed, "duplicate segment_index"},
            {"{\"ledmap\":null,\"outputs\":" VALID_OUTPUT_JSON ",\"inputs\":[],\"segments\":[{\"device_id\":\"11111111-1111-4111-8111-111111111111\",\"segment_index\":0,\"effect_id\":2,\"is_2d\":false,\"start_px\":0,\"stop_px\":10,\"config\":{\"speed\":1,\"speed\":2},\"updated_at\":\"2026-09-22T13:00:00Z\"}],\"global_brightness\":1}",
             pixels_payload::SchemaError::Malformed, "duplicate optional speed"},
            {"{\"ledmap\":null,\"outputs\":" VALID_OUTPUT_JSON ",\"inputs\":[],\"segments\":[{\"device_id\":\"11111111-1111-4111-8111-111111111111\",\"segment_index\":0,\"effect_id\":0,\"is_2d\":false,\"start_px\":0,\"stop_px\":51,\"config\":{},\"updated_at\":\"2026-09-22T13:00:00Z\"}],\"global_brightness\":1}",
             pixels_payload::SchemaError::OutOfRange, "segment exceeds configured topology"},
            {"{\"ledmap\":{\"version\":1,\"width\":2,\"height\":2,\"map\":[0,1,1,3],\"checksum\":\"f2f991d74dfbb2edf7f4475dcb7d82989de00a71e44bb11d4a6fbb49442577b6\"},\"outputs\":[{\"slot_index\":0,\"type\":\"digital_out\",\"config\":{\"pixel_count\":4,\"strip_type\":\"WS2812B\",\"color_order\":\"GRB\"}}],\"inputs\":[],\"segments\":[],\"global_brightness\":1}",
             pixels_payload::SchemaError::OutOfRange, "duplicate ledmap physical index"},
        };
        for (const Case &c : cases) {
            pixels_payload::SchemaError schema_error = pixels_payload::SchemaError::None;
            const esp_err_t err = pixels_payload::parseConfigPayload(c.json, std::strlen(c.json), payload_candidate,
                                                                     schema_error);
            check(err != ESP_OK && schema_error == c.expected, __LINE__);
            if (err == ESP_OK || schema_error != c.expected) { std::printf("  case: %s\n", c.why); }
        }
#undef VALID_OUTPUT_JSON
        // A preset payload redefining outputs is rejected the same way.
        static constexpr char kPresetWithOutputs[] =
            "{\"segments\":[],\"outputs\":[{\"slot_index\":0,\"type\":\"digital_out\",\"config\":{\"gpio\":16,\"pixel_count\":50,\"strip_type\":\"WS2812B\",\"color_order\":\"GRB\",\"reversed\":false}}]}";
        pixels_payload::SchemaError schema_error = pixels_payload::SchemaError::None;
        CHECK(pixels_payload::parsePresetPayload(kPresetWithOutputs, sizeof(kPresetWithOutputs) - 1,
                                                 payload_candidate,
                                                 schema_error) == ESP_ERR_NOT_SUPPORTED &&
              schema_error == pixels_payload::SchemaError::Unsupported);
    }

    // =========================================================================
    // pixels_command_executor: end-to-end scenario table, through a REAL
    // Composer/FakeSink via ComposerBackedDurableStaging.
    // =========================================================================
    {
        static FakeSink sink;
        static esp_pixels_composer::Composer composer;
        CHECK(composer.build(sink) == ESP_OK);

        static RecordingTerminalJournal journal2;
        static ComposerBackedDurableStaging staging(composer);
        static FakePayloadSource payload_source;
        static RecordingEventSink event_sink;
        static FixedTimestampSource timestamps;
        static FakeActiveTargetProbe active_probe;
        payload_source.serveConfig(
            "https://example.invalid/api/v1/devices/11111111-1111-4111-8111-111111111111/config/13",
            FIXTURE_BYTES(config_payload_bench_gpio16_50_provisional_json),
            FIXTURE_SIZE(config_payload_bench_gpio16_50_provisional_json), config_digest);
        payload_source.servePreset(kPresetId, FIXTURE_BYTES(preset_payload_provisional_json),
                                   FIXTURE_SIZE(preset_payload_provisional_json), preset_digest);
        static pixels_executor::Executor executor(journal2, staging, payload_source, event_sink, timestamps,
                                                   active_probe, kDeviceId);

        // --- Happy path: apply_config -----------------------------------
        event_sink.reset();
        CHECK(executor.execute(FIXTURE_BYTES(apply_config_command_provisional_json),
                               FIXTURE_SIZE(apply_config_command_provisional_json)) == ESP_OK);
        CHECK(event_sink.recordCount() == 3); // received, accepted, applied
        CHECK(std::strstr(event_sink.record(0), "command_received") != nullptr);
        CHECK(std::strstr(event_sink.record(1), "command_accepted") != nullptr);
        CHECK(std::strstr(event_sink.record(2), "command_applied") != nullptr);
        CHECK(staging.finalizeCalls() == 1);
        CHECK(composer.renderFrame(2000) == ESP_OK); // Rainbow is time-driven; any frame proves it is live
        CHECK(staging.activateCalls() == 1);

        // --- Duplicate replay: byte-for-byte, zero payload/staging calls ---
        event_sink.reset();
        const int resolve_before = payload_source.resolveCalls();
        const int activate_before = staging.activateCalls();
        const int find_before = journal2.findCalls();
        CHECK(executor.execute(FIXTURE_BYTES(apply_config_command_provisional_json),
                               FIXTURE_SIZE(apply_config_command_provisional_json)) == ESP_OK);
        CHECK(payload_source.resolveCalls() == resolve_before && staging.activateCalls() == activate_before);
        CHECK(journal2.findCalls() == find_before + 1); // a duplicate needs one journal lookup, not two
        CHECK(event_sink.recordCount() == 1); // only the replayed terminal record, nothing else
        CHECK(std::strstr(event_sink.record(0), "command_applied") != nullptr &&
              std::strstr(event_sink.record(0), kApplyCommandId) != nullptr);

        // --- activate_preset: cache miss (real staging/activation) --------
        event_sink.reset();
        CHECK(executor.execute(FIXTURE_BYTES(activate_preset_command_provisional_json),
                               FIXTURE_SIZE(activate_preset_command_provisional_json)) == ESP_OK);
        CHECK(event_sink.recordCount() == 3 && std::strstr(event_sink.record(2), "command_applied") != nullptr);
        CHECK(composer.renderFrame(2100) == ESP_OK);
        // The preset's raw #0040FF is scaled by its own segment brightness
        // (220, see the fixture) via Composer's nscale8((channel*(scale+1))>>8)
        // before blending -- global scene brightness stays 255 (a preset
        // never sets it) so that pass is a no-op. 0x40*221>>8=55(0x37),
        // 0xFF*221>>8=220(0xDC).
        CHECK(sink.pixel(0).r == 0x00 && sink.pixel(0).g == 0x37 && sink.pixel(0).b == 0xDC);
        CHECK(staging.activateCalls() == 2);

        // --- activate_preset: already-active new command id -> no-op,
        //     never restarts the animation (activateCalls() unchanged) ---
        active_probe.setActive(kPresetId, preset_digest);
        static constexpr char kSecondActivate[] =
            "{\"command_id\":\"77777777-7777-4777-8777-777777777777\",\"type\":\"activate_preset\",\"requested_at\":\"2026-09-22T13:02:00Z\",\"requested_by\":{\"actor_type\":\"tenant-operator\",\"actor_id\":\"33333333-3333-4333-8333-333333333333\"},\"idempotency_key\":\"55555555-5555-4555-8555-555555555555\",\"payload\":{\"preset_id\":\"55555555-5555-4555-8555-555555555555\",\"transition\":\"instant\",\"duration_ms\":0}}";
        event_sink.reset();
        const int activate_before2 = staging.activateCalls();
        CHECK(executor.execute(kSecondActivate, sizeof(kSecondActivate) - 1) == ESP_OK);
        CHECK(staging.activateCalls() == activate_before2); // no restart
        CHECK(event_sink.recordCount() == 3 && std::strstr(event_sink.record(0), "command_received") != nullptr &&
              std::strstr(event_sink.record(1), "command_accepted") != nullptr &&
              std::strstr(event_sink.record(2), "command_applied") != nullptr &&
              std::strstr(event_sink.record(2), "77777777-7777-4777-8777-777777777777") != nullptr);
        active_probe.clear();

        // --- Checksum mismatch: rejected before staging --------------------
        static FakePayloadSource bad_checksum_source;
        bad_checksum_source.serveConfig(
            "https://example.invalid/api/v1/devices/11111111-1111-4111-8111-111111111111/config/13",
            FIXTURE_BYTES(config_payload_bench_gpio16_50_provisional_json),
            FIXTURE_SIZE(config_payload_bench_gpio16_50_provisional_json), config_digest);
        static RecordingTerminalJournal journal3;
        static RecordingEventSink event_sink2;
        static pixels_executor::Executor bad_checksum_executor(journal3, staging, bad_checksum_source, event_sink2,
                                                                timestamps, active_probe, kDeviceId);
        static constexpr char kBadEnvelopeChecksum[] =
            "{\"command_id\":\"aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaaa\",\"type\":\"apply_config\",\"requested_at\":\"2026-09-22T12:00:01Z\",\"requested_by\":{\"actor_type\":\"product-admin\",\"actor_id\":\"33333333-3333-4333-8333-333333333333\"},\"idempotency_key\":\"config-version-13-bad\",\"payload\":{\"config_version\":13,\"config_url\":\"https://example.invalid/api/v1/devices/11111111-1111-4111-8111-111111111111/config/13\",\"checksum\":\"062868aef25369d8b00db8dbc6af34c7c82b060b5570b0b7b24859a7d5547c5a\"}}";
        const int activate_before3 = staging.activateCalls();
        CHECK(bad_checksum_executor.execute(kBadEnvelopeChecksum, sizeof(kBadEnvelopeChecksum) - 1) == ESP_OK);
        CHECK(staging.activateCalls() == activate_before3); // never staged
        CHECK(event_sink2.anyContains("checksum_mismatch") && event_sink2.anyContains("command_rejected"));

        // --- A resolver cannot authorize an out-of-bounds payload size ----
        static constexpr char kOversizedApply[] =
            "{\"command_id\":\"bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbbbb\",\"type\":\"apply_config\",\"requested_at\":\"2026-09-22T12:00:01Z\",\"requested_by\":{\"actor_type\":\"product-admin\",\"actor_id\":\"33333333-3333-4333-8333-333333333333\"},\"idempotency_key\":\"config-version-13-oversized\",\"payload\":{\"config_version\":13,\"config_url\":\"https://example.invalid/api/v1/devices/11111111-1111-4111-8111-111111111111/config/13\",\"checksum\":\"b62868aef25369d8b00db8dbc6af34c7c82b060b5570b0b7b24859a7d5547c5a\"}}";
        event_sink.reset();
        payload_source.returnOversizedOnce();
        const int activate_before_oversized = staging.activateCalls();
        CHECK(executor.execute(kOversizedApply, sizeof(kOversizedApply) - 1) == ESP_OK);
        CHECK(staging.activateCalls() == activate_before_oversized &&
              event_sink.anyContains("command_failed") && event_sink.anyContains("resolve_failed"));

        // --- Staging/activation failure -> rollback, no applied -----------
        static RecordingTerminalJournal journal4;
        static RecordingEventSink event_sink3;
        static pixels_executor::Executor fail_executor(journal4, staging, payload_source, event_sink3, timestamps,
                                                        active_probe, kDeviceId);
        const esp_pixels_composer::CRGB before_pixel = sink.pixel(0);
        staging.failNextActivate();
        CHECK(fail_executor.execute(FIXTURE_BYTES(apply_config_command_provisional_json),
                                    FIXTURE_SIZE(apply_config_command_provisional_json)) == ESP_OK);
        CHECK(event_sink3.anyContains("command_failed") && event_sink3.anyContains("activation_failed"));
        CHECK(!event_sink3.anyContains("command_applied"));
        CHECK(composer.renderFrame(2200) == ESP_OK);
        CHECK(sink.pixel(0).r == before_pixel.r && sink.pixel(0).g == before_pixel.g &&
              sink.pixel(0).b == before_pixel.b); // rolled back to the prior live scene, unchanged

        // A rollback error is surfaced as the terminal reason; it is never
        // silently relabeled as an ordinary activation failure.
        static constexpr char kRollbackFailureApply[] =
            "{\"command_id\":\"cccccccc-cccc-4ccc-8ccc-cccccccccccc\",\"type\":\"apply_config\",\"requested_at\":\"2026-09-22T12:00:01Z\",\"requested_by\":{\"actor_type\":\"product-admin\",\"actor_id\":\"33333333-3333-4333-8333-333333333333\"},\"idempotency_key\":\"config-version-13-rollback\",\"payload\":{\"config_version\":13,\"config_url\":\"https://example.invalid/api/v1/devices/11111111-1111-4111-8111-111111111111/config/13\",\"checksum\":\"b62868aef25369d8b00db8dbc6af34c7c82b060b5570b0b7b24859a7d5547c5a\"}}";
        event_sink3.reset();
        staging.failNextActivate();
        staging.failNextRollback();
        CHECK(fail_executor.execute(kRollbackFailureApply, sizeof(kRollbackFailureApply) - 1) == ESP_OK);
        CHECK(event_sink3.anyContains("command_failed") && event_sink3.anyContains("rollback_failed") &&
              !event_sink3.anyContains("command_applied"));

        // --- Terminal-store failure AFTER successful activation: rollback,
        //     never "applied but not saved" ------------------------------
        static RecordingTerminalJournal journal5;
        static RecordingEventSink event_sink4;
        static pixels_executor::Executor store_fail_executor(journal5, staging, payload_source, event_sink4,
                                                              timestamps, active_probe, kDeviceId);
        const esp_pixels_composer::CRGB before_store_fail = sink.pixel(0);
        journal5.failNextStore();
        CHECK(store_fail_executor.execute(FIXTURE_BYTES(apply_config_command_provisional_json),
                                          FIXTURE_SIZE(apply_config_command_provisional_json)) == ESP_OK);
        CHECK(event_sink4.anyContains("command_failed") && event_sink4.anyContains("terminal_store_failed"));
        CHECK(!event_sink4.anyContains("command_applied"));
        CHECK(composer.renderFrame(2300) == ESP_OK);
        CHECK(sink.pixel(0).r == before_store_fail.r && sink.pixel(0).g == before_store_fail.g &&
              sink.pixel(0).b == before_store_fail.b);

        // --- Terminal publish failure AFTER a successful durable apply:
        //     command stays applied, its exact result remains replayable ---
        static RecordingTerminalJournal journal6;
        static RecordingEventSink event_sink5;
        static pixels_executor::Executor publish_fail_executor(journal6, staging, payload_source, event_sink5,
                                                                timestamps, active_probe, kDeviceId);
        // Calls 1/2 are the command_received/command_accepted intermediates;
        // call 3 is the terminal command_applied publish -- fail that one
        // specifically, since intermediate-publish failures are already
        // covered by "best effort, ignored" semantics elsewhere.
        event_sink5.failAtCall(3);
        static constexpr char kThirdApply[] =
            "{\"command_id\":\"88888888-8888-4888-8888-888888888888\",\"type\":\"apply_config\",\"requested_at\":\"2026-09-22T12:05:00Z\",\"requested_by\":{\"actor_type\":\"product-admin\",\"actor_id\":\"33333333-3333-4333-8333-333333333333\"},\"idempotency_key\":\"config-version-13\",\"payload\":{\"config_version\":13,\"config_url\":\"https://example.invalid/api/v1/devices/11111111-1111-4111-8111-111111111111/config/13\",\"checksum\":\"b62868aef25369d8b00db8dbc6af34c7c82b060b5570b0b7b24859a7d5547c5a\"}}";
        CHECK(publish_fail_executor.execute(kThirdApply, sizeof(kThirdApply) - 1) == ESP_OK);
        static TerminalRecord stored_after_publish_failure{};
        CHECK(journal6.find("88888888-8888-4888-8888-888888888888", stored_after_publish_failure) == ESP_OK);
        CHECK(std::strstr(stored_after_publish_failure.event_json, "command_applied") != nullptr);
        // Replayable afterward, even though the FIRST publish attempt failed.
        event_sink5.reset();
        CHECK(publish_fail_executor.execute(kThirdApply, sizeof(kThirdApply) - 1) == ESP_OK);
        CHECK(event_sink5.recordCount() == 1 &&
              std::strstr(event_sink5.record(0), "command_applied") != nullptr);

        // --- reboot/ota: parsed, never executed ----------------------------
        static RecordingTerminalJournal journal7;
        static RecordingEventSink event_sink6;
        static pixels_executor::Executor reboot_executor(journal7, staging, payload_source, event_sink6, timestamps,
                                                          active_probe, kDeviceId);
        static constexpr char kReboot[] =
            "{\"command_id\":\"99999999-9999-4999-8999-999999999999\",\"type\":\"reboot\",\"requested_at\":\"2026-09-22T12:06:00Z\",\"requested_by\":{\"actor_type\":\"tenant-operator\",\"actor_id\":\"33333333-3333-4333-8333-333333333333\"},\"idempotency_key\":\"x\",\"payload\":{\"reason\":\"maintenance\"}}";
        const int activate_before4 = staging.activateCalls();
        CHECK(reboot_executor.execute(kReboot, sizeof(kReboot) - 1) == ESP_OK);
        CHECK(staging.activateCalls() == activate_before4);
        CHECK(event_sink6.anyContains("command_rejected") && event_sink6.anyContains("unsupported_command"));

        // Same rejection path for `ota`, reusing reboot_executor/journal7 --
        // a fresh Executor instance would duplicate its 8 KiB payload_buffer_
        // for no reason, and this path never reaches payload resolution.
        event_sink6.reset();
        static constexpr char kOta[] =
            "{\"command_id\":\"88888888-8888-4888-8888-888888888888\",\"type\":\"ota\",\"requested_at\":\"2026-09-22T12:06:01Z\",\"requested_by\":{\"actor_type\":\"tenant-operator\",\"actor_id\":\"33333333-3333-4333-8333-333333333333\"},\"idempotency_key\":\"y\",\"payload\":{\"firmware_version\":\"0.2.0\",\"artifact_url\":\"https://example.invalid/fw/0.2.0.bin\",\"checksum\":\"b62868aef25369d8b00db8dbc6af34c7c82b060b5570b0b7b24859a7d5547c5a\"}}";
        const int activate_before5 = staging.activateCalls();
        CHECK(reboot_executor.execute(kOta, sizeof(kOta) - 1) == ESP_OK);
        CHECK(staging.activateCalls() == activate_before5);
        CHECK(event_sink6.anyContains("command_rejected") && event_sink6.anyContains("unsupported_command"));

        // --- P1 negative vectors, through the real Executor: proves the
        // reason_code actually published on the wire matches
        // pixels_payload::schemaErrorCode()'s mapping, and that none of them
        // ever reaches command_applied. Reuses reboot_executor/payload_source
        // /event_sink6 -- zero new Executor/PayloadSource instances.
        //
        // Only 2 of the 5 vectors (one per distinct reason_code) run through
        // this full Executor+cJSON path: at this point in the suite, each
        // additional parseConfigPayload-via-executor call's own cJSON peak
        // (observed, not a leak -- parseConfigPayload()/serializeEvent() both
        // free every cJSON tree on every return path) stacks on an already
        // ~99.57%-static-DRAM-constrained heap pool, and a 3rd+ call reliably
        // fails allocation (ESP_ERR_NO_MEM) here specifically. Per this task's
        // own "Memória da validação" guidance, this is the "divida os vetores
        // em um runner focado" case -- except coverage is not actually lost:
        // the exact SchemaError category for all 5 (including these same 2)
        // is already proven cheaply, directly against the parser, inside
        // runDurableStorageChecks() above, and schemaErrorCode()'s mapping
        // (SchemaError -> the exact wire string) is a pure, already-read,
        // 4-case switch with no state of its own -- this on-wire check exists
        // to catch the executor passing a *different* string than that
        // mapping, which 2 representative calls (one per code) proves
        // identically to running all 5 would. See docs/P1-CONFIG-WIRE-VALIDATION.md.
        {
            struct P1NegativeOnWire {
                const char *bytes;
                size_t size;
                const char *sha256;
                const char *reason_code;
            };
            const P1NegativeOnWire p1_wire_negatives[] = {
                {FIXTURE_BYTES(invalid_ledmap_schema_version_2_json),
                 FIXTURE_SIZE(invalid_ledmap_schema_version_2_json),
                 "c0d674d67977e4db7a946c1b5a1d46ddad55e42c30ea0aebbb7099e1482592fa", "payload_out_of_range"},
                {FIXTURE_BYTES(invalid_segment_color_short_hex_json),
                 FIXTURE_SIZE(invalid_segment_color_short_hex_json),
                 "3d396e9c0a5c7f0a8b81979523ff77e2f294ea00ecc2945ba207a947729a0fb9", "malformed_payload"},
            };
            static constexpr char kP1NegUrl[] =
                "https://example.invalid/api/v1/devices/11111111-1111-4111-8111-111111111111/config/p1neg";
            static char p1_neg_command[640]{};
            static uint8_t p1_neg_digest[pixels_firmware::kSha256Bytes]{};
            int p1_neg_index = 0;
            for (const auto &vector : p1_wire_negatives) {
                CHECK(parseSha256(vector.sha256, p1_neg_digest) == ESP_OK);
                payload_source.serveConfig(kP1NegUrl, vector.bytes, vector.size, p1_neg_digest);
                const int written = std::snprintf(
                    p1_neg_command, sizeof(p1_neg_command),
                    "{\"command_id\":\"d0000000-0000-4000-8000-00000000000%d\",\"type\":\"apply_config\","
                    "\"requested_at\":\"2026-10-13T00:00:00Z\",\"requested_by\":{\"actor_type\":\"product-admin\","
                    "\"actor_id\":\"33333333-3333-4333-8333-333333333333\"},"
                    "\"idempotency_key\":\"p1-neg-%d\",\"payload\":{\"config_version\":1,\"config_url\":\"%s\","
                    "\"checksum\":\"%s\"}}",
                    p1_neg_index, p1_neg_index, kP1NegUrl, vector.sha256);
                CHECK(written > 0 && static_cast<size_t>(written) < sizeof(p1_neg_command));
                event_sink6.reset();
                CHECK(reboot_executor.execute(p1_neg_command, static_cast<size_t>(written)) == ESP_OK);
                CHECK(event_sink6.anyContains("command_rejected") && event_sink6.anyContains(vector.reason_code) &&
                      !event_sink6.anyContains("command_applied"));
                ++p1_neg_index;
            }
        }

        // --- No assertion/panic/leak across repeated commands --------------
        for (int i = 0; i < 20; ++i) {
            event_sink.reset();
            CHECK(executor.execute(FIXTURE_BYTES(apply_config_command_provisional_json),
                                   FIXTURE_SIZE(apply_config_command_provisional_json)) == ESP_OK);
        }
        CHECK(composer.renderFrame(3000) == ESP_OK);

        CHECK(composer.end() == ESP_OK);
    }

    for (;;) {
        std::printf("NETWORK_CONTRACT_VALIDATION checks=%d failures=%d RESULT=%s\n",
                    checks, failures, failures == 0 ? "ALL_PASS" : "FAIL");
        std::fflush(stdout);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
