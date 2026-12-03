#pragma once
#include <qcodex/localization/message.hpp>
// Deferred counts used by the frozen world and terrain readers.
#include "auxiliary.hpp"
namespace qcodex::asset_readers::ff25::native::fastfile::zone::field_arrays {
    struct Count {
        enum class Width {
            u8,
            u16,
            u32,
            i32,
            u64,
            fixed
        };
        Width width;
        std::size_t at;
        static Count U8(std::size_t at) {
            return {Width::u8, at};
        }
        static Count U16(std::size_t at) {
            return {Width::u16, at};
        }
        static Count U32(std::size_t at) {
            return {Width::u32, at};
        }
        static Count I32(std::size_t at) {
            return {Width::i32, at};
        }
        static Count U64(std::size_t at) {
            return {Width::u64, at};
        }
        static Count Fixed(std::size_t n) {
            return {Width::fixed, n};
        }
        std::size_t source_width() const {
            switch (width) {
            case Width::u8:
                return 1;
            case Width::u16:
                return 2;
            case Width::u32:
            case Width::i32:
                return 4;
            case Width::u64:
                return 8;
            case Width::fixed:
                return 0;
            }
            return 0;
        }
        bool read(Context &c,
            View v,
            std::uint32_t rva,
            std::size_t &operation_output,
            diagnostics::Failure &operation_failure) const {
            switch (width) {
            case Width::u8: {
                std::uint8_t read_2;
                if (!c.field<std::uint8_t>(v, at, read_2, operation_failure, rva)) {
                    return false;
                }
                operation_output = read_2;
                return true;
            }
            case Width::u16: {
                std::uint16_t read_4;
                if (!c.field<std::uint16_t>(v, at, read_4, operation_failure, rva)) {
                    return false;
                }
                operation_output = read_4;
                return true;
            }
            case Width::u32: {
                std::uint32_t read_6;
                if (!c.field<std::uint32_t>(v, at, read_6, operation_failure, rva)) {
                    return false;
                }
                operation_output = read_6;
                return true;
            }
            case Width::u64: {
                static_assert(sizeof(std::size_t) == 8);
                std::uint64_t read_8;
                if (!c.field<std::uint64_t>(v, at, read_8, operation_failure, rva)) {
                    return false;
                }
                operation_output = static_cast<std::size_t>(read_8);
                return true;
            }
            case Width::i32: {
                std::int32_t n;
                if (!c.field<std::int32_t>(v, at, n, operation_failure, rva)) {
                    return false;
                }
                if (n < 0) {
                    operation_failure = c.failure(rva,
                        at,
                        "invalid_input",
                        qcodex::localization::message("message.field-arrays.negative_world_array_count"));
                    return false;
                }
                operation_output = static_cast<std::size_t>(n);
                return true;
            }
            case Width::fixed: {
                operation_output = at;
                return true;
            }
            }
            operation_output = 0;
            return true;
        }
    };
    inline bool field_array(Context &c,
        View v,
        std::size_t slot,
        Count count,
        std::size_t stride,
        bool gate,
        std::uint32_t rva,
        diagnostics::Failure &operation_failure,
        const Child &body = {},
        std::size_t alignment = 0) {
        const auto loaded = auxiliary::deferred_array(c,
            v,
            slot,
            gate,
            rva,
            [&](Context &c, auxiliary::ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
            std::size_t read_1;
            if (!count.read(c, v, rva, read_1, operation_failure)) {
                return false;
            }
            operation_output = auxiliary::ExtentValue{read_1, stride};
            return true;
        },
            body,
            operation_failure);
        if (loaded) {
            const auto width = count.source_width();
            if (width) {
                c.observe_field(v,
                    count.at,
                    {.kind = count.width == Count::Width::i32 ? ObservedField::Kind::signed_integer
                                                              : ObservedField::Kind::unsigned_integer,
                        .width = width,
                        .reader = rva});
            }
            c.set_array_count_source(v, slot, count.at, width, alignment);
        }
        return loaded;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone::field_arrays
