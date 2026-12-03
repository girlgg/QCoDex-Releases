#include "structured_vehicle.hpp"
#include "source_state.hpp"

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        bool assets(SourceState &source,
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

        bool raw_vectors(SourceState &source,
            std::uint64_t descriptor,
            std::size_t pointer_offset,
            std::size_t count_offset,
            diagnostics::Failure &failure) {
            std::uint64_t count;
            std::optional<std::uint64_t> data;
            return source.value(descriptor + count_offset, 4, count, failure) &&
                source.read_array(descriptor + pointer_offset, count, 12, 3, false, data, failure);
        }

        /** @brief 03b15440：152B内嵌记录按原始u8选择3个或三组3个typed106槽。 */
        bool vehicle_trick(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            std::uint64_t selector;
            if (!source.value(header + 16, 1, selector, failure)) {
                return false;
            }
            if (selector == 0) {
                if (!assets(source, header + 24, 3, 106, failure)) {
                    return false;
                }
            } else if (selector == 1) {
                for (std::size_t group = 0; group < 3; ++group) {
                    if (!assets(source, header + 24 + group * 48, 3, 106, failure)) {
                        return false;
                    }
                }
            }
            return source.read_asset(header + 216, 62, failure);
        }

        /** @brief 03b14da0：根内5808B配置；其余标量与内嵌索引只保留原始字节。 */
        bool embedded_fields(SourceState &source, std::uint64_t fields, diagnostics::Failure &failure) {
            for (const auto offset : {816u, 824u, 880u, 888u, 896u, 1064u, 1072u, 1080u, 1088u, 1104u, 1128u}) {
                if (!source.read_asset(fields + offset, 142, failure)) {
                    return false;
                }
            }
            if (!assets(source, fields + 1320, 13, 237, failure) || !raw_vectors(source, fields, 1888, 1896, failure)) {
                return false;
            }
            for (std::size_t index = 0; index < 5; ++index) {
                if (!source.read_distribution(fields + 2016 + index * 16, failure)) {
                    return false;
                }
            }
            if (!source.read_asset(fields + 2264, 62, failure) || !assets(source, fields + 2880, 15, 143, failure) ||
                !source.read_string(fields + 4680, failure) || !source.read_string(fields + 4688, failure)) {
                return false;
            }
            for (std::size_t index = 0; index < 12; ++index) {
                if (!source.read_asset(fields + 5064 + index * 24, 95, failure)) {
                    return false;
                }
            }
            for (const auto offset :
                {5352u, 5384u, 5424u, 5456u, 5488u, 5520u, 5552u, 5584u, 5640u, 5672u, 5712u, 5744u}) {
                if (!assets(source, fields + offset, 3, 62, failure)) {
                    return false;
                }
            }
            return source.read_asset(fields + 5792, 62, failure);
        }

        bool vehicle(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            if (!source.read_string(header + 16, failure) || !source.read_string(header + 144, failure)) {
                return false;
            }
            std::uint64_t selector, count;
            if (!source.value(header + 168, 1, selector, failure) ||
                (selector == 2 && !source.read_asset(header + 176, 119, failure)) ||
                (selector == 1 && !source.read_asset(header + 176, 9, failure)) ||
                !source.value(header + 200, 4, count, failure) ||
                !source.read_fields(header + 184,
                    count,
                    24,
                    7,
                    false,
                    [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 24;
                    if (!source.read_asset(row + 8, 119, failure) || !source.read_asset(row + 16, 184, failure)) {
                        return false;
                    }
                }
                return true;
            },
                    failure) ||
                !source.read_counted_payload(header, 192, 200, 4, 4, 3, failure) ||
                !source.read_asset(header + 208, 184, failure) || !assets(source, header + 216, 2, 88, failure) ||
                !source.read_asset(header + 232, 115, failure) || !source.read_distribution(header + 264, failure) ||
                !source.read_string(header + 416, failure) || !embedded_fields(source, header + 424, failure) ||
                !source.read_asset(header + 6232, 144, failure) || !source.read_distribution(header + 6368, failure) ||
                !assets(source, header + 6448, 2, 62, failure)) {
                return false;
            }
            for (const auto offset : {6928u, 6936u, 6944u, 6952u}) {
                if (!source.read_string(header + offset, failure)) {
                    return false;
                }
            }
            for (std::size_t index = 0; index < 5; ++index) {
                const auto row = header + 7008 + index * 56;
                if (!source.read_string(row, failure) || !source.read_asset(row + 8, 61, failure) ||
                    !source.read_asset(row + 16, 88, failure)) {
                    return false;
                }
            }
            if (!assets(source, header + 7328, 2, 62, failure)) {
                return false;
            }
            for (std::size_t group = 0; group < 14; ++group) {
                for (std::size_t axis = 0; axis < 4; ++axis) {
                    if (!source.read_asset(header + 7528 + group * 88 + axis * 16, 142, failure)) {
                        return false;
                    }
                }
            }
            if (!assets(source, header + 8728, 15, 111, failure) || !assets(source, header + 8848, 6, 11, failure) ||
                !assets(source, header + 8912, 3, 39, failure) || !raw_vectors(source, header, 9232, 9240, failure) ||
                !source.read_asset(header + 9488, 200, failure)) {
                return false;
            }
            for (const auto offset : {9536u, 9544u, 9552u}) {
                if (!source.read_string(header + offset, failure)) {
                    return false;
                }
            }
            if (!source.read_asset(header + 9592, 165, failure)) {
                return false;
            }
            for (std::size_t index = 0; index < 10; ++index) {
                if (!source.read_asset(header + 9608 + index * 16, 62, failure)) {
                    return false;
                }
            }
            return source.read_asset(header + 9760, 203, failure);
        }
    }

    bool read_vehicle(SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure) {
        switch (kind) {
        case 74:
            return vehicle(source, header, failure);
        case 237:
            return vehicle_trick(source, header, failure);
        default:
            failure = {"invalid_fastfile", "Unsupported FF24 vehicle dispatch"};
            return false;
        }
    }
}
