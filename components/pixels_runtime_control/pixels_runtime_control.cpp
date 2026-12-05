#include "pixels_runtime_control.hpp"

#include <climits>
#include <cstring>

#include "cJSON.h"

namespace pixels_runtime {
namespace {

// ---------------------------------------------------------------------------
// Small, pure helpers duplicated (deliberately, not shared) from
// pixels_firmware_contract.cpp's own anonymous namespace -- see this
// component's header file comment for why this component never includes or
// links that translation unit's internals.
// ---------------------------------------------------------------------------

const cJSON *member(const cJSON *object, const char *name)
{
    if (!cJSON_IsObject(object)) { return nullptr; }
    const cJSON *found = nullptr;
    for (const cJSON *item = object->child; item != nullptr; item = item->next) {
        if (item->string != nullptr && std::strcmp(item->string, name) == 0) {
            if (found != nullptr) { return nullptr; } // a consumed duplicate is invalid
            found = item;
        }
    }
    return found;
}

bool copyStringField(const cJSON *item, char *output, size_t capacity)
{
    if (!cJSON_IsString(item) || item->valuestring == nullptr || capacity == 0) { return false; }
    const size_t length = strnlen(item->valuestring, capacity);
    if (length >= capacity || length == 0) { return false; }
    std::memcpy(output, item->valuestring, length + 1);
    return true;
}

bool isHexDigit(char value)
{
    return (value >= '0' && value <= '9') || (value >= 'a' && value <= 'f') ||
           (value >= 'A' && value <= 'F');
}

uint8_t hexDigitValue(char value)
{
    if (value >= '0' && value <= '9') { return static_cast<uint8_t>(value - '0'); }
    if (value >= 'a' && value <= 'f') { return static_cast<uint8_t>(value - 'a' + 10); }
    return static_cast<uint8_t>(value - 'A' + 10);
}

bool isUuid(const char *value)
{
    if (value == nullptr || std::strlen(value) != pixels_firmware::kUuidBytes) { return false; }
    for (size_t i = 0; i < pixels_firmware::kUuidBytes; ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (value[i] != '-') { return false; }
        } else if (!isHexDigit(value[i])) {
            return false;
        }
    }
    return true;
}

bool isTimestamp(const char *value)
{
    if (value == nullptr) { return false; }
    const size_t length = std::strlen(value);
    if (length < 20 || length > 35 || value[length - 1] != 'Z' ||
        value[4] != '-' || value[7] != '-' || value[10] != 'T' ||
        value[13] != ':' || value[16] != ':') {
        return false;
    }
    for (size_t i = 0; i < 19; ++i) {
        if (i == 4 || i == 7 || i == 10 || i == 13 || i == 16) { continue; }
        if (value[i] < '0' || value[i] > '9') { return false; }
    }
    if (length > 20) {
        if (value[19] != '.' || length == 21) { return false; }
        for (size_t i = 20; i + 1 < length; ++i) {
            if (value[i] < '0' || value[i] > '9') { return false; }
        }
    }
    return true;
}

bool unsignedValueLocal(const cJSON *item, uint32_t &value)
{
    if (!cJSON_IsNumber(item) || item->valuedouble < 0.0 ||
        item->valuedouble > static_cast<double>(UINT32_MAX)) {
        return false;
    }
    const uint32_t candidate = static_cast<uint32_t>(item->valuedouble);
    if (item->valuedouble != static_cast<double>(candidate)) { return false; }
    value = candidate;
    return true;
}

esp_err_t printJsonPreallocated(cJSON *root, char *output, size_t capacity, size_t &size)
{
    if (root == nullptr || output == nullptr || capacity == 0) { return ESP_ERR_INVALID_ARG; }
    if (capacity > static_cast<size_t>(INT_MAX) ||
        !cJSON_PrintPreallocated(root, output, static_cast<int>(capacity), false)) {
        return ESP_ERR_INVALID_SIZE;
    }
    size = std::strlen(output);
    return ESP_OK;
}

const char *eventName(pixels_firmware::EventType type)
{
    switch (type) {
    case pixels_firmware::EventType::CommandReceived: return "command_received";
    case pixels_firmware::EventType::CommandAccepted: return "command_accepted";
    case pixels_firmware::EventType::CommandRejected: return "command_rejected";
    case pixels_firmware::EventType::CommandApplied: return "command_applied";
    case pixels_firmware::EventType::CommandFailed: return "command_failed";
    }
    return nullptr;
}

// ---------------------------------------------------------------------------
// Patch structural validation -- see patch-refusals.synthetic.json /
// patch-valid.synthetic.json for the exact cases every branch below exists
// to match.
// ---------------------------------------------------------------------------

bool hasDuplicateKey(const cJSON *object)
{
    for (const cJSON *a = object->child; a != nullptr; a = a->next) {
        for (const cJSON *b = a->next; b != nullptr; b = b->next) {
            if (a->string != nullptr && b->string != nullptr && std::strcmp(a->string, b->string) == 0) {
                return true;
            }
        }
    }
    return false;
}

bool parseByteField(const cJSON *item, uint8_t &out, PatchError &error)
{
    if (!cJSON_IsNumber(item)) { error = PatchError::FieldType; return false; }
    const double value = item->valuedouble;
    const auto truncated = static_cast<int64_t>(value);
    if (value != static_cast<double>(truncated)) { error = PatchError::FieldType; return false; }
    if (value < 0.0 || value > 255.0) { error = PatchError::OutOfRange; return false; }
    out = static_cast<uint8_t>(truncated);
    return true;
}

bool parseColorHex(const char *text, char out[kColorTextBytes])
{
    if (text == nullptr || std::strlen(text) != 7 || text[0] != '#') { return false; }
    char normalized[kColorTextBytes]{};
    normalized[0] = '#';
    for (int i = 1; i < 7; ++i) {
        if (!isHexDigit(text[i])) { return false; }
        normalized[i] = (text[i] >= 'a' && text[i] <= 'f')
            ? static_cast<char>(text[i] - 'a' + 'A')
            : text[i];
    }
    normalized[7] = '\0';
    std::memcpy(out, normalized, kColorTextBytes);
    return true;
}

bool parseSegmentEntry(const cJSON *object, SegmentPatch &segment, PatchError &error)
{
    if (!cJSON_IsObject(object)) { error = PatchError::Malformed; return false; }
    if (hasDuplicateKey(object)) { error = PatchError::Malformed; return false; }

    const cJSON *index_item = nullptr;
    for (const cJSON *item = object->child; item != nullptr; item = item->next) {
        if (item->string != nullptr && std::strcmp(item->string, "segment_index") == 0) {
            index_item = item;
            break;
        }
    }
    if (index_item == nullptr) { error = PatchError::Malformed; return false; }
    if (cJSON_IsNull(index_item)) { error = PatchError::NullNotAllowed; return false; }
    if (!cJSON_IsNumber(index_item)) { error = PatchError::SegmentIndexInvalid; return false; }
    const double index_value = index_item->valuedouble;
    const auto index_truncated = static_cast<int32_t>(index_value);
    if (index_value != static_cast<double>(index_truncated) || index_truncated < 0 ||
        index_truncated >= kMaxSegments) {
        error = PatchError::SegmentIndexInvalid;
        return false;
    }
    segment.segment_index = static_cast<uint8_t>(index_truncated);

    bool any_field = false;
    for (const cJSON *item = object->child; item != nullptr; item = item->next) {
        const char *name = item->string;
        if (name == nullptr) { error = PatchError::Malformed; return false; }
        if (std::strcmp(name, "segment_index") == 0) { continue; }
        if (std::strcmp(name, "palette_id") == 0) {
            error = PatchError::PaletteUnavailable;
            return false;
        }
        if (std::strcmp(name, "on") == 0) {
            if (cJSON_IsNull(item)) { error = PatchError::NullNotAllowed; return false; }
            if (!cJSON_IsBool(item)) { error = PatchError::FieldType; return false; }
            segment.has_on = true;
            segment.on = cJSON_IsTrue(item);
            any_field = true;
        } else if (std::strcmp(name, "brightness") == 0) {
            if (cJSON_IsNull(item)) { error = PatchError::NullNotAllowed; return false; }
            if (!parseByteField(item, segment.brightness, error)) { return false; }
            segment.has_brightness = true;
            any_field = true;
        } else if (std::strcmp(name, "effect_id") == 0) {
            if (cJSON_IsNull(item)) { error = PatchError::NullNotAllowed; return false; }
            if (!parseByteField(item, segment.effect_id, error)) { return false; }
            segment.has_effect_id = true;
            any_field = true;
        } else if (std::strcmp(name, "colors") == 0) {
            if (cJSON_IsNull(item)) { error = PatchError::NullNotAllowed; return false; }
            if (!cJSON_IsArray(item)) { error = PatchError::FieldType; return false; }
            uint8_t count = 0;
            for (const cJSON *entry = item->child; entry != nullptr; entry = entry->next) { ++count; }
            if (count == 0 || count > kMaxColors) { error = PatchError::OutOfRange; return false; }
            uint8_t i = 0;
            for (const cJSON *entry = item->child; entry != nullptr; entry = entry->next, ++i) {
                if (!cJSON_IsString(entry) || entry->valuestring == nullptr) {
                    error = PatchError::FieldType;
                    return false;
                }
                if (!parseColorHex(entry->valuestring, segment.colors[i])) {
                    error = PatchError::ColorInvalid;
                    return false;
                }
            }
            segment.color_count = count;
            any_field = true;
        } else if (std::strcmp(name, "speed") == 0) {
            if (cJSON_IsNull(item)) { error = PatchError::NullNotAllowed; return false; }
            if (!parseByteField(item, segment.speed, error)) { return false; }
            segment.has_speed = true;
            any_field = true;
        } else if (std::strcmp(name, "intensity") == 0) {
            if (cJSON_IsNull(item)) { error = PatchError::NullNotAllowed; return false; }
            if (!parseByteField(item, segment.intensity, error)) { return false; }
            segment.has_intensity = true;
            any_field = true;
        } else {
            error = PatchError::UnknownField;
            return false;
        }
    }
    if (!any_field) { error = PatchError::SegmentWithoutChange; return false; }
    error = PatchError::None;
    return true;
}

bool parseSegmentsArray(const cJSON *array, RuntimePatch &patch, PatchError &error)
{
    uint8_t count = 0;
    for (const cJSON *entry = array->child; entry != nullptr; entry = entry->next) {
        if (count >= kMaxSegments) { error = PatchError::OutOfRange; return false; }
        SegmentPatch segment{};
        if (!parseSegmentEntry(entry, segment, error)) { return false; }
        for (uint8_t i = 0; i < count; ++i) {
            if (patch.segments[i].segment_index == segment.segment_index) {
                error = PatchError::SegmentDuplicate;
                return false;
            }
        }
        patch.segments[count] = segment;
        ++count;
    }
    patch.segment_count = count;
    error = PatchError::None;
    return true;
}

bool parsePatchObject(const cJSON *root, RuntimePatch &patch, PatchError &error)
{
    if (!cJSON_IsObject(root)) { error = PatchError::Malformed; return false; }
    if (hasDuplicateKey(root)) { error = PatchError::Malformed; return false; }

    bool any_field = false;
    for (const cJSON *item = root->child; item != nullptr; item = item->next) {
        const char *name = item->string;
        if (name == nullptr) { error = PatchError::Malformed; return false; }
        if (std::strcmp(name, "on") == 0) {
            if (cJSON_IsNull(item)) { error = PatchError::NullNotAllowed; return false; }
            if (!cJSON_IsBool(item)) { error = PatchError::FieldType; return false; }
            patch.has_on = true;
            patch.on = cJSON_IsTrue(item);
            any_field = true;
        } else if (std::strcmp(name, "brightness") == 0) {
            if (cJSON_IsNull(item)) { error = PatchError::NullNotAllowed; return false; }
            if (!parseByteField(item, patch.brightness, error)) { return false; }
            patch.has_brightness = true;
            any_field = true;
        } else if (std::strcmp(name, "segments") == 0) {
            if (cJSON_IsNull(item)) { error = PatchError::NullNotAllowed; return false; }
            if (!cJSON_IsArray(item)) { error = PatchError::FieldType; return false; }
            if (!parseSegmentsArray(item, patch, error)) { return false; }
            if (patch.segment_count > 0) { any_field = true; }
        } else {
            error = PatchError::UnknownField;
            return false;
        }
    }
    if (!any_field) { error = PatchError::Empty; return false; }
    error = PatchError::None;
    return true;
}

bool reserializeNode(const cJSON *node, char *output, size_t capacity, size_t &size)
{
    if (capacity > static_cast<size_t>(INT_MAX) ||
        !cJSON_PrintPreallocated(const_cast<cJSON *>(node), output, static_cast<int>(capacity), false)) {
        return false;
    }
    size = std::strlen(output);
    return true;
}

esp_pixels_fx::CRGB colorHexToCrgb(const char text[kColorTextBytes])
{
    esp_pixels_fx::CRGB color{};
    color.r = static_cast<uint8_t>((hexDigitValue(text[1]) << 4) | hexDigitValue(text[2]));
    color.g = static_cast<uint8_t>((hexDigitValue(text[3]) << 4) | hexDigitValue(text[4]));
    color.b = static_cast<uint8_t>((hexDigitValue(text[5]) << 4) | hexDigitValue(text[6]));
    return color;
}

void crgbToColorHex(const esp_pixels_fx::CRGB &color, char out[kColorTextBytes])
{
    static const char *digits = "0123456789ABCDEF";
    out[0] = '#';
    out[1] = digits[color.r >> 4];
    out[2] = digits[color.r & 0x0F];
    out[3] = digits[color.g >> 4];
    out[4] = digits[color.g & 0x0F];
    out[5] = digits[color.b >> 4];
    out[6] = digits[color.b & 0x0F];
    out[7] = '\0';
}

constexpr const char *kReasonPatchInvalid = "patch_invalid";
constexpr const char *kReasonBaseRevisionMismatch = "base_revision_mismatch";
constexpr const char *kReasonActivationFailed = "activation_failed";
constexpr const char *kReasonRuntimeBootMismatch = "runtime_boot_mismatch";

} // namespace

