#include <qcodex/localization/message.hpp>
// Read-only material packet addressing, color-bank views and technique state.
#include "material_packet.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <format>
#include <numeric>
#include <set>

namespace qcodex::asset_readers::ff25::native {
    diagnostics::Failure material_failure(const MaterialError &error) {
        if (const auto *failure = std::get_if<diagnostics::Failure>(&error)) {
            return *failure;
        }
        const auto &issue = std::get<MaterialInputError>(error);
        return {"material_contract_unsatisfied", issue.operation + ": " + issue.detail};
    }
    namespace {
        using namespace fastfile;
        MaterialInputError storage(const char *subject, localization::Text detail, const char *state) {
            const auto value = std::string_view(state) == "absent" ? MaterialStorage::absent
                : std::string_view(state) == "ambiguous"           ? MaterialStorage::ambiguous
                                                                   : MaterialStorage::unreadable;
            return {value == MaterialStorage::absent ? MaterialFailure::required_operand_missing
                                                     : MaterialFailure::unresolved_source,
                subject,
                std::move(detail),
                value};
        }
        MaterialInputError invalid(const char *subject, localization::Text detail) {
            return {MaterialFailure::invalid_operand, subject, std::move(detail)};
        }
        MaterialInputError unresolved(const char *subject, localization::Text detail) {
            return {MaterialFailure::unresolved_source, subject, std::move(detail)};
        }

        bool packet_u16(ByteSpan b, std::size_t at, std::uint16_t &operation_output, MaterialError &operation_failure) {
            if (at > b.size() || 2 > b.size() - at) {
                operation_failure = diagnostics::Failure{"invalid_content", "Native argument word exceeds its source"};
                return false;
            }
            operation_output = std::uint16_t(b[at]) | (std::uint16_t(b[at + 1]) << 8);
            return true;
        }
        template<class F> bool inspected(F &&read, PacketOperand &output, MaterialError &failure) {
            PacketValue result;
            MaterialError read_failure;
            if (read(result, read_failure)) {
                output = std::move(result);
                return true;
            }
            if (const auto *issue = std::get_if<MaterialInputError>(&read_failure)) {
                output = UnavailableOperand{"unavailable", issue->report()};
                return true;
            }
            failure = std::get<diagnostics::Failure>(read_failure);
            return false;
        }
        bool words(ByteSpan bytes, PacketValue &output, MaterialError &failure) {
            std::vector<std::uint32_t> result;
            for (std::size_t n = 0; n < bytes.size() / 4; ++n) {
                std::uint32_t word;
                if (diagnostics::Failure read_failure; !u32(bytes, n * 4, word, read_failure)) {
                    failure = read_failure;
                    return false;
                }
                result.push_back(word);
            }
            output.value = std::move(result);
            return true;
        }
    } // namespace
    MaterialInputError::MaterialInputError(
        MaterialFailure k, std::string s, localization::Text detail, std::optional<MaterialStorage> state)
        : detail(std::move(detail)), kind(k), operation(std::move(s)), storage(state) {}
    MaterialInputFailure MaterialInputError::report() const {
        constexpr const char *kinds[] = {"required_operand_missing",
            "unresolved_source",
            "invalid_operand",
            "unsupported_output_scope",
            "interface_mismatch"};
        constexpr const char *states[] = {"absent", "unreadable", "ambiguous"};
        return {kinds[static_cast<std::size_t>(kind)],
            operation,
            storage ? std::optional<std::string>{states[static_cast<std::size_t>(*storage)]} : std::nullopt,
            localization::render(detail)};
    }
    bool MaterialPacket::offsets(const char *subject,
        const std::vector<material_evidence::BindingOffset> *&output,
        MaterialError &failure) const {
        if (!raw.gpu_layout) {
            failure = unresolved(subject,
                localization::message("message.material-packet.native_packet_binding_offsets_are_unavailable"));
            return false;
        }
        output = &raw.gpu_layout->binding_offsets;
        return true;
    }
    MaterialPacket MaterialPacket::program_inputs(
        const material_evidence::MaterialSnapshot &raw, std::size_t image_count) {
        MaterialPacket packet(raw, image_count);
        const auto &layout = raw.gpu_layout;
        if (!layout || layout->matches_header != true || layout->prefix_constants_offset != 40u || !raw.preview_request) {
            return packet;
        }
        const auto textures = layout->prefix_textures_offset;
        const auto first_layer = layout->first_layer_offset;
        const auto has_constant = [&](std::uint8_t resource, std::uint64_t offset) {
            return std::ranges::count_if(layout->binding_offsets, [&](const auto &field) {
                return field.kind == "constant" && field.resource == resource && field.offset == offset;
            }) == 1;
        };
        const auto world_layers = layout->layer_count;
        if (is_reference_world_surface_draw_request(*raw.preview_request) && textures == 88u && first_layer == 100u &&
            layout->layer_stride == 204u && (world_layers == 2u || world_layers == 3u) &&
            raw.gpu.layer_count == world_layers && raw.gpu.constant_binding_count == 3u + 10u * world_layers &&
            raw.gpu.texture_binding_count == 3u + 11u * world_layers && has_constant(8u, 40u) &&
            has_constant(36u, 56u) && has_constant(84u, 72u)) {
            const material_evidence::Technique *colour = nullptr;
            std::optional<std::string> pixel;
            MaterialError source_failure;
            if (material_technique(raw, 4u, colour, source_failure) &&
                material_shader_key(colour, "ps", pixel, source_failure) &&
                pixel == (world_layers == 2u ? "59362b94313f47fa" : "195c3ae805550e50")) {
                // PS5936 %316–319 和 PS195C 均从 100 + 204 * layer 读取层控制字。
                // PS5936 %484–490 读取两个 half 缩放，%494–498 读取独立角度。
                constexpr std::array layer_ids{0u, 1u, 2u};
                constexpr std::array rows{0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};
                const auto layers = std::span(layer_ids).first(world_layers);
                packet.relocated_world_layer_constants = std::ranges::all_of(layers, [&](auto layer) {
                    const auto resource = 86u + 11u * layer;
                    const auto offset = first_layer + 204u * layer;
                    // 角度行在编号上留有一位间隔，物理位置紧跟前九行。
                    return has_constant(static_cast<std::uint8_t>(resource + 10u), offset + 144u) &&
                        std::ranges::all_of(rows, [&](auto row) {
                            return has_constant(static_cast<std::uint8_t>(resource + row), offset + 16u * row);
                        });
                });
            }
        }
        if (!is_ordinary_model_draw_request(*raw.preview_request)) {
            return packet;
        }
        // 眼部的原生短层只保留两个常量。封包在 +0xac 和 +0xbc 分别登记 R86 与 R88。
        if (textures == 136u && first_layer == 172u && layout->layer_stride == 76u && layout->layer_count == 1u) {
            packet.relocated_eye_constants = has_constant(43u, 72u) && has_constant(44u, 88u) &&
                has_constant(45u, 104u) && has_constant(78u, 120u) && has_constant(86u, 172u) && has_constant(88u, 188u);
            return packet;
        }
        // 方向双组和长前缀的一至双层变体均从原 R86 开始，贴图编号各自保留。
        const bool extended_stride208 = layout->layer_stride == 208u &&
            ((first_layer == 156u && textures == 120u && layout->layer_count == 2u) ||
                (first_layer == 252u && textures == 216u && (layout->layer_count == 1u || layout->layer_count == 2u)));
        const bool layered = layout->layer_stride == 204u ||
            (first_layer == 172u && layout->layer_stride == 208u) || extended_stride208;
        const bool prefix_with_r36 = (textures == 88u || textures == 184u) && layout->layer_stride == 204u;
        const bool prefix_with_r83 = textures == 120u && first_layer == 164u && layout->layer_stride == 204u &&
            has_constant(78u, 72u);
        const bool nine_prefix_textures = first_layer == textures + 36u &&
            (prefix_with_r36 || textures == 104u || textures == 136u || textures == 168u ||
                textures == 200u || extended_stride208);
        const bool has_extended_texture_prefix = layered && first_layer == textures + 40u &&
            ((first_layer == 160u && layout->layer_count == 2u) ||
                (first_layer == 192u && layout->layer_count == 3u)) &&
            has_constant(25u, 56u) && has_constant(36u, 72u);
        if (layered && (prefix_with_r83 || nine_prefix_textures || has_extended_texture_prefix)) {
            // 首层原生 R86 从实际层起点读取。PS02b8 和 PS0612 用 R86.z 的两个 binary16 缩放 UV，
            // 并从各层 +144 的 R96.x 高半字取原角度。前缀按实际 R36/R83/R78 和 R84 绑定验证。
            const std::uint8_t preceding_resource = prefix_with_r36 ? 36u : prefix_with_r83 ? 83u : 78u;
            packet.relocated_model_constants = has_constant(preceding_resource, textures - 32u) &&
                has_constant(84u, textures - 16u) && has_constant(86u, first_layer);
        }
        return packet;
    }

