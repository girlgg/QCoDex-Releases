#include <qcodex/localization/message.hpp>
#include "auxiliary.hpp"
namespace qcodex::asset_readers::ff25::native::fastfile::zone::auxiliary {
    bool variant_body(Context &c,
        View v,
        std::size_t slot,
        std::size_t original_size,
        std::size_t alternate_size,
        WireLayout layout,
        std::uint32_t rva,
        const Child &child,
        diagnostics::Failure &operation_failure) {
        std::uint64_t key;
        if (!c.field<std::uint64_t>(v, slot, key, operation_failure, rva)) {
            return false;
        }
        if (!key) {
            return true;
        }
        if (!c.reference_slot(v, slot, rva, key, operation_failure)) {
            return false;
        }

        qcodex::asset_readers::ff25::native::fastfile::zone::Reference ref;
        if (!c.begin_reference(key, 1, false, ref, operation_failure, false, ReferenceEffects::nested)) {
            return false;
        }
        const auto size = ref.inline_data ? (c.alternative(layout) ? alternate_size : original_size)
            : ref.materialized            ? ref.materialized->size
                                          : original_size;
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(size, read_1, operation_failure, rva, slot)) {
            return false;
        }
        const auto [data, recurse] = read_1;
        qcodex::asset_readers::ff25::native::fastfile::zone::View object;
        if (!c.bind_reference(ref, data, object, operation_failure)) {
            return false;
        }
        if (recurse) {
            if (!child(c, object, operation_failure)) {
                return false;
            }
        }
        return c.finish_reference(ref, operation_failure);
    }
    bool deferred_visit(Context &c,
        View v,
        std::size_t slot,
        bool gate,
        std::uint32_t rva,
        const Extent &extent,
        const Visit &visit,
        diagnostics::Failure &operation_failure,
        ReferenceEffects effects) {
        std::uint64_t key;
        if (!c.field<std::uint64_t>(v, slot, key, operation_failure, rva)) {
            return false;
        }
        c.observe_model_field(v, slot, {iw_fastfile::ModelFieldRead::Kind::array, 8});
        if (!key) {
            return true;
        }
        if (!c.reference_slot(v, slot, rva, key, operation_failure)) {
            return false;
        }

        qcodex::asset_readers::ff25::native::fastfile::zone::Reference ref;
        if (!c.begin_reference(key, 1, gate, ref, operation_failure, gate, effects)) {
            return false;
        }
        if (gate && !ref.inline_data) {
            c.observe_field(v,
                slot,
                {.kind = ObservedField::Kind::reference,
                    .width = 8,
                    .reader = rva,
                    .branch = ref.materialized ? "Existing source definition" : "No local source"});
            return true;
        }
        qcodex::asset_readers::ff25::native::fastfile::zone::auxiliary::ExtentValue read_1_input_value;
        if (!extent(c, read_1_input_value, operation_failure)) {
            return false;
        }
        auto read_1 = std::move(read_1_input_value);
        const auto [count, stride] = read_1;
        c.observe_model_field(v, slot, {iw_fastfile::ModelFieldRead::Kind::array, 8, count, stride});
        c.observe_field(v,
            slot,
            {.kind = ObservedField::Kind::array,
                .width = 8,
                .count = count,
                .stride = stride,
                .reader = rva,
                .branch = ref.inline_data ? "Inline source range" : "Fresh value in source"});
        std::size_t size;
        if (!c.checked_size(count, stride, size, operation_failure, rva, slot)) {
            return false;
        }
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_2;
        if (!c.read(size, read_2, operation_failure, rva, slot)) {
            return false;
        }
        const auto [data, recurse] = read_2;
        qcodex::asset_readers::ff25::native::fastfile::zone::View object;
        if (!c.bind_reference(ref, data, object, operation_failure)) {
            return false;
        }
        if (recurse) {
            if (!visit(c, object, count, stride, operation_failure)) {
                return false;
            }
        }
        return c.finish_reference(ref, operation_failure);
    }
    bool deferred_array(Context &c,
        View v,
        std::size_t slot,
        bool gate,
        std::uint32_t rva,
        const Extent &extent,
        const Child &child,
        diagnostics::Failure &operation_failure) {
        return deferred_visit(c,
            v,
            slot,
            gate,
            rva,
            extent,
            [&](Context &c, View data, std::size_t count, std::size_t stride, diagnostics::Failure &operation_failure)
                -> bool {
            if (child) {
                for (std::size_t i = 0; i < count; ++i) {
                    if (!c.check(operation_failure)) {
                        return false;
                    }

                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                    if (!c.subview(data, i * stride, stride, read_1, operation_failure, rva)) {
                        return false;
                    }
                    if (!child(c, read_1, operation_failure)) {
                        return false;
                    }
                }
            }
            return true;
        },
            operation_failure,
            child ? ReferenceEffects::nested : ReferenceEffects::value);
    }
    bool counted(Context &c,
        View v,
        std::size_t slot,
        std::size_t at,
        std::size_t stride,
        bool gate,
        std::uint32_t rva,
        diagnostics::Failure &operation_failure,
        const Child &child) {
        return deferred_array(c,
            v,
            slot,
            gate,
            rva,
            [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, at, read_1, operation_failure, rva)) {
                return false;
            }
            operation_output = ExtentValue{read_1, stride};
            return true;
        },
            child,
            operation_failure);
    }
    bool signed32(Context &c,
        View v,
        std::size_t slot,
        std::size_t at,
        std::size_t stride,
        std::uint32_t rva,
        const Child &child,
        diagnostics::Failure &operation_failure) {
        return deferred_array(c,
            v,
            slot,
            true,
            rva,
            [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
            std::int32_t read_1;
            if (!c.field<std::int32_t>(v, at, read_1, operation_failure, rva)) {
                return false;
            }
            operation_output = ExtentValue{static_cast<std::size_t>(static_cast<std::int64_t>(read_1)), stride};
            return true;
        },
            child,
            operation_failure);
    }
    bool signed16(Context &c,
        View v,
        std::size_t slot,
        std::size_t at,
        std::size_t stride,
        std::uint32_t rva,
        const Child &child,
        diagnostics::Failure &operation_failure) {
        return deferred_array(c,
            v,
            slot,
            true,
            rva,
            [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
            std::int16_t read_1;
            if (!c.field<std::int16_t>(v, at, read_1, operation_failure, rva)) {
                return false;
            }
            operation_output = ExtentValue{static_cast<std::size_t>(static_cast<std::int64_t>(read_1)), stride};
            return true;
        },
            child,
            operation_failure);
    }
    bool signed_list(Context &c,
        View v,
        std::size_t slot,
        std::size_t at,
        std::size_t stride,
        std::uint32_t rva,
        const Child &child,
        diagnostics::Failure &operation_failure) {
        return deferred_array(c,
            v,
            slot,
            false,
            rva,
            [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
            std::int32_t read_1;
            if (!c.field<std::int32_t>(v, at, read_1, operation_failure, rva)) {
                return false;
            }
            operation_output = ExtentValue{static_cast<std::size_t>(static_cast<std::int64_t>(read_1)), stride};
            return true;
        },
            child,
            operation_failure);
    }
    bool signed_raw(Context &c,
        View v,
        std::size_t slot,
        std::size_t at,
        std::size_t stride,
        std::uint32_t rva,
        diagnostics::Failure &operation_failure) {
        return signed_list(c, v, slot, at, stride, rva, {}, operation_failure);
    }
    bool string(Context &c, View v, std::size_t slot, std::uint32_t rva, diagnostics::Failure &operation_failure) {
        return string_field(c, v, slot, rva, operation_failure);
    }
    bool untyped_target(Context &c,
        View v,
        std::size_t slot,
        std::uint32_t rva,
        View &operation_output,
        diagnostics::Failure &operation_failure) {
        std::uint64_t read_1;
        if (!c.field<std::uint64_t>(v, slot, read_1, operation_failure, rva)) {
            return false;
        }
        static_cast<void>(read_1);
        const auto it = c.data.bindings.find({v.allocation, v.offset + slot});
        if (it == c.data.bindings.end()) {
            operation_failure = c.failure(rva,
                slot,
                "input_missing",
                qcodex::localization::message(
                    "message.auxiliary-core.parent_dependent_count_requires_its_previously_materialized_reference"));
            return false;
        }
        if (it->second.size() != 1) {
            operation_failure = c.failure(rva,
                slot,
                "ambiguous_reference",
                qcodex::localization::message(
                    "message.auxiliary-core.parent_dependent_count_has_multiple_materialized_targets"));
            return false;
        }
        const auto result = it->second.front();
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_2;
        if (!c.bytes(result, read_2, operation_failure)) {
            return false;
        }
        static_cast<void>(read_2);
        operation_output = std::move(result);
        return true;
    }
    bool row_1e15990(Context &c, View v, diagnostics::Failure &operation_failure) {
        std::size_t size = 0;
        std::uint32_t v_field_8_value;
        if (!c.field<std::uint32_t>(v, 8, v_field_8_value, operation_failure, 0x1e15990)) {
            return false;
        }
        switch (v_field_8_value) {
        case 0xa2918703: {
            size = 32;
            break;
        }
        case 0x46f69c73: {
            size = 16;
            break;
        }
        case 0x52c74885: {
            size = 48;
            break;
        }
        case 0x63c129d9: {
            size = 24;
            break;
        }
        default: {
            return true;
        }
        }

        return deferred_array(c,
            v,
            16,
            false,
            0x1e15990,
            [&](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
            operation_output = ExtentValue{1, size};
            return true;
        },
            {},
            operation_failure);
    }
    /// @brief 分区根从+8借用同次已读取的264B或272B私有视图。
    bool map_entity_zone(Context &c, View v, diagnostics::Failure &operation_failure) {
        return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, 8, v.size == 288 ? 272 : 264, read_1, operation_failure, 0x1ed2e30)) {
                return false;
            }
            return body_1e6cf80(c, read_1, operation_failure);
        }, operation_failure);
    }
    bool callout_wheel(Context &c, View v, diagnostics::Failure &operation_failure) {
        return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            for (std::size_t at = 8; at <= 64; at += 8) {
                if (!c.asset_pointer(v, at, 145, 0x1dc92a0, operation_failure)) {
                    return false;
                }
            }
            return true;
        }, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone::auxiliary
namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        struct AuxiliaryLayout {
            std::uint32_t kind;
            std::size_t size;
            bool (*body)(Context &, View, diagnostics::Failure &);
        };
        constexpr AuxiliaryLayout auxiliary_layouts[] = {{38, 280, auxiliary::map_entity_zone},
            {47, 16, auxiliary::body_1e343e0},
            {67, 16, auxiliary::body_1e0d820},
            {80, 32, auxiliary::body_1edfaa0},
            {82, 56, auxiliary::body_1edbce0},
            {90, 1032, auxiliary::body_1e20830},
            {106, 1256, auxiliary::body_1dfd710},
            {139, 48, auxiliary::body_1f05020},
            {141, 72, auxiliary::body_1e04650},
            {150, 72, auxiliary::body_1ea0740},
            {182, 24, auxiliary::body_1df8890},
            {194, 40, auxiliary::body_1e1f3c0},
            {199, 56, auxiliary::body_1e4cb80},
            {200, 24, auxiliary::body_1ec9c00},
            {201, 624, auxiliary::body_1e18760},
            {204, 24, auxiliary::body_1e15520},
            {209, 24, auxiliary::body_1dd5200},
            {216, 32, auxiliary::body_1ebf3b0},
            {265, 24, auxiliary::body_1eb9e00},
            {282, 24, auxiliary::body_1deda20},
            {283, 24, auxiliary::body_1dedf10},
            {284, 24, auxiliary::body_1dee3a0},
            {285, 24, auxiliary::body_1dee830},
            {318, 808, auxiliary::body_1e55f80},
            {335, 72, auxiliary::body_1dfdf90},
            {338, 32, auxiliary::body_1e05310},
            {353, 56, auxiliary::body_1e048f0},
            {359, 192, auxiliary::body_1e4b510},
            {361, 3608, auxiliary::body_1e1e4f0},
            {364, 224, auxiliary::body_1e1d4f0},
            {366, 80, auxiliary::body_1e1cc10},
            {169, 72, auxiliary::callout_wheel}};
    } // namespace
    bool auxiliary_supports(std::uint32_t kind) {
        return std::ranges::find(auxiliary_layouts, kind, &AuxiliaryLayout::kind) != std::end(auxiliary_layouts);
    }
    bool walk_auxiliary(Context &c, diagnostics::Failure &operation_failure) {
        const auto it = std::ranges::find(auxiliary_layouts, c.kind, &AuxiliaryLayout::kind);
        if (it == std::end(auxiliary_layouts)) {
            operation_failure = c.failure(0x1f221d0,
                0,
                "migration_pending",
                qcodex::localization::message("message.auxiliary-core.auxiliary_reader_has_not_been_migrated"));
            return false;
        }
        auto size = it->size;
        if (c.kind == 141 && c.alternative(WireLayout::codcaster_data)) {
            size = 64;
        }
        if (c.kind == 38 && c.alternative(WireLayout::map_entity_zone_root288)) {
            size = 288;
        }
        if (c.kind == 106) {
            if (c.alternative(WireLayout::cinematic_motion_root1400)) {
                size = 1400;
            } else if (c.alternative(WireLayout::cinematic_motion_root1336)) {
                size = 1336;
            } else if (c.alternative(WireLayout::cinematic_motion)) {
                size = c.alternative(WireLayout::cinematic_motion_compact) ? 1264 : 1328;
            }
        }
        if (c.kind == 361 && c.alternative(WireLayout::footstep_decal_root6680)) {
            size = 6680;
        }
        if (c.kind == 364 && c.alternative(WireLayout::foliage_vfx_table)) {
            size = 232;
        }
        if (c.kind == 366 && c.alternative(WireLayout::foliage_impact_table)) {
            size = 104;
        }
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(size, read_1, operation_failure)) {
            return false;
        }
        const auto [header, recurse] = read_1;
        if (recurse) {
            if (!it->body(c, header, operation_failure)) {
                return false;
            }
        }
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