const char *patchErrorCode(PatchError error)
{
    switch (error) {
    case PatchError::None: return "none";
    case PatchError::Malformed: return "patch_malformed";
    case PatchError::Empty: return "patch_empty";
    case PatchError::UnknownField: return "patch_unknown_field";
    case PatchError::NullNotAllowed: return "patch_null_not_allowed";
    case PatchError::FieldType: return "patch_field_type";
    case PatchError::OutOfRange: return "patch_out_of_range";
    case PatchError::SegmentIndexInvalid: return "patch_segment_index_invalid";
    case PatchError::SegmentDuplicate: return "patch_segment_duplicate";
    case PatchError::SegmentWithoutChange: return "patch_segment_without_change";
    case PatchError::ColorInvalid: return "patch_color_invalid";
    case PatchError::PaletteUnavailable: return "palette_catalog_unavailable";
    }
    return "patch_malformed";
}

esp_err_t parseRuntimePatch(const char *json, size_t size, RuntimePatch &patch, PatchError &error)
{
    error = PatchError::Malformed;
    if (json == nullptr) { return ESP_ERR_INVALID_ARG; }
    if (size == 0 || size > kMaxPatchBytes) { return ESP_ERR_INVALID_SIZE; }
    const char *end = nullptr;
    cJSON *root = cJSON_ParseWithLengthOpts(json, size, &end, false);
    if (root == nullptr || end != json + size) {
        cJSON_Delete(root);
        return ESP_ERR_INVALID_ARG;
    }
    RuntimePatch parsed{};
    const bool ok = parsePatchObject(root, parsed, error);
    cJSON_Delete(root);
    if (!ok) { return ESP_ERR_INVALID_ARG; }
    patch = parsed;
    error = PatchError::None;
    return ESP_OK;
}

