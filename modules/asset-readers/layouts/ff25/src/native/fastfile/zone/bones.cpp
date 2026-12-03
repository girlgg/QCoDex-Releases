#include <qcodex/localization/message.hpp>
// Physical bone inputs from the frozen bone.rs. These arrays validate their
// extent before begin_reference and deliberately have no inline gate.
#include "zone.hpp"
#include <tuple>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        bool descriptor(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint64_t read_1;
            if (!c.field<std::uint64_t>(v, 24, read_1, operation_failure, 0x1df1fc0)) {
                return false;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
            if (!array(c, v, 32, read_1, 8, false, 0x1df1fc0, operation_checked_value, operation_failure)) {
                return false;
            }

            return c.asset_pointer(v, 40, 322, 0x1df2170, operation_failure);
        }
        bool constraint(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint8_t read_5;
            if (!c.field<std::uint8_t>(v, 0, read_5, operation_failure, 0x1f10590)) {
                return false;
            }
            switch (read_5) {
            case 10: {

                std::uint64_t constraint_array_token;
                if (!c.field<std::uint64_t>(v, 64, constraint_array_token, operation_failure, 0x1f10590)) {
                    return false;
                }
                if (constraint_array_token) {
                    std::int32_t n;
                    if (!c.field<std::int32_t>(v, 56, n, operation_failure, 0x1f10590)) {
                        return false;
                    }
                    if (n < 0) {
                        operation_failure = c.failure(0x1f10590,
                            56,
                            "invalid_input",
                            qcodex::localization::message(
                                "message.bones.negative_constraint_count_would_request_an_invalid_native_read"));
                        return false;
                    }
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
                    if (!array(c,
                            v,
                            64,
                            static_cast<std::size_t>(n),
                            100,
                            false,
                            0x1f10590,
                            operation_checked_value,
                            operation_failure)) {
                        return false;
                    }
                }

                break;
            }
            case 5: {
                if (!c.asset_pointer(v, 64, 322, 0x1df2170, operation_failure)) {
                    return false;
                }

                for (std::size_t at = 72; at <= 312; at += 48) {
                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
                    if (!c.subview(v, at, 48, read_4, operation_failure, 0x1f10590)) {
                        return false;
                    }
                    if (!descriptor(c, read_4, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            default: {
                break;
            }
            }

            return c.asset_pointer(v, 408, 279, 0x1df2840, operation_failure);
        }
        bool procedural(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint16_t read_1;
            if (!c.field<std::uint16_t>(v, 24, read_1, operation_failure, 0x1f1cbf0)) {
                return false;
            }
            if (std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validated_view;
                !array(c, v, 8, read_1, 424, false, 0x1f1cbf0, validated_view, operation_failure, constraint)) {
                return false;
            }
            std::uint8_t read_2;
            if (!c.field<std::uint8_t>(v, 36, read_2, operation_failure, 0x1f1cbf0)) {
                return false;
            }
            if (std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validated_view;
                !array(c, v, 16, read_2, 108, false, 0x1f1cbf0, validated_view, operation_failure)) {
                return false;
            }
            std::uint16_t read_3;
            if (!c.field<std::uint16_t>(v, 34, read_3, operation_failure, 0x1f1cbf0)) {
                return false;
            }
            if (std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validated_view;
                !array(c, v, 40, read_3, 8, false, 0x1f1cbf0, validated_view, operation_failure)) {
                return false;
            }
            std::uint8_t read_4;
            if (!c.field<std::uint8_t>(v, 56, read_4, operation_failure, 0x1f1cbf0)) {
                return false;
            }
            if (std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validated_view;
                !array(c, v, 48, read_4, 8, false, 0x1f1cbf0, validated_view, operation_failure)) {
                return false;
            }

            return true;
        }
        bool dynamic_row(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto at : {0x120, 0x138, 0x150, 0x170, 0x188, 0x1a0}) {
                if (!c.asset_pointer(v, at, 99, 0x1ead580, operation_failure)) {
                    return false;
                }
            }
            return c.asset_pointer(v, 0x1c8, 279, 0x1df2840, operation_failure);
        }
        bool dynamic(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto [slot, count, stride] : {std::tuple{24, 16, 472},
                     std::tuple{40, 32, 16},
                     std::tuple{56, 52, 36},
                     std::tuple{72, 64, 44},
                     std::tuple{88, 80, 8}}) {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, count, read_1, operation_failure, 0x1f12730)) {
                    return false;
                }
                std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
                if (!array(c,
                        v,
                        slot,
                        read_1,
                        stride,
                        false,
                        0x1f12730,
                        operation_checked_value,
                        operation_failure,
                        slot == 24 ? Child{dynamic_row} : Child{})) {
                    return false;
                }
            }

            return true;
        }
    } // namespace
    bool bones_supports(std::uint32_t kind) {
        return kind == 96 || kind == 97;
    }
    bool walk_bones(Context &c, diagnostics::Failure &operation_failure) {
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(c.kind == 96 ? 64 : 96, read_1, operation_failure)) {
            return false;
        }
        const auto [header, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            if (c.kind == 96) {
                return procedural(c, header, operation_failure);
            }
            return dynamic(c, header, operation_failure);
        }, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