    std::uint8_t MaterialPacket::native_constant(std::uint8_t resource) const {
        // 已归一化的四层模型继续按每层跨度 11 读取原常量，最后一层角度为原 R129。
        const auto last_model_layer_constant = raw.gpu_layout && raw.gpu_layout->layer_count == 4u ? 128u : 117u;
        const bool model = relocated_model_constants &&
            (resource == 77u || resource == 83u || (resource >= 85u && resource <= last_model_layer_constant));
        const bool world = relocated_world_layer_constants && resource >= 85u && resource <= 117u;
        const bool eye = relocated_eye_constants && (resource == 77u || resource == 85u || resource == 87u);
        if (model || world || eye) {
            return static_cast<std::uint8_t>(resource + 1u);
        }
        return resource;
    }

    bool MaterialPacket::binding(const char *kind,
        std::uint8_t resource,
        std::optional<std::uint32_t> offset,
        std::size_t &output,
        MaterialError &failure) const {
        const bool is_constant = std::string_view(kind) == "constant";
        if (is_constant) {
            resource = native_constant(resource);
        }
        const auto subject = is_constant ? "constant_lookup" : "texture_lookup";
        const auto count = is_constant ? raw.constant_bindings.size() : raw.texture_bindings.size();
        const auto declared = is_constant ? raw.gpu.constant_binding_count : raw.gpu.texture_binding_count;
        if (count != declared) {
            failure = unresolved(subject,
                localization::message(
                    "message.material-packet.native_binding_array_does_not_match_its_inspected_count"));
            return false;
        }
        const auto resource_at = [&](std::size_t index) {
            return is_constant ? raw.constant_bindings[index].resource : raw.texture_bindings[index].resource;
        };
        std::optional<std::size_t> chosen;
        const auto accept = [&](std::size_t index) {
            if (chosen) {
                failure = storage(subject,
                    localization::message("message.material-packet.multiple_current_bindings_select_this_operand"),
                    "ambiguous");
                return false;
            }
            chosen = index;
            return true;
        };
        if (offset) {
            const std::vector<material_evidence::BindingOffset> *fields;
            if (!offsets(subject, fields, failure)) {
                return false;
            }
            for (const auto &field : *fields) {
                if (field.kind == kind && field.resource == resource && field.offset == *offset &&
                    !accept(field.binding_index)) {
                    return false;
                }
            }
        } else {
            for (std::size_t n = 0; n < count; ++n) {
                if (resource_at(n) == resource && !accept(n)) {
                    return false;
                }
            }
        }
        if (!chosen) {
            failure = storage(subject,
                localization::message("message.material-packet.no_binding_for_resource", {kind, resource}),
                "absent");
            return false;
        }
        if (*chosen >= count || resource_at(*chosen) != resource) {
            failure = invalid(
                subject, localization::message("message.material-packet.native_offset_and_current_binding_disagree"));
            return false;
        }
        output = *chosen;
        return true;
    }
    bool MaterialPacket::constant_value(
        std::size_t index, const char *operation, ByteSpan &output, MaterialError &failure) const {
        if (index >= raw.constant_bindings.size()) {
            failure = diagnostics::Failure{"invalid_content", "Native constant binding index is out of range"};
            return false;
        }
        const auto &item = raw.constant_bindings[index];
        const auto slot = item.value_slot;
        if (item.diagnostic || item.value != slot || slot >= raw.constant_values.size()) {
            failure = storage(operation,
                localization::message("message.material-packet.current_binding_has_no_readable_file_value"),
                "unreadable");
            return false;
        }
        const auto &value = raw.constant_values[slot];
        if (value.index != slot || value.bytes.bytes.size() != 16) {
            failure = storage(operation,
                localization::message("message.material-packet.current_value_slot_is_not_a_16_byte_constant"),
                "unreadable");
            return false;
        }
        output = value.bytes.bytes;
        return true;
    }
    bool MaterialPacket::file_constant(std::uint8_t resource, ByteSpan &output, MaterialError &failure) const {
        std::size_t index;
        if (!binding("constant", resource, {}, index, failure)) {
            return false;
        }
        return constant_value(index, "file_constant_lookup", output, failure);
    }
    bool MaterialPacket::file_constant(
        std::uint8_t resource, ByteSpan &output, MaterialError &failure, std::uint32_t offset) const {
        std::size_t index;
        if (!binding("constant", resource, offset, index, failure)) {
            return false;
        }
        return constant_value(index, "file_constant_lookup", output, failure);
    }
    bool MaterialPacket::runtime_constant(
        std::uint8_t resource, std::uint32_t offset, ByteSpan &output, MaterialError &failure) const {
        std::size_t index;
        if (!binding("constant", resource, offset, index, failure)) {
            return false;
        }
        const std::vector<material_evidence::BindingOffset> *fields;
        if (!offsets("runtime_constant_lookup", fields, failure)) {
            return false;
        }
        for (const auto &field : *fields) {
            if (field.kind == "constant" && field.binding_index == index && field.lane3_override) {
                failure = unresolved("runtime_constant_lookup",
                    localization::message(
                        "message.material-packet.live_lane_override_has_no_supplied_runtime_producer"));
                return false;
            }
        }
        return constant_value(index, "runtime_constant_lookup", output, failure);
    }
    bool MaterialPacket::texture(std::uint8_t resource,
        std::uint32_t &output,
        MaterialError &failure,
        std::optional<std::uint32_t> offset) const {
        std::size_t index;
        if (!binding("texture", resource, offset, index, failure)) {
            return false;
        }
        const auto &item = raw.texture_bindings[index];
        const auto slot_index = item.image_slot;
        if (slot_index >= raw.slots.size()) {
            failure = invalid(
                "texture_lookup", localization::message("message.material-packet.native_image_slot_is_out_of_range"));
            return false;
        }
        const auto &slot = raw.slots[slot_index];
        if (slot.source_state == "known_null") {
            failure = storage("texture_lookup",
                localization::message("message.material-packet.native_image_reference_is_null"),
                "absent");
            return false;
        }
        if (slot.source_state == "unresolved") {
            const auto reason = slot.diagnostic ? std::format("{}: {}", slot.diagnostic->code, slot.diagnostic->message)
                                                : std::string{"Native image reference is unresolved"};
            failure = storage("texture_lookup",
                std::format(
                    "Material {} texture resource {} image slot {}: {}", raw.logical_key, resource, slot_index, reason),
                slot.diagnostic && slot.diagnostic->code == "ambiguous_dependency" ? "ambiguous" : "unreadable");
            return false;
        }
        if (!item.image) {
            failure = storage("texture_lookup",
                localization::message("message.material-packet.current_binding_has_no_image_reference"),
                "unreadable");
            return false;
        }
        if (slot.image != item.image || *item.image >= image_count) {
            failure = invalid("texture_lookup",
                localization::message(
                    "message.material-packet.resolved_image_reference_is_inconsistent_with_the_document"));
            return false;
        }
        output = *item.image;
        return true;
    }
    bool MaterialPacket::scoped_offset(const char *kind,
        std::uint8_t resource,
        std::optional<std::uint32_t> layer,
        std::uint32_t &output,
        MaterialError &failure) const {
        const bool is_constant = std::string_view(kind) == "constant";
        const auto subject = is_constant ? "constant_lookup" : "texture_lookup";
        if (is_constant) {
            resource = native_constant(resource);
        }
        const std::vector<material_evidence::BindingOffset> *fields;
        if (!offsets(subject, fields, failure)) {
            return false;
        }
        const auto &layout = *raw.gpu_layout;
        if (layer && *layer >= layout.layer_count) {
            failure = invalid(subject,
                localization::message(
                    "message.material-packet.operand_request_is_outside_the_checked_packet_layer_range"));
            return false;
        }
        const auto start =
            layer ? layout.first_layer_offset + *layer * layout.layer_stride : layout.prefix_constants_offset;
        const auto end = layer ? start + layout.layer_stride : layout.first_layer_offset;
        std::optional<std::uint32_t> chosen;
        for (const auto &field : *fields) {
            if (field.offset > UINT32_MAX) {
                failure = diagnostics::Failure{"invalid_content", "Native packet offset exceeds uint32 range"};
                return false;
            }
            if (field.kind == kind && field.resource == resource && field.offset >= start && field.offset < end) {
                if (chosen) {
                    failure = storage(subject,
                        localization::message(
                            "message.material-packet.multiple_bindings_in_the_current_packet_section"),
                        "ambiguous");
                    return false;
                }
                chosen = static_cast<std::uint32_t>(field.offset);
            }
        }
        if (!chosen) {
            failure = storage(subject,
                localization::message("message.material-packet.no_operand_in_the_current_packet_section"),
                "absent");
            return false;
        }
        output = *chosen;
        return true;
    }
    bool MaterialPacket::scoped_constant(
        std::uint8_t resource, std::optional<std::uint32_t> layer, ByteSpan &output, MaterialError &failure) const {
        std::uint32_t offset;
        if (!scoped_offset("constant", resource, layer, offset, failure)) {
            return false;
        }
        return file_constant(resource, output, failure, offset);
    }
    bool MaterialPacket::scoped_texture(std::uint8_t resource,
        std::optional<std::uint32_t> layer,
        std::uint32_t &output,
        MaterialError &failure) const {
        std::uint32_t offset;
        if (!scoped_offset("texture", resource, layer, offset, failure)) {
            return false;
        }
        return texture(resource, output, failure, offset);
    }
    bool MaterialPacket::find_constant(std::uint8_t resource,
        std::optional<ByteSpan> &output,
        MaterialError &failure,
        std::optional<std::uint32_t> offset) const {
        resource = native_constant(resource);
        const auto &bindings = raw.constant_bindings;
        std::optional<std::size_t> index;
        if (offset) {
            if (raw.gpu_layout) {
                for (const auto &field : raw.gpu_layout->binding_offsets) {
                    if (field.kind == "constant" && field.resource == resource && field.offset == *offset &&
                        !field.lane3_override) {
                        index = field.binding_index;
                        break;
                    }
                }
            }
        } else {
            for (std::size_t n = 0; n < bindings.size(); ++n) {
                if (bindings[n].resource == resource) {
                    index = n;
                    break;
                }
            }
        }
        if (!index || *index >= bindings.size()) {
            output.reset();
            return true;
        }
        const auto &item = bindings[*index];
        const auto slot = item.value_slot;
        if (item.resource != resource || item.diagnostic || item.value != slot || slot >= raw.constant_values.size()) {
            output.reset();
            return true;
        }
        const auto &value = raw.constant_values[slot];
        if (value.index != slot || value.bytes.bytes.size() != 16) {
            output.reset();
            return true;
        }
        output = ByteSpan(value.bytes.bytes);
        return true;
    }
    bool MaterialPacket::find_texture(std::uint8_t resource,
        std::optional<std::uint32_t> &output,
        MaterialError &failure,
        std::optional<std::uint32_t> offset) const {
        const auto &bindings = raw.texture_bindings;
        std::optional<std::size_t> index;
        if (offset) {
            if (raw.gpu_layout) {
                for (const auto &field : raw.gpu_layout->binding_offsets) {
                    if (field.kind == "texture" && field.resource == resource && field.offset == *offset) {
                        index = field.binding_index;
                        break;
                    }
                }
            }
        } else {
            for (std::size_t n = 0; n < bindings.size(); ++n) {
                if (bindings[n].resource == resource) {
                    index = n;
                    break;
                }
            }
        }
        if (!index || *index >= bindings.size()) {
            output.reset();
            return true;
        }
        const auto &item = bindings[*index];
        if (item.resource != resource || item.diagnostic || !item.image) {
            output.reset();
            return true;
        }
        output = *item.image < image_count ? item.image : std::nullopt;
        return true;
    }
    bool MaterialPacket::validate_record(MaterialError &failure) const {
        const auto invalid_record = [&](const char *message) {
            failure = invalid("native_packet", localization::message(message));
            return false;
        };
        if (!raw.gpu_layout) {
            failure = unresolved("native_packet",
                localization::message("message.material-packet.native_gpu_record_header_agreement_is_unavailable"));
            return false;
        }
        const auto &gpu = raw.gpu;
        const auto &layout = *raw.gpu_layout;
        const auto &constants = raw.constant_bindings;
        const auto &textures = raw.texture_bindings;
        const auto &values = raw.constant_values;
        const auto &slots = raw.slots;
        if (layout.layer_count != gpu.layer_count || constants.size() != gpu.constant_binding_count ||
            textures.size() != gpu.texture_binding_count || values.size() != gpu.constant_value_count ||
            slots.size() != gpu.image_count) {
            return invalid_record("message.material-packet.native_packet_counts_layout_or_header_are_inconsistent");
        }
        for (const auto &slot : slots) {
            if ((slot.source_state == "resolved" && (!slot.image || *slot.image >= image_count)) ||
                ((slot.source_state == "known_null" || slot.source_state == "unresolved") && slot.image)) {
                return invalid_record(
                    "message.material-packet.native_image_source_state_contradicts_its_resolved_reference");
            }
        }
        for (std::size_t n = 0; n < values.size(); ++n) {
            if (values[n].index != n || values[n].bytes.bytes.size() != 16) {
                return invalid_record("message.material-packet.constant_values_are_not_consecutive_16_byte_records");
            }
        }
        for (const auto &item : constants) {
            const auto slot = item.value_slot;
            if ((slot >= values.size() && (!item.diagnostic || item.value)) ||
                (item.value && (*item.value >= values.size() || *item.value != slot))) {
                return invalid_record(
                    "message.material-packet.native_constant_binding_has_an_inconsistent_value_reference");
            }
        }
        for (const auto &item : textures) {
            const auto slot = item.image_slot;
            if (slot >= slots.size()) {
                if (!item.diagnostic || item.image) {
                    return invalid_record("message.material-packet.native_image_slot_is_invalid");
                }
                continue;
            }
            if ((item.image && *item.image >= image_count) || (!item.diagnostic && item.image != slots[slot].image)) {
                return invalid_record("message.material-packet.native_texture_binding_and_image_slot_disagree");
            }
        }
        const auto c = constants.size(), t = textures.size();
        const std::uint64_t layers = gpu.layer_count, cl = gpu.layer_constant_binding_count,
                            tl = gpu.layer_texture_binding_count;
        if (layers * cl > c || layers * tl > t) {
            return invalid_record("message.material-packet.negative_packet_prefix_count");
        }
        const auto pc = c - layers * cl, pt = t - layers * tl;
        const auto first = 40 + 16 * pc + 4 * pt, stride = 16 * cl + 4 * tl;
        if (layout.total_bytes != 40 + 16 * c + 4 * t || layout.layer_count != layers ||
            layout.prefix_constants_offset != 40 || layout.prefix_textures_offset != 40 + 16 * pc ||
            layout.first_layer_offset != first || layout.layer_stride != stride) {
            return invalid_record("message.material-packet.native_packet_layout_differs_from_its_binding_counts");
        }
        const auto &fields = layout.binding_offsets;
        if (fields.size() != c + t) {
            return invalid_record("message.material-packet.native_binding_offset_count_differs_from_its_arrays");
        }
        std::set<std::pair<std::string, std::size_t>> seen;
        for (const auto &field : fields) {
            const auto &kind = field.kind;
            const auto index = field.binding_index;
            if (!seen.emplace(kind, index).second) {
                failure = storage("native_binding_offsets",
                    localization::message("message.material-packet.duplicate_physical_binding_address"),
                    "ambiguous");
                return false;
            }
            std::uint64_t expected = 0;
            if (kind == "constant") {
                if (index >= c || constants[index].resource != field.resource ||
                    bool(field.lane3_override) != (index < pc && field.resource == 37)) {
                    return invalid_record(
                        "message.material-packet.constant_offset_resource_or_lane_override_scope_is_inconsistent");
                }
                if (index < pc) {
                    expected = 40 + 16 * index;
                } else {
                    if (!cl) {
                        return invalid_record("message.material-packet.zero_layer_constant_stride");
                    }
                    const auto within = index - pc;
                    expected = first + within / cl * stride + 16 * (within % cl);
                }
            } else if (kind == "texture") {
                if (index >= t || textures[index].resource != field.resource || field.lane3_override) {
                    return invalid_record(
                        "message.material-packet.texture_offset_resource_or_lane_override_scope_is_inconsistent");
                }
                if (index < pt) {
                    expected = 40 + 16 * pc + 4 * index;
                } else {
                    if (!tl) {
                        return invalid_record("message.material-packet.zero_layer_texture_stride");
                    }
                    const auto within = index - pt;
                    expected = first + within / tl * stride + 16 * cl + 4 * (within % tl);
                }
            } else {
                return invalid_record("message.material-packet.unknown_native_binding_kind");
            }
            if (field.offset != expected) {
                return invalid_record("message.material-packet.native_binding_offset_differs_from_current_pack_order");
            }
        }
        return true;
    }
    bool MaterialPacket::inspect(PacketInspection &output, MaterialError &failure) const {
        PacketInspection result;
        std::set<std::pair<std::string, std::uint8_t>> resources;
        for (const auto &item : raw.constant_bindings) {
            resources.emplace("constant", item.resource);
        }
        for (const auto &item : raw.texture_bindings) {
            resources.emplace("texture", item.resource);
        }
        for (const auto &[kind, resource] : resources) {
            PacketUnscopedRead item{kind, resource, {}};
            PacketOperand value;
            if (kind == "constant") {
                if (!inspected([&](PacketValue &value, MaterialError &failure) {
                    ByteSpan bytes;
                    if (!file_constant(resource, bytes, failure)) {
                        return false;
                    }
                    return words(bytes, value, failure);
                }, value, failure)) {
                    return false;
                }
            } else {
                if (!inspected([&](PacketValue &value, MaterialError &failure) {
                    std::uint32_t image;
                    if (!texture(resource, image, failure)) {
                        return false;
                    }
                    value.value = image;
                    return true;
                }, value, failure)) {
                    return false;
                }
            }
            item.unscoped = std::move(value);
            result.push_back(std::move(item));
        }
        if (raw.gpu_layout) {
            const auto &layout = *raw.gpu_layout;
            if (layout.first_layer_offset > UINT32_MAX || layout.layer_stride > UINT32_MAX) {
                failure =
                    diagnostics::Failure{"invalid_content", "Native packet inspection layout exceeds uint32 range"};
                return false;
            }
            for (const auto &field : layout.binding_offsets) {
                if (field.offset > UINT32_MAX) {
                    failure =
                        diagnostics::Failure{"invalid_content", "Native packet inspection offset exceeds uint32 range"};
                    return false;
                }
                const auto offset = static_cast<std::uint32_t>(field.offset),
                           first = static_cast<std::uint32_t>(layout.first_layer_offset),
                           stride = static_cast<std::uint32_t>(layout.layer_stride);
                const auto layer = offset >= first && stride ? std::optional{(offset - first) / stride} : std::nullopt;
                const auto resource = field.resource;
                const auto &kind = field.kind;
                if (kind == "constant") {
                    PacketConstantRead item{kind, resource, offset, layer, field.binding_index, {}, {}, {}};
                    PacketOperand file, runtime, scoped;
                    if (!inspected(
                            [&](PacketValue &value, MaterialError &failure) {
                        ByteSpan bytes;
                        if (!file_constant(resource, bytes, failure, offset)) {
                            return false;
                        }
                        return words(bytes, value, failure);
                    }, file, failure) ||
                        !inspected(
                            [&](PacketValue &value, MaterialError &failure) {
                        ByteSpan bytes;
                        if (!runtime_constant(resource, offset, bytes, failure)) {
                            return false;
                        }
                        return words(bytes, value, failure);
                    }, runtime, failure) ||
                        !inspected([&](PacketValue &value, MaterialError &failure) {
                        ByteSpan bytes;
                        if (!scoped_constant(resource, layer, bytes, failure)) {
                            return false;
                        }
                        return words(bytes, value, failure);
                    }, scoped, failure)) {
                        return false;
                    }
                    item.file = std::move(file);
                    item.runtime = std::move(runtime);
                    item.scoped = std::move(scoped);
                    result.push_back(std::move(item));
                } else {
                    PacketTextureRead item{kind, resource, offset, layer, field.binding_index, {}, {}};
                    PacketOperand file, scoped;
                    if (!inspected(
                            [&](PacketValue &value, MaterialError &failure) {
                        std::uint32_t image;
                        if (!texture(resource, image, failure, offset)) {
                            return false;
                        }
                        value.value = image;
                        return true;
                    }, file, failure) ||
                        !inspected([&](PacketValue &value, MaterialError &failure) {
                        std::uint32_t image;
                        if (!scoped_texture(resource, layer, image, failure)) {
                            return false;
                        }
                        value.value = image;
                        return true;
                    }, scoped, failure)) {
                        return false;
                    }
                    item.file = std::move(file);
                    item.scoped = std::move(scoped);
                    result.push_back(std::move(item));
                }
            }
        }
        output = std::move(result);
        return true;
    }
    namespace {
        using material_evidence::MaterialSnapshot;
        using material_evidence::Technique;
        using material_evidence::Techset;
        std::optional<std::uint32_t> technique_index(const Techset &snapshot, std::uint64_t bit) {
            const auto word = bit >> 6;
            if (word >= snapshot.masks.size()) {
                return {};
            }
            const auto mask = snapshot.masks[word], position = bit & 63;
            if (!(mask & (std::uint64_t{1} << position))) {
                return {};
            }
            std::uint32_t index = std::popcount(mask & ((std::uint64_t{1} << position) - 1));
            for (std::size_t n = 0; n < word; ++n) {
                index += std::popcount(snapshot.masks[n]);
            }
            return index;
        }
        const Techset *verified_snapshot(const MaterialSnapshot &raw) {
            if (!raw.techset || raw.techset->empty() || !raw.techset_snapshot ||
                raw.techset_snapshot->key != raw.techset) {
                return nullptr;
            }
            return &*raw.techset_snapshot;
        }
        const Technique *technique(const Techset &snapshot, std::optional<std::uint32_t> index) {
            if (!index || *index >= snapshot.techniques.size() || !snapshot.techniques[*index]) {
                return nullptr;
            }
            return &*snapshot.techniques[*index];
        }
        std::optional<std::string> shader_native_key(const Technique *selected, const char *stage) {
            std::optional<std::string> key;
            if (!selected) {
                return {};
            }
            for (const auto &shader : selected->shaders) {
                if (shader && shader->stage == stage && !shader->key.empty() && shader->key != "0000000000000000") {
                    if (key) {
                        return {};
                    }
                    key = shader->key;
                }
            }
            return key;
        }
        bool pass_state(const Technique &technique, NativePassState &output, MaterialError &failure) {
            constexpr std::array<std::uint32_t, 16> src{2, 1, 3, 4, 5, 6, 7, 8, 9, 10, 16, 17, 18, 19, 0, 0},
                dst{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 16, 17, 18, 19, 0, 0};
            constexpr std::array<std::uint32_t, 16> asrc{2, 1, 5, 6, 5, 6, 7, 8, 7, 8, 18, 19, 18, 19, 0, 0},
                adst{1, 2, 5, 6, 5, 6, 7, 8, 7, 8, 18, 19, 18, 19, 1, 3};
            constexpr std::array<std::uint32_t, 8> op{1, 2, 3, 4, 5, 0, 0, 0};
            constexpr std::array<std::uint32_t, 4> cull{1, 3, 2, 0};
            // 当前原生 PSO owner08304EA0 的 CAE9450/CAE9460/CAE9480 表。
            constexpr std::array depth_comparison{material::Compare::always,
                material::Compare::greater,
                material::Compare::equal,
                material::Compare::greater_equal};
            constexpr std::array stencil_comparison{material::Compare::always,
                material::Compare::never,
                material::Compare::less,
                material::Compare::equal,
                material::Compare::less_equal,
                material::Compare::greater,
                material::Compare::not_equal,
                material::Compare::greater_equal};
            constexpr std::array stencil_operation{material::StencilOp::keep,
                material::StencilOp::zero,
                material::StencilOp::replace,
                material::StencilOp::increment_clamp,
                material::StencilOp::decrement_clamp,
                material::StencilOp::invert,
                material::StencilOp::increment_wrap,
                material::StencilOp::decrement_wrap};
            const ByteSpan header = technique.header.bytes;
            const auto layout = technique.source_layout.value_or(material_evidence::TechniqueCoordinates{});
            if (header.size() < sizeof(std::uint64_t) ||
                std::max({layout.raster, layout.blend_low, layout.blend_high}) >
                    header.size() - sizeof(std::uint64_t)) {
                failure = unresolved("native_pass_state",
                    localization::message("message.material-packet.technique_header_fields_are_unavailable"));
                return false;
            }
            std::uint64_t raster, lo, hi;
            if (diagnostics::Failure read_failure; !u64(header, layout.raster, raster, read_failure) ||
                !u64(header, layout.blend_low, lo, read_failure) || !u64(header, layout.blend_high, hi, read_failure)) {
                failure = read_failure;
                return false;
            }
            const auto field = (std::array{lo, lo >> 26, hi, hi >> 26}[(lo >> 52) & 3]) & 0x3ffffff;
            const std::array color{src[field & 15], dst[(field >> 4) & 15], op[(field >> 8) & 7]};
            const std::array alpha{asrc[(field >> 11) & 15], adst[(field >> 15) & 15], op[(field >> 19) & 7]};
            NativePassState result;
            if (!(field & 0x3fffff)) {
                result.blend = "opaque";
            } else if (color == std::array<std::uint32_t, 3>{2, 2, 1}) {
                result.blend = "additive";
            } else if (color == std::array<std::uint32_t, 3>{5, 6, 1}) {
                result.blend = "translucent";
            } else if (color == std::array<std::uint32_t, 3>{2, 6, 1}) {
                result.blend = "premultiplied";
            } else if (color == std::array<std::uint32_t, 3>{2, 1, 1}) {
                result.blend = "opaque";
            }
            if (!result.blend) {
                result.failures.push_back(MaterialInputError(MaterialFailure::unsupported_output_scope,
                    "native_blend_output",
                    localization::message("message.material-packet.rt0_colour_blend_has_no_shared_instance_mode"))
                        .report());
            }
            const auto mode = cull[raster & 3];
            if (mode == 1 || mode == 3) {
                result.two_sided = mode == 1;
            } else {
                result.failures.push_back(MaterialInputError(MaterialFailure::unsupported_output_scope,
                    "native_raster_output",
                    localization::message("message.material-packet.native_cull_mode_has_no_shared_instance_equivalent"))
                        .report());
            }
            result.depth_write = bool(raster & 0x100);
            result.depth_test = bool(raster & 0x700);
            result.depth_stencil = {result.depth_test, result.depth_write, depth_comparison[(raster >> 9) & 3], {}};
            if ((raster & 0x7fffff800ull) != 0) {
                result.depth_stencil.stencil = material::StencilState{static_cast<std::uint32_t>((raster >> 48) & 255),
                    static_cast<std::uint32_t>((raster >> 56) & 255),
                    {stencil_comparison[(raster >> 20) & 7],
                        stencil_operation[(raster >> 14) & 7],
                        stencil_operation[(raster >> 17) & 7],
                        stencil_operation[(raster >> 11) & 7]},
                    {stencil_comparison[(raster >> 32) & 7],
                        stencil_operation[(raster >> 26) & 7],
                        stencil_operation[(raster >> 29) & 7],
                        stencil_operation[(raster >> 23) & 7]}};
            }
            result.rt0 = {color, alpha, (~field >> 22) & 15, !(hi & (std::uint64_t{1} << 57))};
            output = std::move(result);
            return true;
        }
        bool arguments(const Technique &technique, NativePassArguments &output, MaterialError &failure) {
            const ByteSpan header = technique.header.bytes;
            if (header.size() < 0x9f) {
                failure = unresolved("native_packet",
                    localization::message("message.material-packet.native_argument_groups_are_unavailable"));
                return false;
            }
            const material_evidence::TechniqueArray *table = nullptr;
            for (const auto &array : technique.arrays) {
                if (array.offset == 128) {
                    if (table) {
                        failure = storage("native_argument_table",
                            localization::message("message.material-packet.multiple_technique_argument_tables"),
                            "ambiguous");
                        return false;
                    }
                    table = &array;
                }
            }
            if (!table) {
                failure = unresolved("native_packet",
                    localization::message("message.material-packet.native_technique_argument_table_is_unavailable"));
                return false;
            }
            const auto count = table->count;
            const ByteSpan data = table->bytes.bytes;
            if (table->stride != 8 || count != header[0x9e] ||
                std::accumulate(header.begin() + 0x99, header.begin() + 0x9e, std::size_t{}) != count ||
                data.size() != count * 8) {
                failure = invalid("native_packet",
                    localization::message(
                        "message.material-packet.native_argument_table_shape_and_header_counts_differ"));
                return false;
            }
            NativePassArguments result;
            for (std::size_t n = 0; n < count; ++n) {
                const auto row = data.subspan(n * 8, 8);
                std::uint16_t destination, source;
                if (!packet_u16(row, 2, destination, failure) || !packet_u16(row, 4, source, failure)) {
                    return false;
                }
                result.push_back({row[0], row[1], destination, source, {row[6], row[7]}});
            }
            output = std::move(result);
            return true;
        }
        /** @brief 检查一个实际 mask 位的程序和参数，不搜索其它技术作替代。 */
        bool inspect_colour_candidate(const Techset &snapshot,
            std::uint64_t bit,
            std::uint32_t index,
            ColourCandidate &output,
            MaterialError &failure) {
            const auto *selected = technique(snapshot, index);
            ColourCandidate candidate{
                bit, index, selected != nullptr, shader_native_key(selected, "vs"), shader_native_key(selected, "ps"), {}, {}};
            if (selected) {
                NativePassState state;
                MaterialError state_failure;
                if (pass_state(*selected, state, state_failure)) {
                    candidate.pass_state = InspectedPassState{"present", std::move(state)};
                } else if (const auto *issue = std::get_if<MaterialInputError>(&state_failure)) {
                    candidate.pass_state = UnavailableOperand{"unavailable", issue->report()};
                } else {
                    failure = std::get<diagnostics::Failure>(state_failure);
                    return false;
                }
                NativePassArguments rows;
                MaterialError rows_failure;
                if (arguments(*selected, rows, rows_failure)) {
                    candidate.arguments = InspectedPassArguments{"present", std::move(rows)};
                } else if (const auto *issue = std::get_if<MaterialInputError>(&rows_failure)) {
                    candidate.arguments = UnavailableOperand{"unavailable", issue->report()};
                } else {
                    failure = std::get<diagnostics::Failure>(rows_failure);
                    return false;
                }
            }
            output = std::move(candidate);
            return true;
        }
    }
    bool inspect_material_techniques(
        const MaterialSnapshot &material, ColourTechniques &output, MaterialError &failure) {
        ColourTechniques result;
        const auto *snapshot = verified_snapshot(material);
        if (snapshot) {
            result.prepass_compact_index = technique_index(*snapshot, 0);
            result.prepass_ps = shader_native_key(technique(*snapshot, result.prepass_compact_index), "ps");
            // 离线快照没有运行时 bank / request，不能从其他来源的步长推导它们。
            // 按本 techset 完整 mask 的实际位序检查；本机程序仍须独立核验精确 PS/VS 与输入。
            for (std::size_t word = 0; word < snapshot->masks.size(); ++word) {
                auto remaining = snapshot->masks[word];
                while (remaining) {
                    const auto position = std::countr_zero(remaining);
                    remaining &= remaining - 1;
                    const auto bit = word * std::uint64_t{64} + position;
                    const auto index = technique_index(*snapshot, bit);
                    if (!index) {
                        continue;
                    }
                    ColourCandidate candidate;
                    if (!inspect_colour_candidate(*snapshot, bit, *index, candidate, failure)) {
                        return false;
                    }
                    result.candidates.push_back(std::move(candidate));
                }
            }
        }
        output = std::move(result);
        return true;
    }
    bool valid_optical_reference(const material_evidence::PreviewOpticalReference &reference) {
        return reference.policy == "ff25.qcodex.file-optical-reference/1" &&
            std::isfinite(reference.depth_units_scale) && reference.depth_units_scale > 0 &&
            std::ranges::all_of(reference.log_depth_abc,
                [](float value) {
            return std::isfinite(value);
        }) &&
            reference.log_depth_abc[0] >= 0 && reference.log_depth_abc[1] > 0 && reference.log_depth_abc[2] > 0;
    }
    namespace {
        /// @brief 工作台普通模型与武器使用同一份参考深度编码；只由实际请求调用方发布。
        material_evidence::PreviewOpticalReference model_optical_reference() {
            return {"ff25.qcodex.file-optical-reference/1", 1.0f, {1.0f, 1.0f, 0.125f}};
        }
    }
    bool model_reference_material_request(asset::ProviderPayload &output, diagnostics::Failure &failure) {
        const material_evidence::ModelReferenceMaterialRequest request{
            {"ff25.qcodex.reference-emission-gains/1", 1.0f, 1.0f}, model_optical_reference()};
        std::string bytes;
        constexpr glz::opts options{.format = glz::CBOR, .skip_null_members = false};
        if (const auto error = glz::write<options>(request, bytes)) {
            failure = {"invalid_content", glz::format_error(error, bytes)};
            return false;
        }
        output = {"native",
            "ff25.model-reference-material-request",
            1,
            std::vector<std::uint8_t>(bytes.begin(), bytes.end())};
        return true;
    }
    bool read_model_reference_material_request(const asset::ProviderPayload &payload,
        material_evidence::ModelReferenceMaterialRequest &output,
        diagnostics::Failure &failure) {
        if (payload.provider_id != "native" || payload.format != "ff25.model-reference-material-request" ||
            payload.version != 1u) {
            failure = {"invalid_arguments", "Unsupported FF25 model reference material request"};
            return false;
        }
        material_evidence::ModelReferenceMaterialRequest request;
        constexpr glz::opts options{.format = glz::CBOR,
            .error_on_unknown_keys = true,
            .skip_null_members = false,
            .error_on_missing_keys = true};
        const auto error = glz::read<options>(request, payload.bytes);
        const auto &emission = request.reference_emission;
        if (error || error.count != payload.bytes.size() ||
            emission.policy != "ff25.qcodex.reference-emission-gains/1" || !std::isfinite(emission.frame_scale) ||
            emission.frame_scale < 0 || !std::isfinite(emission.emission_scale) || emission.emission_scale < 0 ||
            !valid_optical_reference(request.optical_reference)) {
            failure = {"invalid_content", "Invalid FF25 model workbench material reference request"};
            return false;
        }
        output = std::move(request);
        return true;
    }
    bool weapon_reference_material_request(asset::ProviderPayload &output, diagnostics::Failure &failure) {
        const material_evidence::WeaponReferenceMaterialRequest request{"ff25.qcodex.null-material-context-reference/1",
            material_evidence::PreviewReferenceEmission{"ff25.qcodex.reference-emission-gains/1", 1.0f, 1.0f},
            model_optical_reference()};
        std::string bytes;
        constexpr glz::opts options{.format = glz::CBOR, .skip_null_members = false};
        if (const auto error = glz::write<options>(request, bytes)) {
            failure = {"invalid_content", glz::format_error(error, bytes)};
            return false;
        }
        output = {"native",
            "ff25.weapon-reference-material-request",
            2,
            std::vector<std::uint8_t>(bytes.begin(), bytes.end())};
        return true;
    }
    bool read_weapon_reference_material_request(const asset::ProviderPayload &payload,
        material_evidence::WeaponReferenceMaterialRequest &output,
        diagnostics::Failure &failure) {
        if (payload.provider_id != "native" || payload.format != "ff25.weapon-reference-material-request" ||
            (payload.version != 1u && payload.version != 2u)) {
            failure = {"invalid_arguments", "Unsupported FF25 weapon reference material request"};
            return false;
        }
        material_evidence::WeaponReferenceMaterialRequest request;
        constexpr glz::opts options{.format = glz::CBOR,
            .error_on_unknown_keys = true,
            .skip_null_members = false,
            .error_on_missing_keys = true};
        const auto error = glz::read<options>(request, payload.bytes);
        if (error || error.count != payload.bytes.size() ||
            request.camo_reference_policy != "ff25.qcodex.null-material-context-reference/1") {
            failure = {"invalid_content", "Invalid FF25 null material context reference request"};
            return false;
        }
        if (request.reference_emission &&
            (request.reference_emission->policy != "ff25.qcodex.reference-emission-gains/1" ||
                !std::isfinite(request.reference_emission->frame_scale) ||
                request.reference_emission->frame_scale < 0 ||
                !std::isfinite(request.reference_emission->emission_scale) ||
                request.reference_emission->emission_scale < 0)) {
            failure = {"invalid_content", "Invalid FF25 workbench reference emission gains"};
            return false;
        }
        if ((payload.version == 1u && request.optical_reference) ||
            (payload.version == 2u &&
                (!request.optical_reference || !valid_optical_reference(*request.optical_reference)))) {
            failure = {"invalid_content", "Invalid FF25 weapon workbench optical reference"};
            return false;
        }
        output = std::move(request);
        return true;
    }
    material_evidence::PreviewDrawRequest ordinary_model_draw_request() {
        // MP086AE840→7EBB540→7EBB600→7EBBBF0、SP088FE6C0→8026E10→8026ED0→80274D0
        // 均有实际 phase2 producer，base request9。这里显式选此表面合同，不称原游戏人物帧已观测。
        // QCoDex 的常规模型三角形不提交 native kind1/5 的扩展几何路由，也不伪造一个 packed key。
        return {"ff25.qcodex.ordinary-model-surface/1",
            2,
            0,
            9,
            false,
            material_evidence::PreviewRetroView{
                "ff25.qcodex.unscoped-model-view/1", material_evidence::PreviewRetroSelection::inactive, false},
            std::string{"ff25.qcodex.source-local-material/1"},
            material_evidence::PreviewMfpView{
                "ff25.qcodex.source-local-screen-diffusion/1", {8.0f, 0.5f, 0.05f, 4.0f}, 1}};
    }
    bool is_ordinary_model_draw_request(const material_evidence::PreviewDrawRequest &request) {
        const auto expected = ordinary_model_draw_request();
        return request.policy == expected.policy && request.phase == expected.phase && request.bank == expected.bank &&
            request.base_request == expected.base_request && request.alternate_geometry == expected.alternate_geometry;
    }
    material_evidence::PreviewDrawRequest reference_world_surface_draw_request() {
        // 选择 MP86AE840→7EBB540→7EBB600 的通用 phase2 入口及原 request9 重写。
        // 工作台使用已读取的文件参考三角形；不提交原生 callback、packed geometry key 或帧值。
        material_evidence::PreviewDrawRequest request;
        request.policy = "ff25.qcodex.reference-world-surface/1";
        request.phase = 2;
        request.bank = 0;
        request.base_request = 9;
        return request;
    }
    bool is_reference_world_surface_draw_request(const material_evidence::PreviewDrawRequest &request) {
        return request == reference_world_surface_draw_request();
    }
    material_evidence::PreviewDrawRequest reference_world_spline_draw_request() {
        auto request = reference_world_surface_draw_request();
        request.policy = "ff25.qcodex.file-spline-material-reference/1";
        request.material_policy = "ff25.qcodex.source-local-material/1";
        request.retro_view = material_evidence::PreviewRetroView{
            "ff25.qcodex.unscoped-model-view/1", material_evidence::PreviewRetroSelection::inactive, false};
        return request;
    }
    bool is_reference_world_spline_draw_request(const material_evidence::PreviewDrawRequest &request) {
        return request == reference_world_spline_draw_request();
    }
    bool prepare_material_draw_request(const MaterialSnapshot &raw, ColourTechniques &output, MaterialError &failure) {
        ColourTechniques result;
        result.policy = "ff25.qcodex.ordinary-model-surface/1";
        result.native_selection = "request_not_declared";
        result.request_context = raw.preview_request;
        const auto unavailable = [&](std::string detail) {
            result.request_failure =
                MaterialInputError{MaterialFailure::unresolved_source, "native_draw_request", std::move(detail)}
                    .report();
            output = std::move(result);
            return true;
        };
        if (!raw.preview_request) {
            return unavailable("No provider draw request was declared; source inspection does not request rendering");
        }
        if (!is_ordinary_model_draw_request(*raw.preview_request) &&
            !is_reference_world_surface_draw_request(*raw.preview_request) &&
            !is_reference_world_spline_draw_request(*raw.preview_request)) {
            return unavailable(
                "The retained draw context is outside the declared model or reference-world surface policy");
        }
        result.policy = raw.preview_request->policy;
        result.native_selection = "reconstructed_native_default_policy";
        const auto *snapshot = verified_snapshot(raw);
        if (!snapshot || snapshot->header.bytes.size() <= 0x19 || snapshot->masks.size() != 4) {
            return unavailable("The requested native techset flags and complete mask are unavailable");
        }
        // 普通 base9 不进入 r>17、phase34..50 或 depth 模板分支；不能借未填的场景门值选择别的路径。
        // MP7EBD8B0/SP8029330: techset+19.bit1 置位保留9，否则改18；前者 source flag3=true。
        const bool flag = (snapshot->header.bytes[0x19] & 2) != 0;
        const std::uint32_t request = flag ? 9 : 18;
        result.draw_request = request;
        result.source_flag3 = flag;
        // MP/SP 各自的枚举注册均有默认0；原生 availability producer 必含该配置的 class0+class2。
        // 不以本机算法、Vulkan能力或编译成功集合切换bank。当前合同明确bank0，缺位fallback仍是同request。
        const auto index = technique_index(*snapshot, request);
        if (!index) {
            return unavailable("The native request mask bit is absent; no alternate technique is selected");
        }
        if (!technique(*snapshot, index)) {
            return unavailable("The native selected mask bit has no technique pointer; native null does not fall back");
        }
        ColourCandidate candidate;
        if (!inspect_colour_candidate(*snapshot, request, *index, candidate, failure)) {
            return false;
        }
        result.candidates.push_back(std::move(candidate));
        output = std::move(result);
        return true;
    }
    bool verify_material_draw_request(
        const MaterialSnapshot &raw, std::optional<std::uint32_t> selected, MaterialError &failure) {
        ColourTechniques request;
        if (!prepare_material_draw_request(raw, request, failure)) {
            return false;
        }
        if (request.request_failure) {
            failure = MaterialInputError{
                MaterialFailure::unresolved_source, "native_draw_request", request.request_failure->detail};
            return false;
        }
        if (request.candidates.size() != 1 || selected != request.candidates.front().compact_index) {
            failure = MaterialInputError{MaterialFailure::invalid_operand,
                "native_draw_request",
                "The retained compact technique differs from the same reconstructed draw request"};
            return false;
        }
        return true;
    }
    bool material_technique(
        const MaterialSnapshot &raw, std::optional<std::uint32_t> index, const Technique *&output, MaterialError &) {
        const auto *snapshot = verified_snapshot(raw);
        output = snapshot ? technique(*snapshot, index) : nullptr;
        return true;
    }
    bool material_prepass(const MaterialSnapshot &raw, const Technique *&output, MaterialError &) {
        const auto *snapshot = verified_snapshot(raw);
        output = snapshot ? technique(*snapshot, technique_index(*snapshot, 0)) : nullptr;
        return true;
    }
    bool material_shader_key(
        const Technique *selected, const char *stage, std::optional<std::string> &output, MaterialError &) {
        output = shader_native_key(selected, stage);
        return true;
    }
    bool require_material_code_image(const Technique &selected, std::uint32_t resource, MaterialError &failure) {
        NativePassArguments rows;
        if (!arguments(selected, rows, failure)) {
            return false;
        }
        const NativePassArgument *found = nullptr;
        for (const auto &row : rows) {
            // kind4 是 CodeImage；kind6 的同编号 ByteAddressBuffer 位于独立的 space1。
            if (row.kind == 4 && (row.stage_mask & 2) && row.destination == resource) {
                if (found) {
                    failure = storage("native_code_image",
                        localization::message("message.material-packet.multiple_ps_code_image_destination_rows"),
                        "ambiguous");
                    return false;
                }
                found = &row;
            }
        }
        if (!found) {
            failure = storage("native_code_image",
                localization::message("message.material-packet.ps_code_image_destination_is_absent"),
                "absent");
            return false;
        }
        if (found->source != resource) {
            failure = invalid("native_code_image",
                localization::message(
                    "message.material-packet.ps_code_image_destination_has_contradictory_kind_source"));
            return false;
        }
        return true;
    }
    bool require_material_pass(
        const MaterialSnapshot &raw, std::uint32_t id, const Technique *&output, MaterialError &failure) {
        if (!raw.techset_snapshot) {
            failure =
                unresolved("native_pass", localization::message("message.material-packet.techset_snapshot_absent"));
            return false;
        }
        const auto &snapshot = *raw.techset_snapshot;
        if (raw.techset != snapshot.key) {
            failure = invalid("native_pass",
                localization::message("message.material-packet.techset_snapshot_does_not_belong_to_material"));
            return false;
        }
        const auto index = technique_index(snapshot, id);
        if (!index) {
            failure = MaterialInputError(MaterialFailure::interface_mismatch,
                "native_pass",
                localization::message("message.material-packet.current_mask_has_no_declared_companion"));
            return false;
        }
        const auto *selected = technique(snapshot, index);
        if (!selected) {
            failure = unresolved("native_pass",
                localization::message("message.material-packet.mask_declared_companion_was_not_inspected"));
            return false;
        }
        if (selected->array_index != *index) {
            failure = invalid("native_pass",
                localization::message("message.material-packet.compact_technique_row_differs_from_current_mask"));
            return false;
        }
        output = selected;
        return true;
    }
    bool material_pass_id(const MaterialSnapshot &raw,
        std::optional<std::uint32_t> compact,
        std::optional<std::uint32_t> &output,
        MaterialError &) {
        if (!compact || !raw.techset_snapshot) {
            output.reset();
            return true;
        }
        auto remaining = *compact;
        const auto &masks = raw.techset_snapshot->masks;
        for (std::size_t n = 0; n < masks.size(); ++n) {
            auto mask = masks[n];
            const auto count = static_cast<std::uint32_t>(std::popcount(mask));
            if (remaining >= count) {
                remaining -= count;
                continue;
            }
            while (remaining) {
                mask &= mask - 1;
                --remaining;
            }
            output = static_cast<std::uint32_t>(n * 64 + std::countr_zero(mask));
            return true;
        }
        output.reset();
        return true;
    }
    bool material_pass_arguments(const Technique &selected, NativePassArguments &output, MaterialError &failure) {
        return arguments(selected, output, failure);
    }
    bool material_pass_state(const Technique &selected, NativePassState &output, MaterialError &failure) {
        NativePassState result;
        if (!pass_state(selected, result, failure)) {
            return false;
        }
        if (!result.failures.empty()) {
            const auto &issue = result.failures.front();
            failure = MaterialInputError(MaterialFailure::unsupported_output_scope, issue.operation, issue.detail);
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool material_vertex_bindings(
        const Technique &selected, std::span<const std::uint8_t> sources, bool &output, MaterialError &failure) {
        NativePassArguments rows;
        MaterialError read_failure;
        if (!arguments(selected, rows, read_failure)) {
            if (std::holds_alternative<MaterialInputError>(read_failure)) {
                output = false;
                return true;
            }
            failure = std::get<diagnostics::Failure>(read_failure);
            return false;
        }
        for (std::size_t slot = 0; slot < sources.size(); ++slot) {
            const NativePassArgument *found = nullptr;
            for (const auto &row : rows) {
                if (row.kind == 5 && (row.stage_mask & 1) && row.destination == slot) {
                    if (found) {
                        output = false;
                        return true;
                    }
                    found = &row;
                }
            }
            if (!found || found->source != sources[slot] || found->metadata != std::array<std::uint8_t, 2>{7, 1}) {
                output = false;
                return true;
            }
        }
        output = true;
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