bool isSetRuntimeCommand(const char *json, size_t size)
{
    if (json == nullptr || size == 0 || size > kMaxCommandBytes) { return false; }
    const char *end = nullptr;
    cJSON *root = cJSON_ParseWithLengthOpts(json, size, &end, false);
    if (root == nullptr || end != json + size) {
        cJSON_Delete(root);
        return false;
    }
    const cJSON *type = member(root, "type");
    const bool matches = cJSON_IsString(type) && type->valuestring != nullptr &&
        std::strcmp(type->valuestring, "set_runtime") == 0;
    cJSON_Delete(root);
    return matches;
}

esp_err_t parseSetRuntimeCommand(const char *json, size_t size, RuntimeCommand &command,
                                 EnvelopeError &error, PatchError &patch_error)
{
    error = EnvelopeError::InvalidJson;
    patch_error = PatchError::None;
    if (json == nullptr || size == 0) { return ESP_ERR_INVALID_ARG; }
    if (size > kMaxCommandBytes) {
        error = EnvelopeError::MessageTooLarge;
        return ESP_ERR_INVALID_SIZE;
    }
    const char *end = nullptr;
    cJSON *root = cJSON_ParseWithLengthOpts(json, size, &end, false);
    if (root == nullptr || end != json + size) {
        cJSON_Delete(root);
        return ESP_ERR_INVALID_ARG;
    }

    RuntimeCommand parsed{};
    char type[24]{};
    const cJSON *requested_by = member(root, "requested_by");
    const cJSON *payload = member(root, "payload");
    const bool envelope_ok = cJSON_IsObject(root) &&
        copyStringField(member(root, "command_id"), parsed.command_id, sizeof(parsed.command_id)) &&
        isUuid(parsed.command_id) &&
        copyStringField(member(root, "type"), type, sizeof(type)) &&
        std::strcmp(type, "set_runtime") == 0 &&
        copyStringField(member(root, "requested_at"), parsed.requested_at, sizeof(parsed.requested_at)) &&
        isTimestamp(parsed.requested_at) &&
        cJSON_IsObject(requested_by) &&
        copyStringField(member(requested_by, "actor_type"), parsed.actor_type, sizeof(parsed.actor_type)) &&
        copyStringField(member(requested_by, "actor_id"), parsed.actor_id, sizeof(parsed.actor_id)) &&
        isUuid(parsed.actor_id) &&
        copyStringField(member(root, "idempotency_key"), parsed.idempotency_key,
                        sizeof(parsed.idempotency_key)) &&
        cJSON_IsObject(payload);
    if (!envelope_ok) {
        const cJSON *type_node = member(root, "type");
        if (cJSON_IsString(type_node) && type_node->valuestring != nullptr &&
            std::strcmp(type_node->valuestring, "set_runtime") != 0) {
            error = EnvelopeError::NotSetRuntime;
        } else {
            error = EnvelopeError::InvalidEnvelope;
        }
        cJSON_Delete(root);
        return ESP_ERR_INVALID_ARG;
    }

    uint32_t runtime_revision = 0;
    uint32_t base_revision = 0;
    uint32_t base_boot_counter = 0;
    const cJSON *runtime_revision_item = member(payload, "runtime_revision");
    const cJSON *base_revision_item = member(payload, "base_revision");
    const cJSON *base_boot_counter_item = member(payload, "base_boot_counter");
    const cJSON *patch_node = member(payload, "patch");
    // ADR-0010 v2: hardware_binding_id and base_boot_counter are required,
    // same as runtime_revision/base_revision -- a missing field is an
    // envelope rejection, never a silent zero/empty default (see this
    // header's RuntimeCommand comment).
    const bool numbers_ok = unsignedValueLocal(runtime_revision_item, runtime_revision) &&
        unsignedValueLocal(base_revision_item, base_revision) &&
        unsignedValueLocal(base_boot_counter_item, base_boot_counter) && cJSON_IsObject(patch_node) &&
        copyStringField(member(payload, "hardware_binding_id"), parsed.hardware_binding_id,
                        sizeof(parsed.hardware_binding_id)) &&
        isUuid(parsed.hardware_binding_id);
    if (!numbers_ok) {
        error = EnvelopeError::InvalidEnvelope;
        cJSON_Delete(root);
        return ESP_ERR_INVALID_ARG;
    }
    parsed.runtime_revision = runtime_revision;
    parsed.base_revision = base_revision;
    parsed.base_boot_counter = base_boot_counter;

    char patch_buffer[kMaxPatchBytes]{};
    size_t patch_size = 0;
    if (!reserializeNode(patch_node, patch_buffer, sizeof(patch_buffer), patch_size)) {
        cJSON_Delete(root);
        error = EnvelopeError::InvalidPatch;
        patch_error = PatchError::Malformed;
        return ESP_ERR_INVALID_ARG;
    }
    cJSON_Delete(root);
    root = nullptr;

    RuntimePatch patch{};
    PatchError local_patch_error = PatchError::None;
    if (parseRuntimePatch(patch_buffer, patch_size, patch, local_patch_error) != ESP_OK) {
        error = EnvelopeError::InvalidPatch;
        patch_error = local_patch_error;
        return ESP_ERR_INVALID_ARG;
    }
    parsed.patch = patch;
    command = parsed;
    error = EnvelopeError::None;
    return ESP_OK;
}

