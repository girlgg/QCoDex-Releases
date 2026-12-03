#include "structured_gameplay_packages.hpp"
#include "source_state.hpp"

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        bool raw_array(SourceState &source,
            std::uint64_t slot,
            std::size_t count,
            std::size_t element_bytes,
            std::size_t alignment_mask,
            bool presence,
            diagnostics::Failure &failure) {
            std::optional<std::uint64_t> data;
            return source.read_array(slot, count, element_bytes, alignment_mask, presence, data, failure);
        }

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

        /** @brief 16B或24B表行中分别有一组或两组u16数量的presence原始8B值。 */
        bool value_tables(
            SourceState &source, std::uint64_t rows, std::size_t count, bool pairs, diagnostics::Failure &failure) {
            const auto row_bytes = pairs ? 24u : 16u;
            for (std::size_t index = 0; index < count; ++index) {
                const auto row = rows + index * row_bytes;
                if (!source.check_cancel(failure) || !source.read_counted_payload(row, 8, 4, 2, 8, 3, failure) ||
                    (pairs && !source.read_counted_payload(row, 16, 6, 2, 8, 3, failure))) {
                    return false;
                }
            }
            return true;
        }

        bool presence_tables(
            SourceState &source, std::uint64_t slot, std::size_t count, bool pairs, diagnostics::Failure &failure) {
            return source.read_fields(
                slot, count, pairs ? 24 : 16, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                return value_tables(source, rows, count, pairs, failure);
            }, failure);
        }

        /** @brief 03b11d10：992B动画包行，前段typed数组与后段原始值表分别读取。 */
        bool suit_animation_row(SourceState &source, std::uint64_t row, diagnostics::Failure &failure) {
            std::uint64_t animation_count, gesture_count;
            if (!source.value(row + 8, 4, animation_count, failure) ||
                !source.read_fields(row,
                    animation_count,
                    24,
                    7,
                    false,
                    [&](std::uint64_t animations, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < animation_count; ++index) {
                    if (!source.read_asset(animations + index * 24, 7, failure)) {
                        return false;
                    }
                }
                return true;
            },
                    failure) ||
                !source.value(row + 32, 4, gesture_count, failure) ||
                !source.read_fields(row + 16,
                    gesture_count,
                    8,
                    7,
                    false,
                    [&](std::uint64_t slots, diagnostics::Failure &failure) {
                return assets(source, slots, gesture_count, 58, failure);
            },
                    failure) ||
                !raw_array(source, row + 24, gesture_count, 1, 7, false, failure) ||
                !source.read_asset(row + 40, 111, failure) || !value_tables(source, row + 48, 13, true, failure) ||
                !value_tables(source, row + 360, 11, false, failure) ||
                !value_tables(source, row + 536, 11, false, failure) ||
                !value_tables(source, row + 712, 11, true, failure)) {
                return false;
            }
            return true;
        }

        bool suit_animation(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            return source.read_fields(header + 8,
                       8,
                       992,
                       7,
                       false,
                       [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < 8; ++index) {
                    if (!suit_animation_row(source, rows + index * 992, failure)) {
                        return false;
                    }
                }
                return true;
            },
                       failure) &&
                assets(source, header + 16, 5, 58, failure);
        }

        /** @brief 03b16e70：1696B根含固定presence数组、四组值表及24组独立子表。 */
        bool animation_package(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            if (!source.read_fields(header + 8,
                    2052,
                    8,
                    7,
                    true,
                    [&](std::uint64_t slots, diagnostics::Failure &failure) {
                return assets(source, slots, 2052, 7, failure);
            },
                    failure) ||
                !raw_array(source, header + 16, 718, 1, 1, true, failure) ||
                !assets(source, header + 24, 5, 58, failure) || !source.read_asset(header + 104, 127, failure) ||
                !source.read_fields(header + 120,
                    8,
                    8,
                    7,
                    true,
                    [&](std::uint64_t slots, diagnostics::Failure &failure) {
                return assets(source, slots, 8, 116, failure);
            },
                    failure) ||
                !presence_tables(source, header + 128, 13, true, failure) ||
                !presence_tables(source, header + 136, 11, false, failure) ||
                !presence_tables(source, header + 144, 11, false, failure) ||
                !presence_tables(source, header + 152, 11, true, failure)) {
                return false;
            }
            for (std::size_t group = 0; group < 24; ++group) {
                if (!source.read_fields(header + 216 + group * 64,
                        8,
                        16,
                        7,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < 8; ++index) {
                        if (!source.read_counted_payload(rows + index * 16, 8, 0, 4, 8, 3, failure, true)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure)) {
                    return false;
                }
            }
            return true;
        }

        /** @brief 03b1ed30：1400B私有声音包块的CString、typed204和原序typed200引用。 */
        bool sound_package_block(SourceState &source, std::uint64_t block, diagnostics::Failure &failure) {
            if (!source.read_string(block, failure) || !source.read_asset(block + 1264, 204, failure)) {
                return false;
            }
            for (const auto offset : {1272u,
                     1280u,
                     1288u,
                     1296u,
                     1304u,
                     1320u,
                     1328u,
                     1312u,
                     1336u,
                     1344u,
                     1352u,
                     1360u,
                     1368u,
                     1376u,
                     1384u,
                     1392u}) {
                if (!source.read_asset(block + offset, 200, failure)) {
                    return false;
                }
            }
            return true;
        }

        bool sound_package(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            if (!source.read_fields(header + 8,
                    1,
                    1400,
                    7,
                    true,
                    [&](std::uint64_t block, diagnostics::Failure &failure) {
                return sound_package_block(source, block, failure);
            },
                    failure) ||
                !assets(source, header + 16, 2, 93, failure) ||
                !source.read_fields(header + 32,
                    32,
                    8,
                    7,
                    true,
                    [&](std::uint64_t slots, diagnostics::Failure &failure) {
                return assets(source, slots, 32, 238, failure);
            },
                    failure) ||
                !assets(source, header + 40, 2, 39, failure)) {
                return false;
            }
            for (const auto offset : {80u, 88u, 96u, 168u, 176u, 232u}) {
                if (!source.read_string(header + offset, failure)) {
                    return false;
                }
            }
            return assets(source, header + 328, 2, 198, failure);
        }

        /** @brief 03b1f0e0：392B私有VFX块，23+23个typed62及中间32个typed199槽。 */
        bool effect_package_block(SourceState &source, std::uint64_t block, diagnostics::Failure &failure) {
            return assets(source, block, 23, 62, failure) &&
                source.read_fields(block + 184,
                    32,
                    8,
                    7,
                    true,
                    [&](std::uint64_t slots, diagnostics::Failure &failure) {
                return assets(source, slots, 32, 199, failure);
            },
                    failure) &&
                assets(source, block + 192, 23, 62, failure) && source.read_asset(block + 384, 94, failure);
        }

        bool effect_package(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            return source.read_fields(
                header + 8, 1, 392, 7, true, [&](std::uint64_t block, diagnostics::Failure &failure) {
                return effect_package_block(source, block, failure);
            }, failure);
        }

        bool behavior_tree(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            std::uint64_t count;
            if (!source.value(header + 12, 2, count, failure) ||
                !source.read_fields(
                    header + 16, count, 48, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_string(rows + index * 48, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure)) {
                return false;
            }
            // 节点/条件里的脚本索引均在固定行内，不追加读取4B索引或改变其值。
            return source.read_counted_payload(header, 32, 24, 2, 4, 3, failure) &&
                source.read_counted_payload(header, 40, 24, 2, 16, 7, failure) &&
                source.read_counted_payload(header, 56, 48, 2, 16, 3, failure);
        }
    }

    bool read_gameplay_package(
        SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure) {
        switch (kind) {
        case 87:
            return suit_animation(source, header, failure);
        case 92:
            return animation_package(source, header, failure);
        case 93:
            return sound_package(source, header, failure);
        case 94:
            return effect_package(source, header, failure);
        case 96:
            return behavior_tree(source, header, failure);
        default:
            failure = {"invalid_fastfile", "Unsupported FF24 gameplay package dispatch"};
            return false;
        }
    }
}
