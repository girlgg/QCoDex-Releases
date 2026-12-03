#include "structured_ai_markup.hpp"
#include "structured_table_fields.hpp"

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        using namespace table_fields;

        /** @brief 03ad9b70：已读32B树节点的+24是固定四个子节点槽的presence数组。 */
        bool markup_tree(
            SourceState &source, std::uint64_t node, diagnostics::Failure &failure, std::size_t depth = 0) {
            if (!source.check_cancel(failure)) {
                return false;
            }
            if (depth >= 256) {
                failure = {"invalid_fastfile", "FF24 markup tree exceeds the serialization nesting limit"};
                return false;
            }
            return source.read_fields(
                node + 24, 4, 8, 7, true, [&](std::uint64_t children, diagnostics::Failure &failure) {
                for (std::size_t child = 0; child < 4; ++child) {
                    if (!source.read_fields(children + child * 8,
                            1,
                            32,
                            7,
                            false,
                            [&](std::uint64_t record, diagnostics::Failure &failure) {
                        return markup_tree(source, record, failure, depth + 1);
                    },
                            failure)) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }

        /** @brief 03adbe30 / 03ae6140：24B几何描述中的presence原始16B数组。 */
        bool markup_geometry(SourceState &source,
            std::uint64_t header,
            std::size_t pointer_offset,
            std::size_t count_offset,
            diagnostics::Failure &failure) {
            return counted_fields(source,
                header,
                pointer_offset,
                count_offset,
                4,
                24,
                7,
                true,
                true,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!counted_bytes(source, rows + index * 24, 0, 8, 4, 16, 3, true, true, failure)) {
                        return false;
                    }
                }
                return true;
            },
                failure);
        }

        /** @brief 03ae5fb0：136B描述只有三组原始数组；脚本索引已经在固定字节中。 */
        bool markup_descriptions(SourceState &source,
            std::uint64_t header,
            std::size_t pointer_offset,
            std::size_t count_offset,
            diagnostics::Failure &failure) {
            return counted_fields(source,
                header,
                pointer_offset,
                count_offset,
                4,
                136,
                7,
                true,
                true,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 136;
                    if (!counted_bytes(source, row, 32, 40, 4, 4, 3, true, true, failure) ||
                        !counted_bytes(source, row, 48, 56, 4, 4, 3, true, true, failure) ||
                        !counted_bytes(source, row, 120, 128, 4, 8, 3, true, true, failure)) {
                        return false;
                    }
                }
                return true;
            },
                failure);
        }

        /** @brief 03ae60f0：104B分组的几何、描述与40B索引行，按文件顺序读取。 */
        bool markup_groups(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            return counted_fields(source,
                header,
                168,
                160,
                4,
                104,
                7,
                true,
                true,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 104;
                    if (!source.check_cancel(failure) || !markup_geometry(source, row, 0, 8, failure) ||
                        !markup_descriptions(source, row, 48, 56, failure) ||
                        !counted_fields(source,
                            row,
                            72,
                            80,
                            4,
                            40,
                            7,
                            true,
                            true,
                            [&](std::uint64_t indices, std::size_t index_count, diagnostics::Failure &failure) {
                        for (std::size_t entry = 0; entry < index_count; ++entry) {
                            const auto record = indices + entry * 40;
                            if (!counted_bytes(source, record, 0, 8, 4, 4, 3, true, true, failure) ||
                                !counted_bytes(source, record, 16, 24, 4, 4, 3, true, true, failure)) {
                                return false;
                            }
                        }
                        return true;
                    },
                            failure) ||
                        !counted_bytes(source, row, 88, 96, 4, 4, 3, true, true, failure)) {
                        return false;
                    }
                }
                return true;
            },
                failure);
        }
    }

    bool read_ai_markup(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03adbd10 / 03adc340：88B交互行中的三个脚本索引数组与typed157。
        if (!counted_fields(source,
                header,
                16,
                8,
                4,
                88,
                7,
                true,
                true,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                const auto row = rows + index * 88;
                if (!counted_bytes(source, row, 32, 28, 4, 4, 3, true, true, failure) ||
                    !counted_bytes(source, row, 48, 40, 4, 4, 3, true, true, failure) ||
                    !counted_bytes(source, row, 64, 56, 4, 4, 3, true, true, failure) ||
                    !source.read_asset(row + 72, 157, failure)) {
                    return false;
                }
            }
            return true;
        },
                failure) ||
            !counted_bytes(source, header, 24, 32, 2, 16, 3, true, false, failure) ||
            !markup_tree(source, header + 40, failure) ||
            !counted_fields(source,
                header,
                88,
                80,
                4,
                48,
                7,
                true,
                true,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                const auto row = rows + index * 48;
                if (!markup_geometry(source, row, 0, 8, failure) ||
                    !counted_bytes(source, row, 16, 24, 4, 4, 3, true, true, failure)) {
                    return false;
                }
            }
            return true;
        },
                failure)) {
            return false;
        }
        return counted_bytes(source, header, 104, 96, 4, 4, 1, true, true, failure) &&
            counted_bytes(source, header, 120, 112, 4, 4, 1, true, true, failure) &&
            counted_bytes(source, header, 136, 128, 4, 4, 1, true, true, failure) &&
            counted_bytes(source, header, 152, 144, 4, 72, 3, true, true, failure) &&
            markup_groups(source, header, failure) && markup_descriptions(source, header, 184, 176, failure);
    }

    bool read_generated_ai_markup(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03adc070：两组独立presence槽，均使用u32@8数量，不解释索引语义。
        return counted_bytes(source, header, 16, 8, 4, 4, 3, true, false, failure) &&
            counted_bytes(source, header, 24, 8, 4, 4, 3, true, false, failure);
    }
}