void RuntimeState::seed(const esp_pixels_composer::AtScene &baseline, SeedReason reason)
{
    // ConfigChanged leaves revision_ completely untouched -- the backend is
    // the sole issuer of runtime_revision and rejects (permanently, no
    // resync path) any report exceeding what IT last issued; see
    // SeedReason's own doc for the full contract trace.
    if (reason == SeedReason::Boot) { revision_ = 0; }
    on_ = true;
    brightness_ = baseline.brightness;
    segment_count_ = baseline.count > kMaxSegments ? kMaxSegments : baseline.count;
    for (uint8_t i = 0; i < kMaxSegments; ++i) {
        if (i >= segment_count_) {
            segments_[i] = SegmentRuntimeState{};
            continue;
        }
        const esp_pixels_composer::SegmentSpec &source = baseline.segments[i];
        SegmentRuntimeState &dest = segments_[i];
        dest = SegmentRuntimeState{};
        dest.valid = true;
        dest.segment_id = source.id;
        dest.on = true;
        dest.brightness = source.brightness;
        dest.effect_id = source.effect_id;
        dest.speed = source.params.speed;
        dest.intensity = source.params.intensity;
        // The backend's reported-state parser requires 1..3 real colours on
        // every segment (never an empty colors:[] -- PARECER-CODEX.md F1);
        // report the baseline's own 3 colour slots verbatim. color_override
        // stays false: materialize() must not disturb the baseline's own
        // colour SOURCE (palette vs explicit) until a patch explicitly
        // supplies colors.
        dest.color_count = kMaxColors;
        for (uint8_t c = 0; c < kMaxColors; ++c) {
            crgbToColorHex(source.params.color[c], dest.colors[c]);
        }
        dest.color_override = false;
    }
}

