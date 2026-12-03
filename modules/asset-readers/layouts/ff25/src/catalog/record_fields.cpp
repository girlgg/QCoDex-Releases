#include <qcodex/localization/message.hpp>
// Inspect post-loader field tables. Reference slots classify observed sentinels without reconstructing keys or
// expanding inline streams.
#include "record.hpp"
#include <format>

namespace qcodex::asset_readers::ff25::catalog_detail {
    namespace {
        constexpr std::uint64_t inline_string = 0x3fffffffffffffffull, inline_body = 0x7fffffffffffffffull;
        struct Fields {
            asset::RecordData &data;
            bool number(std::size_t at,
                std::size_t width,
                std::uint64_t &operation_output,
                diagnostics::Failure &operation_failure) const {
                if (at > data.bytes.size() || width > data.bytes.size() - at) {
                    operation_failure = diagnostics::Failure{"record_size_mismatch",
                        localization::message(
                            "message.record.materialized_body_is_shorter_than_its_proven_record_size")};
                    return false;
                }
                std::uint64_t value = 0;
                for (std::size_t i = 0; i < width; ++i) {
                    value |= std::uint64_t(data.bytes[at + i]) << (i * 8);
                }
                operation_output = std::move(value);
                return true;
            }
            void field(std::uint32_t at, std::uint32_t width, std::string role, std::string value) {
                data.fields.push_back({at, width, std::move(role), std::move(value)});
            }
            void note(std::string code, localization::Text message) {
                data.diagnostics.push_back({std::move(code), std::move(message)});
            }
            bool hex(std::size_t at,
                std::string &operation_output,
                diagnostics::Failure &operation_failure,
                std::size_t width = 8) const {
                std::uint64_t read_1;
                if (!number(at, width, read_1, operation_failure)) {
                    return false;
                }
                operation_output = std::format("0x{:016x}", read_1);
                return true;
            }
            bool raw(std::uint32_t at,
                std::uint32_t width,
                std::string role,
                diagnostics::Failure &operation_failure,
                std::size_t read_width = 8) {
                std::string read_1;
                if (!hex(at, read_1, operation_failure, read_width)) {
                    return false;
                }
                field(at, width, std::move(role), std::move(read_1));
                return true;
            }
            bool ref(std::uint32_t at, std::string role, diagnostics::Failure &operation_failure) {
                std::uint64_t v;
                if (!number(at, 8, v, operation_failure)) {
                    return false;
                }
                if (v == inline_string) {
                    note("inline_string_not_expanded",
                        qcodex::localization::message(
                            "message.record-fields.reference_slot_0x_is_an_inline_string_sentinel_stream_strings_are_not_expanded",
                            {std::format("{:x}", at)}));
                }
                field(at, 8, std::move(role), v ? std::format("0x{:016x}", v) : "0");
                return true;
            }
            bool count(std::uint32_t at,
                std::uint32_t width,
                std::string role,
                diagnostics::Failure &operation_failure,
                bool sign = false) {
                std::uint64_t value;
                if (!number(at, width, value, operation_failure)) {
                    return false;
                }
                std::int64_t signed_value = static_cast<std::int64_t>(value);
                if (sign) {
                    signed_value = width == 1 ? static_cast<std::int8_t>(value) : static_cast<std::int32_t>(value);
                    if (signed_value < 0) {
                        note("negative_count_clamped",
                            qcodex::localization::message(
                                "message.record-fields.count_field_0x_reads_as_signed_clamped_to_0_negative_value_behavior_unverified",
                                {std::format("{:x}", at), signed_value}));
                        signed_value = 0;
                    }
                }
                field(at, width, std::move(role), sign ? std::to_string(signed_value) : std::to_string(value));

                return true;
            }
            bool header(diagnostics::Failure &operation_failure, bool unverified = false) {
                if (unverified) {
                    note("body_loader_header_unverified",
                        qcodex::localization::message(
                            "message.record-fields.the_body_loader_header_vtable_0x20_read_is_an_opaque_context_operation_record"));
                }
                return raw(0, 8, unverified ? "header_unverified" : "header_padding", operation_failure);
            }
            bool dependency(
                std::uint32_t at, std::string target, diagnostics::Failure &operation_failure, bool direct = false) {
                std::uint64_t v;
                if (!number(at, 8, v, operation_failure)) {
                    return false;
                }
                data.dependencies.push_back({at,
                    std::move(target),
                    std::format("0x{:016x}", v),
                    direct                   ? "pointer"
                        : v == inline_string ? "name_key"
                        : v == inline_body   ? "inline_body"
                                             : "pointer"});
                return true;
            }
        };
        bool physics(Fields &f, diagnostics::Failure &operation_failure) {
            if (!f.header(operation_failure)) {
                return false;
            }

            for (auto at : {8u, 16u, 24u, 32u}) {
                if (!f.ref(at, "ref_slot_with_stream_array", operation_failure)) {
                    return false;
                }
            }
            if (!f.ref(0x28, "nested_record_slot", operation_failure)) {
                return false;
            }

            if (!f.count(0x30, 4, "array_count", operation_failure)) {
                return false;
            }

            if (!f.count(0x34, 4, "array_count", operation_failure, true)) {
                return false;
            }

            if (!f.count(0x38, 4, "array_count", operation_failure, true)) {
                return false;
            }

            if (!f.raw(0x3c, 4, "untouched_gap", operation_failure, 4)) {
                return false;
            }

            for (auto at : {0x40u, 0x48u, 0x50u, 0x58u, 0x60u}) {
                if (!f.ref(at, "ref_slot_with_stream_array", operation_failure)) {
                    return false;
                }
            }
            for (auto at : {0x68u, 0x69u, 0x6au, 0x6bu}) {
                if (!f.count(at, 1, "element_count", operation_failure, true)) {
                    return false;
                }
            }
            if (!f.count(0x6c, 4, "element_count", operation_failure, true)) {
                return false;
            }

            return f.raw(0x70, 8, "tail_padding", operation_failure);
        }
        bool collision(Fields &f, diagnostics::Failure &operation_failure) {
            if (!f.header(operation_failure)) {
                return false;
            }

            if (!f.count(8, 4, "external_byte_count", operation_failure)) {
                return false;
            }

            if (!f.count(12, 4, "array_element_count", operation_failure)) {
                return false;
            }

            if (!f.ref(16, "ref_slot_with_stream_array", operation_failure)) {
                return false;
            }

            return f.ref(24, "ref_slot_with_stream_array", operation_failure);
        }
        bool cloth(Fields &f, diagnostics::Failure &operation_failure) {
            if (!f.header(operation_failure, true)) {
                return false;
            }

            for (auto at : {8u, 16u, 24u, 32u}) {
                if (!f.ref(at, "ref_slot_with_stream_array", operation_failure)) {
                    return false;
                }
            }
            if (!f.ref(0x28, "string_reference_slot", operation_failure)) {
                return false;
            }

            if (!f.count(0x5c, 4, "array_count", operation_failure)) {
                return false;
            }

            if (!f.count(0x60, 4, "payload_byte_count", operation_failure)) {
                return false;
            }

            if (!f.count(0x64, 4, "array_count", operation_failure)) {
                return false;
            }

            return f.count(0x68, 4, "array_count", operation_failure);
        }
        bool light(Fields &f, diagnostics::Failure &operation_failure) {
            if (!f.header(operation_failure, true)) {
                return false;
            }

            if (!f.count(0x61, 1, "array_element_count", operation_failure)) {
                return false;
            }

            if (!f.count(0x62, 1, "array_element_count", operation_failure)) {
                return false;
            }

            for (const auto &[at, type] : {std::pair{0x90u, "native:25:b35135fa"},
                     {0x98u, "native:25:b10e2d1e"},
                     {0xb0u, "native:25:d2e4d060"},
                     {0xb8u, "native:25:d2e4d060"},
                     {0xc0u, "native:25:b35135fa"},
                     {0xc8u, "native:25:b35135fa"}}) {
                if (!f.ref(at, "typed_reference_slot", operation_failure)) {
                    return false;
                }

                if (!f.dependency(at, type, operation_failure, true)) {
                    return false;
                }
            }
            if (!f.ref(0xd0, "ref_slot_with_stream_array", operation_failure)) {
                return false;
            }

            if (!f.ref(0xd8, "ref_slot_with_stream_array", operation_failure)) {
                return false;
            }

            std::uint64_t read_1;
            if (!f.number(0xe0, 8, read_1, operation_failure)) {
                return false;
            }
            if (read_1) {
                f.note("lightstate_e0_unverified_path",
                    qcodex::localization::message(
                        "message.record-fields.the_0xe0_inline_string_path_has_not_been_checked_against_real_samples_only"));
            }

            return f.ref(0xe0, "string_reference_slot", operation_failure);
        }
        bool reverb(Fields &f, diagnostics::Failure &operation_failure) {
            if (!f.ref(0x10, "sndasset_reference_slot", operation_failure)) {
                return false;
            }

            std::uint64_t read_1;
            if (!f.number(0x10, 8, read_1, operation_failure)) {
                return false;
            }
            if (read_1 == inline_body) {
                f.note("inline_body_not_expanded",
                    qcodex::localization::message(
                        "message.record-fields.reverbpreset_0x10_is_an_embedded_body_sentinel_loads_a_64b_embedded_sndasset_record"));
            }

            return f.dependency(0x10, "native:25:91df41b0", operation_failure);
        }
        bool interaction(Fields &f, diagnostics::Failure &operation_failure) {
            if (!f.raw(0, 16, "untouched_engine_materialized", operation_failure)) {
                return false;
            }

            f.note("name_id_not_resolved",
                qcodex::localization::message(
                    "message.record-fields.ai_interaction_0x10_is_a_name_id_resolved_through_the_context_name_table"));
            std::uint64_t read_1;
            if (!f.number(0x10, 4, read_1, operation_failure)) {
                return false;
            }
            f.field(0x10, 4, "name_id", std::format("0x{:08x}", read_1));
            if (!f.ref(0x18, "ref_slot_with_element_array(count=+0x88)", operation_failure)) {
                return false;
            }

            if (!f.dependency(0x18, "native:25:c69c1dc6", operation_failure)) {
                return false;
            }

            f.note("element_level_dependency",
                qcodex::localization::message(
                    "message.record-fields.the_ai_interaction_0x18_xanimset_dependency_is_inside_a_0x48b_element_subrecord_it"));
            if (!f.ref(0x20, "typed_reference_slot(behaviorsequencer)", operation_failure)) {
                return false;
            }

            if (!f.dependency(0x20, "native:25:ef08b4e4", operation_failure)) {
                return false;
            }

            for (auto at : {0x28u, 0x38u, 0x48u, 0x58u, 0x68u}) {
                if (!f.count(at,
                        4,
                        std::format("array_count(name_id_array_slot=+0x{:x})", at + 8),
                        operation_failure,
                        true)) {
                    return false;
                }

                if (!f.ref(at + 8, std::format("ref_slot_with_name_id_array(count=+0x{:x})", at), operation_failure)) {
                    return false;
                }
            }
            if (!f.count(0x78, 4, "array_count(subrecord_array_slot=+0x80)", operation_failure, true)) {
                return false;
            }

            if (!f.ref(0x80, "ref_slot_with_subrecord_array(count=+0x78)", operation_failure)) {
                return false;
            }

            if (!f.count(0x88, 4, "array_count(element_array_slot=+0x18,out_of_order)", operation_failure, true)) {
                return false;
            }

            std::uint64_t read_2;
            if (!f.number(0x94, 4, read_2, operation_failure)) {
                return false;
            }
            std::uint64_t read_3;
            if (!f.number(0x90, 4, read_3, operation_failure)) {
                return false;
            }
            std::uint64_t read_4;
            if (!f.number(0x8c, 4, read_4, operation_failure)) {
                return false;
            }
            f.field(0x8c, 12, "untouched_gap", std::format("0x{:08x}{:08x}{:08x}", read_2, read_3, read_4));
            for (const auto &[at, factor] : {std::pair{0x98u, 8}, {0xa0u, 8}, {0xa8u, 16}}) {
                if (!f.ref(at, std::format("tail_ref_slot(payload=shared_count*{})", factor), operation_failure)) {
                    return false;
                }
            }
            return f.count(0xb0, 4, "shared_tail_count", operation_failure);
        }
        bool alias(Fields &f, diagnostics::Failure &operation_failure) {
            if (!f.raw(0, 16, "untouched_engine_materialized", operation_failure)) {
                return false;
            }

            if (!f.ref(0x10, "ref_slot_with_stream_array(count=+0x2C,bytes=count*24)", operation_failure)) {
                return false;
            }

            if (!f.count(0x2c, 2, "array_element_count", operation_failure)) {
                return false;
            }

            if (!f.ref(0x18, "ref_slot_with_element_array(count=+0x2F,bytes=count*16)", operation_failure)) {
                return false;
            }

            if (!f.count(0x2f, 1, "element_count", operation_failure)) {
                return false;
            }

            std::uint64_t read_1;
            if (!f.number(0x24, 4, read_1, operation_failure)) {
                return false;
            }
            std::uint64_t read_2;
            if (!f.number(0x20, 4, read_2, operation_failure)) {
                return false;
            }
            f.field(0x20, 12, "untouched_gap", std::format("0x{:08x}{:08x}", read_1, read_2));
            return f.count(0x2e, 1, "untouched_gap", operation_failure);
        }
        bool lua(Fields &f, diagnostics::Failure &operation_failure) {
            if (!f.raw(0, 8, "untouched_engine_materialized", operation_failure)) {
                return false;
            }

            if (!f.count(8, 8, "payload_byte_count", operation_failure)) {
                return false;
            }

            if (!f.ref(8, "ref_slot_with_stream_array(count=+0x08,bytes=count*8,gate_cell=+0x10)", operation_failure)) {
                return false;
            }

            if (!f.raw(0x10, 8, "descriptor_cell_pair(gate_qword)", operation_failure)) {
                return false;
            }

            std::string read_1;
            if (!f.hex(0x20, read_1, operation_failure)) {
                return false;
            }
            std::string read_2;
            if (!f.hex(0x28, read_2, operation_failure)) {
                return false;
            }
            f.field(0x20,
                16,
                "typed_image_array_record(resolver=0x1DDBE40,record=16B,elements=image)",
                "0x" + std::move(read_1) + std::move(read_2));
            if (!f.ref(0x30,
                    "ref_slot_with_element_array(count=+0x38,bytes=count*8,element=luafile)",
                    operation_failure)) {
                return false;
            }

            if (!f.count(0x38, 2, "element_count", operation_failure)) {
                return false;
            }

            if (!f.count(0x3a, 2, "untouched_gap", operation_failure)) {
                return false;
            }

            if (!f.count(0x3c, 4, "payload_byte_count(movsxd_signed,+0x40_slot)", operation_failure, true)) {
                return false;
            }

            if (!f.ref(0x40, "ref_slot_with_stream_payload(count=+0x3C)", operation_failure)) {
                return false;
            }

            if (!f.count(0x48, 4, "element_count(+0x50_slot)", operation_failure)) {
                return false;
            }

            if (!f.ref(0x50, "ref_slot_with_element_array(count=+0x48,bytes=count*32)", operation_failure)) {
                return false;
            }

            if (!f.count(0x4c, 4, "element_count(+0x58_slot)", operation_failure)) {
                return false;
            }

            return f.ref(0x58, "ref_slot_with_element_array(count=+0x4C,bytes=count*32)", operation_failure);
        }
        bool script(Fields &f, diagnostics::Failure &operation_failure) {
            if (!f.raw(0, 16, "untouched_engine_materialized", operation_failure)) {
                return false;
            }

            if (!f.ref(0x10,
                    "typed_subrecord_array_slot(elements=0x1EA2A60 0x20B records,stride 16)",
                    operation_failure)) {
                return false;
            }

            f.note("loop_bound_not_in_record",
                qcodex::localization::message(
                    "message.record-fields.the_scriptbundle_0x10_array_loop_bound_is_materialized_by_the_engine_in_stream"));
            return f.dependency(0x10, "native:25:c8f5d7e2", operation_failure);
        }
    } // namespace
    bool record_fields(asset::RecordData &data, diagnostics::Failure &operation_failure) {
        if (!data.pool_enum) {
            operation_failure = diagnostics::Failure{"record_size_mismatch",
                localization::message("message.record-fields.no_original_field_decoder_matches_proven_size_record")};
            return false;
        }
        Fields f{data};
        switch (*data.pool_enum) {
        case 2: {
            if (!physics(f, operation_failure)) {
                return false;
            }

            break;
        }
        case 115: {
            if (!collision(f, operation_failure)) {
                return false;
            }

            break;
        }
        case 105: {
            if (!cloth(f, operation_failure)) {
                return false;
            }

            break;
        }
        case 146: {
            if (!light(f, operation_failure)) {
                return false;
            }

            break;
        }
        case 261: {
            f.note("field_layout_unproven",
                qcodex::localization::message(
                    "message.record-fields.the_engine_materializes_the_96b_sndreverb_body_using_typeinfo_field_layout_is_unverified"));
            break;
        }
        case 208: {
            if (!reverb(f, operation_failure)) {
                return false;
            }

            break;
        }
        case 151: {
            if (!interaction(f, operation_failure)) {
                return false;
            }

            break;
        }
        case 268: {
            if (!alias(f, operation_failure)) {
                return false;
            }

            break;
        }
        case 71: {
            if (!lua(f, operation_failure)) {
                return false;
            }

            break;
        }
        case 110: {
            if (!script(f, operation_failure)) {
                return false;
            }

            break;
        }
        default: {
            operation_failure = diagnostics::Failure{"record_size_mismatch",
                qcodex::localization::message(
                    "message.record-fields.no_original_field_decoder_matches_proven_size_record")};
            return false;
        }
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::catalog_detail
