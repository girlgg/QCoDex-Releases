#pragma once
#include <qcodex/localization/message.hpp>
#include "zone.hpp"
namespace qcodex::asset_readers::ff25::native::fastfile::zone::vm {
    // vm.rs checks multiplication before reference admission, but the allocation
    // policy applies at read(), after an already materialized gated reference exits.
    inline bool ref_array(Context &c,
        View v,
        std::size_t at,
        std::size_t n,
        std::size_t stride,
        bool gate,
        std::uint32_t rva,
        diagnostics::Failure &operation_failure,
        const Child &child = {},
        bool observe = false) {
        std::uint64_t key;
        if (!c.field<std::uint64_t>(v, at, key, operation_failure, rva)) {
            return false;
        }
        if (!key) {
            return true;
        }
        if (n && stride > SIZE_MAX / n) {
            operation_failure = c.failure(rva,
                at,
                "count-overflow",
                qcodex::localization::message("message.particles.serialized_array_count_overflows_byte_size"));
            return false;
        }
        if (!c.reference_slot(v, at, rva, key, operation_failure)) {
            return false;
        }

        qcodex::asset_readers::ff25::native::fastfile::zone::Reference ref;
        if (!c.begin_reference(key, 1, gate, ref, operation_failure, gate)) {
            return false;
        }
        if (gate && !ref.inline_data) {
            return true;
        }
        if (observe) {
            c.observe_field(
                v, at, {.kind = ObservedField::Kind::array, .width = 8, .count = n, .stride = stride, .reader = rva});
        }
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(n * stride, read_1, operation_failure)) {
            return false;
        }
        const auto [data, recurse] = read_1;
        qcodex::asset_readers::ff25::native::fastfile::zone::View rows;
        if (!c.bind_reference(ref, data, rows, operation_failure)) {
            return false;
        }
        if (recurse && child) {
            for (std::size_t i = 0; i < n; ++i) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
                if (!c.subview(rows, i * stride, stride, read_2, operation_failure, rva)) {
                    return false;
                }
                if (!child(c, read_2, operation_failure)) {
                    return false;
                }
            }
        }
        return c.finish_reference(ref, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone::vm