esp_err_t RuntimeState::apply(const RuntimePatch &patch, uint32_t runtime_revision, PatchError &error,
                              RuntimeState &candidate) const
{
    error = PatchError::None;
    for (uint8_t i = 0; i < patch.segment_count; ++i) {
        const uint8_t index = patch.segments[i].segment_index;
        if (index >= kMaxSegments || !segments_[index].valid) {
            error = PatchError::SegmentIndexInvalid;
            return ESP_ERR_INVALID_ARG;
        }
    }

    RuntimeState working = *this;
    if (patch.has_on) { working.on_ = patch.on; }
    if (patch.has_brightness) { working.brightness_ = patch.brightness; }
    for (uint8_t i = 0; i < patch.segment_count; ++i) {
        const SegmentPatch &segment_patch = patch.segments[i];
        SegmentRuntimeState &segment = working.segments_[segment_patch.segment_index];
        if (segment_patch.has_on) { segment.on = segment_patch.on; }
        if (segment_patch.has_brightness) { segment.brightness = segment_patch.brightness; }
        if (segment_patch.has_effect_id) { segment.effect_id = segment_patch.effect_id; }
        if (segment_patch.color_count > 0) {
            segment.color_count = segment_patch.color_count;
            for (uint8_t c = 0; c < segment_patch.color_count; ++c) {
                std::memcpy(segment.colors[c], segment_patch.colors[c], kColorTextBytes);
            }
            segment.color_override = true;
        }
        if (segment_patch.has_speed) { segment.speed = segment_patch.speed; }
        if (segment_patch.has_intensity) { segment.intensity = segment_patch.intensity; }
    }
    // Adopt the backend's own ETag verbatim -- never a local increment. See
    // this method's header doc for why (the monotonic ETag survives a
    // reboot that resets this object's own revision_ to 0).
    working.revision_ = runtime_revision;
    candidate = working;
    return ESP_OK;
}

