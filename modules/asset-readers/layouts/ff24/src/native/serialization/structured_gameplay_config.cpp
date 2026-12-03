#include "structured_gameplay_config.hpp"
#include "source_state.hpp"
#include <bit>

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        bool array(SourceState &source,
            std::uint64_t slot,
            std::size_t count,
            std::size_t element_bytes,
            std::size_t alignment_mask,
            bool presence,
            diagnostics::Failure &failure) {
            std::optional<std::uint64_t> payload;
            return source.read_array(slot, count, element_bytes, alignment_mask, presence, payload, failure);
        }

        bool asset_slots(SourceState &source,
            std::uint64_t first,
            std::size_t count,
            std::uint32_t kind,
            diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!source.read_asset(first + index * 8, kind, failure)) {
                    return false;
                }
            }
            return true;
        }

        /** @brief 03b128d0：每520B行有65个typed62槽，末尾字节区另在流11。 */
        bool surface_effects(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            std::uint64_t present, raw_count;
            if (!source.value(header + 8, 8, present, failure) || !source.value(header + 16, 4, raw_count, failure)) {
                return false;
            }
            const auto count = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(raw_count));
            if (present && count < 0) {
                failure = {"invalid_fastfile", "FF24 surfacefx has a negative row count"};
                return false;
            }
            if (!source.read_fields(header + 8,
                    static_cast<std::size_t>(count),
                    520,
                    7,
                    true,
                    [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::int32_t index = 0; index < count; ++index) {
                    if (!asset_slots(source, rows + static_cast<std::size_t>(index) * 520, 65, 62, failure)) {
                        return false;
                    }
                }
                return true;
            },
                    failure)) {
                return false;
            }
            return source.push_stream(11, failure) &&
                source.read_counted_payload(header, 24, 32, 4, 1, 3, failure, true) && source.pop_stream(failure);
        }

        /** @brief 03ada530/03ada420：sight条件的两种内嵌布局，不创建独立资产帧。 */
        bool sight_condition(
            SourceState &source, std::uint64_t condition, bool with_rows, diagnostics::Failure &failure) {
            if (!array(source, condition, 1, 40, 3, false, failure)) {
                return false;
            }
            return !with_rows || source.read_counted_payload(condition, 16, 8, 4, 20, 3, failure, true);
        }

        /** @brief 03b0a8c0：i32数量的152B行，selector位于+40，条件结构内嵌在+48。 */
        bool sight(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            std::uint64_t present, raw_count;
            if (!source.value(header + 32, 8, present, failure) || !source.value(header + 40, 4, raw_count, failure)) {
                return false;
            }
            const auto count = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(raw_count));
            if (present && count < 0) {
                failure = {"invalid_fastfile", "FF24 sightconfig has a negative row count"};
                return false;
            }
            return source.read_fields(header + 32,
                static_cast<std::size_t>(count),
                152,
                7,
                true,
                [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::int32_t index = 0; index < count; ++index) {
                    const auto row = rows + static_cast<std::size_t>(index) * 152;
                    std::uint64_t selector;
                    if (!source.check_cancel(failure) || !source.value(row + 40, 1, selector, failure)) {
                        return false;
                    }
                    if ((selector == 1 || selector == 2) &&
                        !sight_condition(source, row + 48, selector == 2, failure)) {
                        return false;
                    }
                }
                return true;
            },
                failure);
        }

        /** @brief 03b02110/03aeb070：reticle的presence描述符及其普通image槽数组。 */
        bool reticle(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            if (!source.read_string(header + 8, failure) || !source.read_string(header + 16, failure) ||
                !source.read_fields(
                    header + 56, 1, 16, 7, true, [&](std::uint64_t descriptor, diagnostics::Failure &failure) {
                return source.read_images(descriptor, failure);
            }, failure)) {
                return false;
            }
            return source.read_string(header + 72, failure);
        }

        /** @brief 03adfc60：24B行依据根flag选择typed7或递归typed116，不解释混合权重。 */
        bool blend_space(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            std::uint64_t count, flags;
            if (!source.value(header + 40, 4, count, failure) || !source.value(header + 76, 1, flags, failure) ||
                !source.read_fields(
                    header + 32, count, 24, 7, false, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_asset(rows + index * 24, flags & 2 ? 116 : 7, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure)) {
                return false;
            }
            std::uint64_t triangle_count;
            return source.value(header + 56, 4, triangle_count, failure) &&
                array(source, header + 48, triangle_count, 4, 3, false, failure);
        }
    }

    bool read_gameplay_config(
        SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure) {
        switch (kind) {
        case 54:
            // 03aead0b：24B根内的typed21槽。
            return source.read_asset(header + 16, 21, failure);
        case 55:
            // 03aea51b：32B根内的typed21槽。
            return source.read_asset(header + 8, 21, failure);
        case 58:
            // 03ae9400：固定41个xanim槽，其余两组为presence原始8B值。
            return source.read_fields(header + 24,
                       41,
                       8,
                       7,
                       false,
                       [&](std::uint64_t slots, diagnostics::Failure &failure) {
                return asset_slots(source, slots, 41, 7, failure);
            },
                       failure) &&
                source.read_counted_payload(header, 144, 140, 2, 8, 3, failure) &&
                source.read_counted_payload(header, 152, 142, 2, 8, 3, failure);
        case 64:
            return surface_effects(source, header, failure);
        case 73:
            // 03b13760：十个VFX槽、递归tracer槽、material槽按原顺序读取。
            return asset_slots(source, header + 16, 10, 62, failure) && source.read_asset(header + 200, 73, failure) &&
                source.read_asset(header + 216, 11, failure);
        case 81:
            return asset_slots(source, header + 8, 2, 11, failure) && asset_slots(source, header + 48, 2, 62, failure);
        case 82:
            return source.read_asset(header + 16, 62, failure) && source.read_asset(header + 32, 62, failure) &&
                source.read_string(header + 40, failure);
        case 88:
            // 03ae082e：624B根中内嵌分布描述符在+296；其它字段无额外BODY读取。
            return source.read_distribution(header + 296, failure);
        case 90:
            return asset_slots(source, header + 16, 4, 91, failure);
        case 98:
            return sight(source, header, failure);
        case 99:
            // 03b0aab0：四组各18个内嵌typed98槽，组宽144B。
            return asset_slots(source, header + 8, 72, 98, failure);
        case 105:
            return reticle(source, header, failure);
        case 109:
            return source.read_asset(header + 8, 77, failure) && source.read_string(header + 16, failure) &&
                source.read_string(header + 24, failure);
        case 111:
            for (const auto offset : {264u, 328u, 440u, 504u}) {
                if (!source.read_asset(header + offset, 91, failure)) {
                    return false;
                }
            }
            return true;
        case 112:
            return source.read_asset(header + 16, 58, failure) && source.read_string(header + 24, failure);
        case 116:
            return blend_space(source, header, failure);
        case 118:
            // 03ae0890：12个image槽、末尾image、两个VFX槽和typed232。
            return asset_slots(source, header + 16, 12, 21, failure) && source.read_asset(header + 112, 21, failure) &&
                source.read_asset(header + 416, 62, failure) && source.read_asset(header + 448, 62, failure) &&
                source.read_asset(header + 456, 232, failure);
        default:
            failure = {"invalid_fastfile", "Unsupported FF24 gameplay configuration dispatch"};
            return false;
        }
    }
}
