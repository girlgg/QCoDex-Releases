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
        diagnostics::Failure &operation_failure,
        bool value_rows) {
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
            child && !value_rows ? ReferenceEffects::nested : ReferenceEffects::value);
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
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone::auxiliary