void RuntimeState::materialize(const esp_pixels_composer::AtScene &baseline,
                               esp_pixels_composer::AtScene &out) const
{
    out = baseline;
    out.brightness = on_ ? brightness_ : 0;
    const uint8_t count = baseline.count > kMaxSegments ? kMaxSegments : baseline.count;
    for (uint8_t i = 0; i < count; ++i) {
        const SegmentRuntimeState &segment = segments_[i];
        if (!segment.valid) { continue; }
        out.segments[i].brightness = segment.on ? segment.brightness : 0;
        out.segments[i].effect_id = segment.effect_id;
        out.segments[i].params.speed = segment.speed;
        out.segments[i].params.intensity = segment.intensity;
        if (segment.color_override) {
            for (uint8_t c = 0; c < segment.color_count; ++c) {
                out.segments[i].params.color[c] = colorHexToCrgb(segment.colors[c]);
            }
            out.segments[i].params.color_source = esp_pixels_fx::FX_COLOR_SOURCE_COLORS;
        }
    }
}

esp_err_t serializeRuntimeEvent(pixels_firmware::EventType type, const char *device_id,
                                const char *command_id, const char *event_at,
                                uint32_t runtime_revision, const char *reason_code, char *output,
                                size_t capacity, size_t &size)
{
    size = 0;
    const char *name = eventName(type);
    const bool terminal_failure = type == pixels_firmware::EventType::CommandRejected ||
        type == pixels_firmware::EventType::CommandFailed;
    if (name == nullptr || output == nullptr || capacity == 0 || !isTimestamp(event_at) ||
        !isUuid(device_id) || !isUuid(command_id) ||
        (terminal_failure && (reason_code == nullptr || reason_code[0] == '\0'))) {
        return ESP_ERR_INVALID_ARG;
    }
    cJSON *root = cJSON_CreateObject();
    cJSON *payload = cJSON_CreateObject();
    if (root == nullptr || payload == nullptr) {
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return ESP_ERR_NO_MEM;
    }
    bool ok = cJSON_AddStringToObject(root, "event_type", name) != nullptr &&
        cJSON_AddStringToObject(root, "event_at", event_at) != nullptr &&
        cJSON_AddStringToObject(root, "device_id", device_id) != nullptr &&
        cJSON_AddStringToObject(root, "command_id", command_id) != nullptr &&
        cJSON_AddNumberToObject(payload, "runtime_revision", runtime_revision) != nullptr;
    if (ok && terminal_failure) {
        ok = cJSON_AddStringToObject(payload, "reason_code", reason_code) != nullptr;
    }
    if (!ok) {
        cJSON_Delete(payload);
        cJSON_Delete(root);
        return ESP_ERR_NO_MEM;
    }
    cJSON_AddItemToObject(root, "payload", payload);
    payload = nullptr;
    const esp_err_t result = printJsonPreallocated(root, output, capacity, size);
    cJSON_Delete(root);
    return result;
}

