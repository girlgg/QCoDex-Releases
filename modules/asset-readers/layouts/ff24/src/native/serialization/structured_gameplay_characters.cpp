#include "structured_gameplay_characters.hpp"
#include "source_state.hpp"
#include "structured_scripts.hpp"
#include <bit>

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        bool payload(SourceState &source,
            std::uint64_t slot,
            std::size_t count,
            std::size_t element_bytes,
            std::size_t alignment_mask,
            diagnostics::Failure &failure) {
            std::optional<std::uint64_t> data;
            return source.read_array(slot, count, element_bytes, alignment_mask, false, data, failure);
        }

        bool references(SourceState &source,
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

        /** @brief 只在实际presence数组需要消费数量时核验i32，不让空槽解释无关字段。 */
        bool signed_presence_count(SourceState &source,
            std::uint64_t slot,
            std::uint64_t count_at,
            std::size_t &count,
            diagnostics::Failure &failure) {
            std::uint64_t present, raw_count;
            if (!source.value(slot, 8, present, failure)) {
                return false;
            }
            if (!present) {
                count = 0;
                return true;
            }
            if (!source.value(count_at, 4, raw_count, failure)) {
                return false;
            }
            const auto signed_count = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(raw_count));
            if (signed_count < 0) {
                failure = {"invalid_fastfile", "FF24 gameplay presence array has a negative row count"};
                return false;
            }
            count = static_cast<std::size_t>(signed_count);
            return true;
        }

        /** @brief 03ae0df0：32B角色集合内的presence typed66数组与并行u32数组。 */
        bool character_group(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            std::size_t count;
            return signed_presence_count(source, header + 8, header + 4, count, failure) &&
                source.read_fields(header + 8,
                    count,
                    8,
                    7,
                    true,
                    [&](std::uint64_t rows, diagnostics::Failure &failure) {
                return references(source, rows, count, 66, failure);
            },
                    failure) &&
                source.read_counted_payload(header, 24, 4, 4, 4, 3, failure, true);
        }

        bool ai_type(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            if (!source.read_asset(header + 8, 201, failure) || !source.read_asset(header + 16, 203, failure) ||
                !source.read_asset(header + 24, 207, failure) || !source.read_asset(header + 32, 205, failure) ||
                !source.read_asset(header + 40, 223, failure) || !source.read_string(header + 48, failure) ||
                !source.read_asset(header + 80, 130, failure) || !read_script_object(source, header + 160, failure)) {
                return false;
            }
            std::size_t count;
            if (!signed_presence_count(source, header + 232, header + 192, count, failure) ||
                !source.read_fields(
                    header + 232, count, 32, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!character_group(source, rows + index * 32, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure)) {
                return false;
            }
            return character_group(source, header + 200, failure);
        }

        /** @brief 03b12040：3040B头内的固定typed槽，严格保留原读取顺序和槽间距。 */
        bool suit(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            if (!source.read_asset(header + 32, 88, failure) || !references(source, header + 704, 8, 87, failure) ||
                !source.read_asset(header + 768, 101, failure) || !source.read_asset(header + 776, 100, failure) ||
                !references(source, header + 808, 2, 77, failure)) {
                return false;
            }
            for (const auto offset : {1120u, 1144u, 1168u, 1176u, 1184u, 1192u, 1216u}) {
                if (!source.read_asset(header + offset, 90, failure)) {
                    return false;
                }
            }
            if (!references(source, header + 1224, 4, 201, failure) ||
                !references(source, header + 1256, 12, 95, failure) ||
                !references(source, header + 1352, 7, 62, failure) ||
                !references(source, header + 1408, 7, 62, failure)) {
                return false;
            }
            for (std::size_t index = 0; index < 8; ++index) {
                if (!source.read_asset(header + 1472 + index * 16, 62, failure)) {
                    return false;
                }
            }
            if (!source.read_asset(header + 1592, 111, failure) || !references(source, header + 1688, 4, 9, failure) ||
                !source.read_asset(header + 1768, 111, failure)) {
                return false;
            }
            for (const auto offset : {1856u, 1872u, 1888u, 1904u, 1920u, 1936u, 1952u, 1976u, 1992u}) {
                if (!source.read_asset(header + offset, 91, failure)) {
                    return false;
                }
            }
            if (!source.read_asset(header + 2104, 111, failure)) {
                return false;
            }
            for (const auto offset : {2192u,
                     2208u,
                     2224u,
                     2240u,
                     2256u,
                     2272u,
                     2288u,
                     2312u,
                     2328u,
                     2448u,
                     2456u,
                     2472u,
                     2480u,
                     2496u,
                     2504u,
                     2512u,
                     2520u,
                     2528u}) {
                if (!source.read_asset(header + offset, 91, failure)) {
                    return false;
                }
            }
            if (!source.read_asset(header + 2544, 111, failure) || !references(source, header + 2552, 4, 9, failure) ||
                !references(source, header + 2592, 7, 142, failure) ||
                !references(source, header + 2656, 5, 142, failure)) {
                return false;
            }
            for (const auto first : {2776u, 2888u}) {
                if (!references(source, header + first, 12, 200, failure) ||
                    !source.read_asset(header + first + 96, 207, failure) ||
                    !source.read_asset(header + first + 104, 203, failure)) {
                    return false;
                }
            }
            return true;
        }

        /** @brief 03ae1e50：三层ordinary/sentinel绑定数组；只在最后一层读取4B原始索引。 */
        bool cloth_bindings(
            SourceState &source, std::uint64_t descriptor, unsigned remaining, diagnostics::Failure &failure) {
            std::uint64_t count;
            if (!source.value(descriptor + 8, 4, count, failure)) {
                return false;
            }
            if (!remaining) {
                return payload(source, descriptor, count, 4, 3, failure);
            }
            return source.read_fields(
                descriptor, count, 16, 7, false, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!cloth_bindings(source, rows + index * 16, remaining - 1, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }

        bool cloth(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            if (!source.read_counted_payload(header, 16, 12, 4, 1, 15, failure) ||
                !cloth_bindings(source, header + 32, 2, failure) || !source.read_string(header + 48, failure)) {
                return false;
            }
            std::uint64_t count, raw_count = 0;
            if (!source.value(header + 72, 4, count, failure) ||
                !source.read_fields(header + 64,
                    count,
                    24,
                    7,
                    false,
                    [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_string(rows + index * 24 + 8, failure)) {
                        return false;
                    }
                }
                return true;
            },
                    failure) ||
                !source.value(header + 128, 4, raw_count, failure)) {
                return false;
            }
            return payload(source, header + 120, raw_count, 32, 7, failure);
        }

        /** @brief 03b23d80：24B camera轨道描述符的名称及i32数量28B记录。 */
        bool camera_track(SourceState &source, std::uint64_t descriptor, diagnostics::Failure &failure) {
            return source.read_string(descriptor, failure) &&
                source.read_counted_payload(descriptor, 16, 8, 4, 28, 3, failure, true);
        }

        bool camera_motion(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            if (!source.read_string(header + 8, failure) ||
                !source.read_fields(
                    header + 72, 1, 24, 7, true, [&](std::uint64_t descriptor, diagnostics::Failure &failure) {
                return camera_track(source, descriptor, failure);
            }, failure)) {
                return false;
            }
            std::size_t count;
            if (!signed_presence_count(source, header + 80, header + 28, count, failure) ||
                !source.read_fields(header + 80,
                    count,
                    40,
                    7,
                    true,
                    [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 40;
                    if (!source.read_string(row, failure) ||
                        !source.read_counted_payload(row, 24, 12, 4, 48, 3, failure, true)) {
                        return false;
                    }
                }
                return true;
            },
                    failure) ||
                !source.read_counted_payload(header, 88, 32, 4, 16, 3, failure, true) ||
                !signed_presence_count(source, header + 96, header + 40, count, failure) ||
                !source.read_fields(
                    header + 96, count, 16, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_string(rows + index * 16, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure)) {
                return false;
            }
            std::uint64_t notifications;
            return source.value(header + 112, 1, notifications, failure) &&
                source.read_notifications(header + 104, notifications, true, failure);
        }
    }

    bool read_gameplay_character(
        SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure) {
        switch (kind) {
        case 65:
            return ai_type(source, header, failure);
        case 86:
            return suit(source, header, failure);
        case 110:
            return cloth(source, header, failure);
        case 117:
            return camera_motion(source, header, failure);
        default:
            failure = {"invalid_fastfile", "Unsupported FF24 gameplay character dispatch"};
            return false;
        }
    }
}