esp_err_t serializeRuntimeObject(const RuntimeState &state, char *output, size_t capacity, size_t &size)
{
    size = 0;
    if (output == nullptr || capacity == 0) { return ESP_ERR_INVALID_ARG; }
    cJSON *root = cJSON_CreateObject();
    cJSON *segments = cJSON_CreateArray();
    if (root == nullptr || segments == nullptr) {
        cJSON_Delete(segments);
        cJSON_Delete(root);
        return ESP_ERR_NO_MEM;
    }
    bool ok = cJSON_AddNumberToObject(root, "revision", state.revision()) != nullptr &&
        cJSON_AddBoolToObject(root, "on", state.on()) != nullptr &&
        cJSON_AddNumberToObject(root, "brightness", state.brightness()) != nullptr;
    for (uint8_t i = 0; ok && i < state.segmentCount(); ++i) {
        const SegmentRuntimeState &segment = state.segment(i);
        if (!segment.valid) { continue; }
        cJSON *entry = cJSON_CreateObject();
        cJSON *colors = cJSON_CreateArray();
        if (entry == nullptr || colors == nullptr) {
            cJSON_Delete(colors);
            cJSON_Delete(entry);
            ok = false;
            break;
        }
        bool entry_ok = cJSON_AddNumberToObject(entry, "segment_index", i) != nullptr &&
            cJSON_AddBoolToObject(entry, "on", segment.on) != nullptr &&
            cJSON_AddNumberToObject(entry, "brightness", segment.brightness) != nullptr &&
            cJSON_AddNumberToObject(entry, "effect_id", segment.effect_id) != nullptr;
        for (uint8_t c = 0; entry_ok && c < segment.color_count; ++c) {
            cJSON *color = cJSON_CreateString(segment.colors[c]);
            if (color == nullptr) { entry_ok = false; break; }
            cJSON_AddItemToArray(colors, color);
        }
        if (entry_ok) {
            cJSON_AddItemToObject(entry, "colors", colors);
            colors = nullptr;
            entry_ok = cJSON_AddNumberToObject(entry, "speed", segment.speed) != nullptr &&
                cJSON_AddNumberToObject(entry, "intensity", segment.intensity) != nullptr;
        }
        cJSON_Delete(colors);
        if (!entry_ok) {
            cJSON_Delete(entry);
            ok = false;
            break;
        }
        cJSON_AddItemToArray(segments, entry);
    }
    if (ok) {
        cJSON_AddItemToObject(root, "segments", segments);
        segments = nullptr;
    }
    cJSON_Delete(segments);
    if (!ok) {
        cJSON_Delete(root);
        return ESP_ERR_NO_MEM;
    }
    const esp_err_t result = printJsonPreallocated(root, output, capacity, size);
    cJSON_Delete(root);
    return result;
}

esp_err_t serializeRuntimeControlCapability(uint32_t max_command_bytes, char *output, size_t capacity,
                                            size_t &size)
{
    size = 0;
    if (output == nullptr || capacity == 0 || max_command_bytes == 0) { return ESP_ERR_INVALID_ARG; }
    cJSON *root = cJSON_CreateObject();
    if (root == nullptr) { return ESP_ERR_NO_MEM; }
    const bool ok = cJSON_AddNumberToObject(root, "version", 2) != nullptr &&
        cJSON_AddNumberToObject(root, "max_command_bytes", max_command_bytes) != nullptr;
    if (!ok) {
        cJSON_Delete(root);
        return ESP_ERR_NO_MEM;
    }
    const esp_err_t result = printJsonPreallocated(root, output, capacity, size);
    cJSON_Delete(root);
    return result;
}

Executor::Executor(pixels_firmware::TerminalJournal &journal, pixels_executor::EventSink &event_sink,
                   pixels_executor::TimestampSource &timestamp_source, const char *device_id,
                   const char *hardware_binding_id, uint32_t boot_counter, RuntimeState &state,
                   CompositorTarget &compositor)
    : journal_(journal), event_sink_(event_sink), timestamp_source_(timestamp_source),
      device_id_(device_id), hardware_binding_id_(hardware_binding_id), boot_counter_(boot_counter),
      state_(state), compositor_(compositor)
{
}

esp_err_t Executor::storeAndPublishTerminal(pixels_firmware::EventType type, const char *command_id,
                                            uint32_t runtime_revision, const char *reason_code)
{
    char timestamp[36]{};
    timestamp_source_.now(timestamp);
    size_t size = 0;
    const esp_err_t serialize_result = serializeRuntimeEvent(
        type, device_id_, command_id, timestamp, runtime_revision, reason_code, event_scratch_,
        sizeof(event_scratch_), size);
    if (serialize_result != ESP_OK) { return serialize_result; }

    pixels_firmware::TerminalRecord record{};
    std::memcpy(record.command_id, command_id, sizeof(record.command_id));
    record.event_size = static_cast<uint16_t>(size);
    std::memcpy(record.event_json, event_scratch_, size + 1);

    const esp_err_t store_result = journal_.store(record);
    if (store_result != ESP_OK) { return store_result; }

    event_sink_.publish(event_scratch_, size);
    return ESP_OK;
}

void Executor::publishIntermediate(pixels_firmware::EventType type, const char *command_id)
{
    char timestamp[36]{};
    timestamp_source_.now(timestamp);
    size_t size = 0;
    if (serializeRuntimeEvent(type, device_id_, command_id, timestamp, 0, nullptr, event_scratch_,
                              sizeof(event_scratch_), size) == ESP_OK) {
        event_sink_.publish(event_scratch_, size);
    }
}

esp_err_t Executor::execute(const char *json, size_t size)
{
    char command_id[pixels_firmware::kUuidBytes + 1]{};
    if (pixels_firmware::extractCommandId(json, size, command_id) != ESP_OK) {
        return ESP_ERR_INVALID_ARG;
    }

    size_t replay_size = 0;
    if (pixels_firmware::replayTerminal(journal_, command_id, replay_scratch_, sizeof(replay_scratch_),
                                        replay_size) == ESP_OK) {
        event_sink_.publish(replay_scratch_, replay_size);
        return ESP_OK;
    }

    publishIntermediate(pixels_firmware::EventType::CommandReceived, command_id);

    RuntimeCommand command{};
    EnvelopeError envelope_error = EnvelopeError::None;
    PatchError patch_error = PatchError::None;
    if (parseSetRuntimeCommand(json, size, command, envelope_error, patch_error) != ESP_OK) {
        return storeAndPublishTerminal(pixels_firmware::EventType::CommandRejected, command_id, 0,
                                       kReasonPatchInvalid);
    }

    publishIntermediate(pixels_firmware::EventType::CommandAccepted, command_id);

    // Checked BEFORE base_revision (and before any mutation): a stale
    // command from a different boot/binding must never slip through on a
    // coincidentally-equal revision -- revision 0 repeats across every
    // reboot and is not an epoch. Missing guards were already rejected as
    // an invalid envelope above, so both fields are present here.
    if (std::strcmp(command.hardware_binding_id, hardware_binding_id_) != 0 ||
        command.base_boot_counter != boot_counter_) {
        return storeAndPublishTerminal(pixels_firmware::EventType::CommandFailed, command_id,
                                       command.runtime_revision, kReasonRuntimeBootMismatch);
    }

    if (command.base_revision != state_.revision()) {
        return storeAndPublishTerminal(pixels_firmware::EventType::CommandFailed, command_id,
                                       command.runtime_revision, kReasonBaseRevisionMismatch);
    }

    // RuntimeState::apply() only builds the candidate -- state_ is not
    // mutated yet, so a rejection or a compositor failure below leaves it
    // exactly as it was, and the next command may retry with this same
    // base_revision.
    RuntimeState candidate{};
    PatchError apply_error = PatchError::None;
    if (state_.apply(command.patch, command.runtime_revision, apply_error, candidate) != ESP_OK) {
        return storeAndPublishTerminal(pixels_firmware::EventType::CommandRejected, command_id,
                                       command.runtime_revision, kReasonPatchInvalid);
    }

    esp_pixels_composer::AtScene materialized{};
    candidate.materialize(compositor_.baseline(), materialized);
    if (compositor_.apply(materialized) != ESP_OK) {
        return storeAndPublishTerminal(pixels_firmware::EventType::CommandFailed, command_id,
                                       command.runtime_revision, kReasonActivationFailed);
    }

    // Promote only after the compositor confirms adoption -- never before.
    state_ = candidate;
    return storeAndPublishTerminal(pixels_firmware::EventType::CommandApplied, command_id,
                                   state_.revision(), nullptr);
}

} // namespace pixels_runtime
