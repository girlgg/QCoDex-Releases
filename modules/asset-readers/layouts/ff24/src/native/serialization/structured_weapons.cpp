#include "structured_weapons.hpp"
#include "source_state.hpp"
#include <bit>

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        /** @brief attachment与weapon共同的参数结构；固定标量保留在原始头中，typed资产交回来源状态。 */
        class WeaponsReader {
        public:
            WeaponsReader(SourceState &source, diagnostics::Failure &failure) : source(source), failure(failure) {}

            bool attachment(std::uint64_t header) {
                if (!source.read_string(header + 8, failure) || !source.read_string(header + 16, failure) ||
                    !source.read_fields(header + 40,
                        1,
                        336,
                        7,
                        false,
                        [&](std::uint64_t fields, diagnostics::Failure &) {
                    return attachment_parameters(fields);
                },
                        failure) ||
                    !asset_array(header, 56, 48, 4, 164) || !source.read_asset(header + 280, 21, failure) ||
                    !assets(header + 288, 2, 39) || !raw(header, 408, 400, 4, 4, 3) ||
                    !raw(header, 424, 416, 4, 4, 3) || !raw(header, 440, 436, 4, 4, 3) ||
                    !assets(header + 456, 20, 60) ||
                    !source.read_fields(header + 624,
                        20,
                        16,
                        7,
                        false,
                        [&](std::uint64_t rows, diagnostics::Failure &) {
                    for (std::size_t index = 0; index < 20; ++index) {
                        if (!source.read_string(rows + index * 16, failure) ||
                            !source.read_string(rows + index * 16 + 8, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) ||
                    !assets(header + 344, 3, 9) || !asset_array(header, 376, 372, 4, 9) ||
                    !asset_array(header, 384, 372, 4, 9) || !raw(header, 648, 640, 4, 4, 3) ||
                    !raw(header, 664, 656, 4, 4, 3) || !raw(header, 680, 672, 4, 4, 3) ||
                    !asset_array(header, 688, 332, 4, 105) || !asset_array(header, 696, 336, 4, 105)) {
                    return false;
                }
                return attachment_optional(header);
            }

            bool weapon(std::uint64_t header) {
                if (!source.read_string(header + 8, failure) ||
                    !source.read_fields(header + 32,
                        1,
                        16472,
                        7,
                        false,
                        [&](std::uint64_t fields, diagnostics::Failure &) {
                    return weapon_definition(fields);
                },
                        failure) ||
                    !source.read_asset(header + 40, 61, failure) || !source.read_string(header + 64, failure) ||
                    !source.read_string(header + 72, failure) || !fixed(header + 80, 128, 3) ||
                    !attachment_groups(header + 88)) {
                    return false;
                }
                for (std::size_t index = 0; index < 17; ++index) {
                    const auto descriptor = header + 360 + index * 16;
                    std::uint64_t count;
                    if (!source.value(descriptor, 4, count, failure) ||
                        !source.read_fields(
                            descriptor + 8, count, 32, 7, false, [&](std::uint64_t rows, diagnostics::Failure &) {
                        return assets(rows, count * 4, 142);
                    }, failure)) {
                        return false;
                    }
                }
                return attachment_groups(header + 704) && variants(header + 976) && raw(header, 1008, 1004, 4, 4, 3) &&
                    raw(header, 1016, 1004, 4, 4, 3) && script_index_pairs(header, 1032, 1024) &&
                    script_index_pairs(header, 1048, 1040) &&
                    source.read_counted_payload(header, 1064, 1056, 1, 8, 7, failure) && assets(header + 1264, 3, 11) &&
                    assets(header + 1288, 3, 21) && source.read_string(header + 1344, failure) &&
                    source.read_string(header + 1352, failure) && source.read_string(header + 1368, failure) &&
                    source.read_string(header + 1376, failure) && source.read_string(header + 1384, failure) &&
                    source.read_fields(
                        header + 1392, 1, 16, 7, true, [&](std::uint64_t descriptor, diagnostics::Failure &) {
                    return source.read_images(descriptor, failure);
                }, failure);
            }

        private:
            SourceState &source;
            diagnostics::Failure &failure;

            bool bytes(std::uint64_t slot,
                std::size_t count,
                std::size_t element_bytes,
                std::size_t mask,
                bool presence = false) {
                std::optional<std::uint64_t> data;
                return source.read_array(slot, count, element_bytes, mask, presence, data, failure);
            }

            bool fixed(std::uint64_t slot, std::size_t byte_count, std::size_t mask, bool presence = false) {
                return bytes(slot, 1, byte_count, mask, presence);
            }

            bool raw(std::uint64_t header,
                std::size_t pointer_offset,
                std::size_t count_offset,
                std::size_t count_width,
                std::size_t element_bytes,
                std::size_t mask) {
                std::uint64_t count;
                return source.value(header + count_offset, count_width, count, failure) &&
                    bytes(header + pointer_offset, count, element_bytes, mask);
            }

            bool assets(std::uint64_t first, std::size_t count, std::uint32_t kind) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_asset(first + index * 8, kind, failure)) {
                        return false;
                    }
                }
                return true;
            }

            bool asset_array(std::uint64_t header,
                std::size_t pointer_offset,
                std::size_t count_offset,
                std::size_t count_width,
                std::uint32_t kind) {
                std::uint64_t count;
                return source.value(header + count_offset, count_width, count, failure) &&
                    source.read_fields(
                        header + pointer_offset, count, 8, 7, false, [&](std::uint64_t rows, diagnostics::Failure &) {
                    return assets(rows, count, kind);
                }, failure);
            }

            /** @brief 03b1b7a0：336B头含42个presence参数块，各块仅有固定标量，均mask3。 */
            bool attachment_parameters(std::uint64_t header) {
                return fixed(header, 32, 3, true) && fixed(header + 8, 48, 3, true) &&
                    fixed(header + 16, 16, 3, true) && fixed(header + 24, 12, 3, true) &&
                    fixed(header + 32, 16, 3, true) && fixed(header + 40, 12, 3, true) &&
                    fixed(header + 48, 16, 3, true) && fixed(header + 56, 16, 3, true) &&
                    fixed(header + 64, 32, 3, true) && fixed(header + 72, 32, 3, true) &&
                    fixed(header + 80, 32, 3, true) && fixed(header + 88, 32, 3, true) &&
                    fixed(header + 96, 24, 3, true) && fixed(header + 104, 8, 3, true) &&
                    fixed(header + 112, 12, 3, true) && fixed(header + 120, 12, 3, true) &&
                    fixed(header + 128, 16, 3, true) && fixed(header + 136, 12, 3, true) &&
                    fixed(header + 144, 20, 3, true) && fixed(header + 152, 20, 3, true) &&
                    fixed(header + 160, 32, 3, true) && fixed(header + 168, 64, 3, true) &&
                    fixed(header + 176, 64, 3, true) && fixed(header + 184, 124, 3, true) &&
                    fixed(header + 192, 124, 3, true) && fixed(header + 200, 24, 3, true) &&
                    fixed(header + 208, 8, 3, true) && fixed(header + 216, 8, 3, true) &&
                    fixed(header + 224, 8, 3, true) && fixed(header + 232, 8, 3, true) &&
                    fixed(header + 240, 8, 3, true) && fixed(header + 248, 8, 3, true) &&
                    fixed(header + 256, 8, 3, true) && fixed(header + 264, 8, 3, true) &&
                    fixed(header + 272, 8, 3, true) && fixed(header + 280, 8, 3, true) &&
                    fixed(header + 288, 8, 3, true) && fixed(header + 296, 8, 3, true) &&
                    fixed(header + 304, 8, 3, true) && fixed(header + 312, 8, 3, true) &&
                    fixed(header + 320, 8, 3, true) && fixed(header + 328, 8, 3, true);
            }

            /** @brief 03ad9650：112B内嵌参数中四个typed11、四个typed21与一个CString。 */
            bool fields112(std::uint64_t header) {
                return assets(header, 4, 11) && assets(header + 32, 4, 21) && source.read_string(header + 88, failure);
            }

            /** @brief 03adf250：40B曲线两组presence浮点数组共用i32数量。 */
            bool curve(std::uint64_t header) {
                return source.read_counted_payload(header, 8, 0, 4, 4, 3, failure, true) &&
                    source.read_counted_payload(header, 16, 0, 4, 4, 3, failure, true);
            }

            /** @brief 03b1e7e0：104B参数行的四组presence数组，数量均为u32。 */
            bool four_arrays(std::uint64_t header) {
                return source.read_counted_payload(header, 32, 28, 4, 4, 3, failure) &&
                    source.read_counted_payload(header, 48, 40, 4, 4, 3, failure) &&
                    source.read_counted_payload(header, 80, 76, 4, 4, 3, failure) &&
                    source.read_counted_payload(header, 96, 88, 4, 4, 3, failure);
            }

            bool material_pair(std::uint64_t slot) {
                return source.read_fields(slot, 1, 80, 7, false, [&](std::uint64_t header, diagnostics::Failure &) {
                    return assets(header, 2, 142);
                }, failure);
            }

            bool attachment_groups(std::uint64_t header) {
                for (std::size_t index = 0; index < 17; ++index) {
                    if (!asset_array(header + index * 16, 8, 0, 4, 60)) {
                        return false;
                    }
                }
                return true;
            }

            /** @brief 03b1c730：24B描述符的typed163数组及普通340B参数块的指针数组。 */
            bool variants(std::uint64_t header) {
                std::uint64_t count;
                return asset_array(header, 8, 0, 4, 163) && source.value(header, 4, count, failure) &&
                    source.read_fields(
                        header + 16, count, 8, 7, false, [&](std::uint64_t rows, diagnostics::Failure &) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!fixed(rows + index * 8, 340, 3)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }

            /** @brief 03af9140/03af92b0：presence的24B行，两组ordinary脚本索引数组共用u32数量。 */
            bool script_index_pairs(std::uint64_t header, std::size_t pointer_offset, std::size_t count_offset) {
                std::uint64_t count;
                return source.value(header + count_offset, 4, count, failure) &&
                    source.read_fields(
                        header + pointer_offset, count, 24, 7, true, [&](std::uint64_t rows, diagnostics::Failure &) {
                    for (std::size_t index = 0; index < count; ++index) {
                        const auto row = rows + index * 24;
                        if (!raw(row, 8, 0, 4, 4, 3) || !raw(row, 16, 0, 4, 4, 3)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }

            /** @brief 03b1e650：192B行的固定脚本索引及typed91/142字段。 */
            bool material_rows(std::uint64_t rows, std::size_t count) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 192;
                    if (!source.read_asset(row + 136, 91, failure) || !source.read_asset(row + 144, 142, failure)) {
                        return false;
                    }
                }
                return true;
            }

            /** @brief ordinary空槽或alias不消费有符号数量，仅新内联数组拒绝负i32。 */
            bool signed_count(std::uint64_t slot, std::uint64_t count_at, std::size_t &count) {
                std::uint64_t pointer, raw_count;
                if (!source.value(slot, 8, pointer, failure)) {
                    return false;
                }
                count = 0;
                if (!pointer || (pointer != shared_inline && pointer != private_inline)) {
                    return true;
                }
                if (!source.value(count_at, 4, raw_count, failure)) {
                    return false;
                }
                const auto value = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(raw_count));
                if (value < 0) {
                    failure = {"invalid_fastfile", "FF24 weapon array has a negative row count"};
                    return false;
                }
                count = static_cast<std::size_t>(value);
                return true;
            }

            /** @brief 03b1e6d0：ordinary指针数组，每槽指向一个192B私有记录。 */
            bool material_row_pointers(std::uint64_t header) {
                std::size_t count;
                return signed_count(header + 10008, header + 10000, count) &&
                    source.read_fields(
                        header + 10008, count, 8, 7, false, [&](std::uint64_t rows, diagnostics::Failure &) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!source.read_fields(
                                rows + index * 8, 1, 192, 7, false, [&](std::uint64_t row, diagnostics::Failure &) {
                            return material_rows(row, 1);
                        }, failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }

            /** @brief 24B选择行的presence原始260B参数数组；所有数量均为u32。 */
            bool override_conditions(std::uint64_t header, bool presence) {
                std::uint64_t count;
                return source.value(header, 4, count, failure) &&
                    source.read_fields(
                        header + 8, count, 24, 7, presence, [&](std::uint64_t rows, diagnostics::Failure &) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!source.read_counted_payload(rows + index * 24, 8, 0, 4, 260, 3, failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }

            /** @brief 03adc9a0/03b02900/03b14160：presence外层行的条件载荷与typed包引用。 */
            bool package_overrides(std::uint64_t header,
                std::size_t pointer_offset,
                std::size_t count_offset,
                std::size_t row_bytes,
                std::uint32_t kind,
                std::size_t package_count,
                bool presence_conditions) {
                std::uint64_t count;
                return source.value(header + count_offset, 4, count, failure) &&
                    source.read_fields(header + pointer_offset,
                        count,
                        row_bytes,
                        7,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &) {
                    for (std::size_t index = 0; index < count; ++index) {
                        const auto row = rows + index * row_bytes;
                        if (!override_conditions(row, presence_conditions) || !assets(row + 16, package_count, kind)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure);
            }

            /** @brief 03b1d2f0：16472B私有定义前部的资产槽、普通数组与内嵌112B参数。 */
            bool weapon_definition(std::uint64_t header) {
                if (!source.read_string(header, failure) || !assets(header + 8, 17, 9) || !assets(header + 152, 2, 9) ||
                    !assets(header + 184, 6, 92) || !assets(header + 232, 4, 7) ||
                    !source.read_string(header + 848, failure) || !source.read_string(header + 856, failure) ||
                    !bytes(header + 864, 16, 4, 3) || !bytes(header + 872, 16, 4, 3) ||
                    !bytes(header + 880, 16, 4, 3) ||
                    !source.read_fields(header + 888,
                        16,
                        8,
                        7,
                        false,
                        [&](std::uint64_t rows, diagnostics::Failure &) {
                    return assets(rows, 16, 62);
                },
                        failure) ||
                    !bytes(header + 896, 16, 4, 3) || !source.read_asset(header + 952, 21, failure) ||
                    !source.read_asset(header + 1072, 94, failure) || !source.read_asset(header + 1088, 93, failure) ||
                    !source.read_asset(header + 1096, 184, failure) || !assets(header + 1112, 3, 11) ||
                    !assets(header + 1424, 2, 9) || !assets(header + 1440, 4, 21) || !assets(header + 1472, 2, 11) ||
                    !source.read_string(header + 1672, failure) || !fields112(header + 1840) ||
                    !source.read_asset(header + 2464, 60, failure) || !source.read_asset(header + 2744, 91, failure) ||
                    !source.read_asset(header + 2800, 91, failure) || !source.read_asset(header + 3136, 7, failure) ||
                    !assets(header + 3264, 2, 91) || !assets(header + 3416, 2, 91) ||
                    !source.read_asset(header + 6952, 9, failure) || !assets(header + 6968, 5, 62) ||
                    !bytes(header + 7096, 64, 4, 3) || !bytes(header + 7104, 64, 4, 3) ||
                    !assets(header + 7112, 6, 62) || !source.read_asset(header + 7184, 62, failure)) {
                    return false;
                }
                // 6336至8252的被调私有结构均只含已经载入的固定标量，没有追加IO。
                for (std::size_t index = 0; index < 12; ++index) {
                    if (!assets(header + 8616 + index * 80, 2, 142)) {
                        return false;
                    }
                }
                for (std::size_t index = 0; index < 4; ++index) {
                    if (!four_arrays(header + 9576 + index * 104)) {
                        return false;
                    }
                }
                return source.read_fields(header + 9992,
                           30,
                           192,
                           7,
                           false,
                           [&](std::uint64_t rows, diagnostics::Failure &) {
                    return material_rows(rows, 30);
                },
                           failure) &&
                    material_row_pointers(header) && assets(header + 10024, 2, 130) &&
                    source.read_string(header + 10136, failure) && source.read_string(header + 10144, failure) &&
                    source.read_string(header + 10200, failure) && assets(header + 10720, 2, 90) &&
                    assets(header + 10736, 2, 144) && assets(header + 10776, 2, 73) && assets(header + 10792, 4, 81) &&
                    source.read_asset(header + 10856, 62, failure) && source.read_asset(header + 10864, 90, failure) &&
                    assets(header + 11008, 5, 58) && source.read_asset(header + 11048, 62, failure) &&
                    source.read_asset(header + 11072, 90, failure) && source.read_asset(header + 11096, 90, failure) &&
                    source.read_asset(header + 11312, 9, failure) && assets(header + 11560, 2, 58) &&
                    assets(header + 11584, 2, 58) && assets(header + 11616, 2, 58) && assets(header + 11640, 2, 58) &&
                    source.read_asset(header + 11664, 62, failure) && source.read_asset(header + 11736, 62, failure) &&
                    source.read_asset(header + 11752, 90, failure) && assets(header + 11760, 2, 142) &&
                    source.read_asset(header + 11784, 9, failure) && source.read_asset(header + 11928, 62, failure) &&
                    weapon_overrides(header);
            }

            /** @brief 私有定义后部的包覆盖、两条presence曲线、固定16B块和typed202/115字段。 */
            bool weapon_overrides(std::uint64_t header) {
                if (!package_overrides(header, 11960, 11952, 48, 92, 4, true)) {
                    return false;
                }
                for (std::size_t index = 0; index < 5; ++index) {
                    if (!assets(header + 11976 + index * 24, 2, 92)) {
                        return false;
                    }
                }
                if (!package_overrides(header, 12096, 12088, 32, 93, 2, false) ||
                    !package_overrides(header, 12112, 12104, 32, 94, 2, false) ||
                    !source.read_asset(header + 12328, 90, failure) ||
                    !source.read_asset(header + 13272, 90, failure) ||
                    !source.read_fields(header + 16048,
                        1,
                        40,
                        7,
                        true,
                        [&](std::uint64_t fields, diagnostics::Failure &) {
                    return curve(fields);
                },
                        failure) ||
                    !source.read_fields(header + 16096,
                        1,
                        40,
                        7,
                        true,
                        [&](std::uint64_t fields, diagnostics::Failure &) {
                    return curve(fields);
                },
                        failure) ||
                    !fixed(header + 16128, 16, 3) || !fixed(header + 16136, 16, 3) ||
                    !source.read_asset(header + 16384, 202, failure) ||
                    !source.read_asset(header + 16448, 115, failure)) {
                    return false;
                }
                return source.read_counted_payload(header, 16464, 16456, 4, 36, 3, failure);
            }

            /** @brief 03ade080：64B参数的typed11槽、CString和presence图像描述符。 */
            bool fields64(std::uint64_t header) {
                return assets(header + 16, 3, 11) && source.read_string(header + 48, failure) &&
                    source.read_fields(
                        header + 56, 1, 16, 7, true, [&](std::uint64_t descriptor, diagnostics::Failure &) {
                    return source.read_images(descriptor, failure);
                }, failure);
            }

            /** @brief 03ade200：280B参数的模型、递归attachment、效果及typed200引用，保持原始顺序。 */
            bool fields280(std::uint64_t header) {
                return source.read_asset(header + 16, 9, failure) && source.read_asset(header + 32, 60, failure) &&
                    source.read_asset(header + 48, 62, failure) && source.read_asset(header + 72, 200, failure) &&
                    assets(header + 88, 4, 62) && source.read_asset(header + 128, 200, failure) &&
                    assets(header + 160, 4, 62) && source.read_asset(header + 200, 62, failure);
            }

            /** @brief 03ade3f0：96B参数的图像与typed11字段。 */
            bool fields96(std::uint64_t header) {
                return assets(header, 4, 21) && assets(header + 32, 2, 11) && assets(header + 56, 2, 21) &&
                    assets(header + 72, 2, 11);
            }

            /** @brief 03addf80：200B参数的效果、rumble与typed142字段。 */
            bool fields200(std::uint64_t header) {
                return source.read_asset(header + 32, 62, failure) && source.read_asset(header + 160, 90, failure) &&
                    source.read_asset(header + 176, 142, failure) && source.read_asset(header + 192, 142, failure);
            }

            bool attachment_optional(std::uint64_t header) {
                if (!fixed(header + 704, 12, 3) || !fixed(header + 712, 1, 0) || !fixed(header + 720, 1, 0) ||
                    !fixed(header + 728, 16, 7) ||
                    !source.read_fields(header + 736,
                        1,
                        24,
                        7,
                        false,
                        [&](std::uint64_t fields, diagnostics::Failure &) {
                    return source.read_asset(fields + 8, 233, failure);
                },
                        failure) ||
                    !fixed(header + 744, 4, 3) || !fixed(header + 752, 2, 0) || !fixed(header + 760, 16, 3) ||
                    !source.read_string(header + 776, failure) || !source.read_asset(header + 784, 21, failure) ||
                    !assets(header + 800, 2, 60) ||
                    !source.read_fields(header + 824,
                        1,
                        16,
                        7,
                        false,
                        [&](std::uint64_t fields, diagnostics::Failure &) {
                    return source.read_asset(fields, 73, failure);
                },
                        failure) ||
                    !fixed(header + 832, 12, 3) || !fixed(header + 840, 192, 3) || !fixed(header + 848, 1, 0) ||
                    !fixed(header + 856, 1, 0) || !fixed(header + 864, 4, 0) || !fixed(header + 872, 8, 7) ||
                    !fixed(header + 880, 7, 0) ||
                    !source.read_fields(header + 912,
                        1,
                        64,
                        7,
                        false,
                        [&](std::uint64_t fields, diagnostics::Failure &) {
                    return fields64(fields);
                },
                        failure) ||
                    !source.read_fields(header + 888,
                        1,
                        48,
                        7,
                        false,
                        [&](std::uint64_t fields, diagnostics::Failure &) {
                    return assets(fields, 4, 81);
                },
                        failure) ||
                    !fixed(header + 896, 52, 3) || !fixed(header + 904, 2, 0) || !fixed(header + 920, 32, 3) ||
                    !fixed(header + 928, 32, 3) || !fixed(header + 936, 40, 3) || !fixed(header + 944, 392, 3) ||
                    !fixed(header + 952, 84, 3) || !fixed(header + 960, 364, 3) || !fixed(header + 968, 6, 0) ||
                    !fixed(header + 976, 92, 3) || !fixed(header + 984, 28, 3) || !fixed(header + 992, 168, 3) ||
                    !fixed(header + 1000, 228, 3) || !fixed(header + 1008, 228, 3) || !fixed(header + 1016, 64, 3) ||
                    !fixed(header + 1024, 64, 3) || !fixed(header + 1032, 208, 3) || !fixed(header + 1040, 28, 3) ||
                    !fixed(header + 1048, 12, 3) || !fixed(header + 1056, 8, 3) || !fixed(header + 1064, 84, 3) ||
                    !fixed(header + 1072, 1, 0) || !fixed(header + 1080, 24, 3) || !fixed(header + 1088, 24, 3) ||
                    !fixed(header + 1096, 1680, 3) || !fixed(header + 1104, 92, 3) || !fixed(header + 1112, 32, 3) ||
                    !fixed(header + 1120, 32, 3) || !fixed(header + 1128, 24, 3) || !fixed(header + 1136, 496, 3) ||
                    !fixed(header + 1144, 32, 3) || !fixed(header + 1152, 40, 3) || !fixed(header + 1160, 428, 3) ||
                    !source.read_fields(header + 1168,
                        1,
                        160,
                        7,
                        false,
                        [&](std::uint64_t fields, diagnostics::Failure &) {
                    return fields112(fields) && source.read_asset(fields + 112, 60, failure);
                },
                        failure) ||
                    !source.read_fields(header + 1176,
                        1,
                        16,
                        7,
                        false,
                        [&](std::uint64_t fields, diagnostics::Failure &) {
                    return source.read_asset(fields, 60, failure);
                },
                        failure) ||
                    !fixed(header + 1184, 128, 3) ||
                    !source.read_fields(header + 1192,
                        1,
                        96,
                        7,
                        false,
                        [&](std::uint64_t fields, diagnostics::Failure &) {
                    return fields96(fields);
                },
                        failure) ||
                    !source.read_fields(header + 1200,
                        1,
                        32,
                        7,
                        false,
                        [&](std::uint64_t fields, diagnostics::Failure &) {
                    return assets(fields, 2, 90) && assets(fields + 16, 2, 144);
                },
                        failure) ||
                    !fixed(header + 1208, 88, 3) ||
                    !source.read_fields(header + 1216,
                        1,
                        280,
                        7,
                        false,
                        [&](std::uint64_t fields, diagnostics::Failure &) {
                    return fields280(fields);
                },
                        failure) ||
                    !source.read_fields(header + 1224,
                        1,
                        200,
                        7,
                        false,
                        [&](std::uint64_t fields, diagnostics::Failure &) {
                    return fields200(fields);
                },
                        failure) ||
                    !fixed(header + 1232, 32, 3) || !fixed(header + 1240, 20, 3) || !fixed(header + 1248, 16, 3) ||
                    !fixed(header + 1256, 32, 3) || !fixed(header + 1264, 32, 3) || !fixed(header + 1272, 32, 3) ||
                    !fixed(header + 1280, 32, 3) || !fixed(header + 1288, 8, 3) || !fixed(header + 1296, 4, 3) ||
                    !fixed(header + 1304, 12, 3) ||
                    !source.read_fields(header + 1312,
                        1,
                        48,
                        7,
                        false,
                        [&](std::uint64_t fields, diagnostics::Failure &) {
                    return source.read_fields(
                        fields + 32, 1, 40, 7, true, [&](std::uint64_t curve_header, diagnostics::Failure &) {
                        return curve(curve_header);
                    }, failure);
                },
                        failure) ||
                    !fixed(header + 1320, 28, 3) || !fixed(header + 1328, 8, 3) || !fixed(header + 1336, 160, 3) ||
                    !fixed(header + 1344, 16, 3) || !fixed(header + 1352, 12, 3) ||
                    !source.read_fields(header + 1360,
                        1,
                        256,
                        7,
                        false,
                        [&](std::uint64_t fields, diagnostics::Failure &) {
                    return source.read_asset(fields + 104, 91, failure) && source.read_asset(fields + 160, 91, failure);
                },
                        failure) ||
                    !source.read_fields(header + 1368,
                        1,
                        472,
                        7,
                        false,
                        [&](std::uint64_t fields, diagnostics::Failure &) {
                    return assets(fields + 112, 2, 91) && assets(fields + 264, 2, 91);
                },
                        failure) ||
                    !fixed(header + 1376, 944, 3) || !fixed(header + 1384, 112, 3) || !fixed(header + 1392, 332, 3) ||
                    !fixed(header + 1400, 32, 3) || !fixed(header + 1408, 24, 3) || !bytes(header + 1416, 30, 28, 3)) {
                    return false;
                }
                for (std::size_t index = 0; index < 9; ++index) {
                    if (!material_pair(header + 1424 + index * 8)) {
                        return false;
                    }
                }
                if (!material_pair(header + 1496) || !material_pair(header + 1504)) {
                    return false;
                }
                for (std::size_t index = 0; index < 4; ++index) {
                    if (!four_arrays(header + 1520 + index * 104)) {
                        return false;
                    }
                }
                return source.read_fields(header + 1936,
                           30,
                           192,
                           7,
                           false,
                           [&](std::uint64_t rows, diagnostics::Failure &) {
                    return material_rows(rows, 30);
                },
                           failure) &&
                    source.read_fields(header + 1944,
                        1,
                        272,
                        7,
                        false,
                        [&](std::uint64_t fields, diagnostics::Failure &) {
                    return attachment_groups(fields);
                },
                        failure) &&
                    fixed(header + 1952, 20, 3) && fixed(header + 1968, 20, 3) && fixed(header + 1976, 20, 3) &&
                    fixed(header + 1984, 228, 3) && fixed(header + 1992, 228, 3) && fixed(header + 2000, 180, 3) &&
                    fixed(header + 2008, 1, 0) && fixed(header + 2016, 1, 0) &&
                    source.read_string(header + 2392, failure) && source.read_string(header + 2400, failure) &&
                    source.read_string(header + 2408, failure) && source.read_string(header + 2416, failure) &&
                    source.read_asset(header + 2424, 21, failure) && fixed(header + 2432, 40, 3) &&
                    fixed(header + 2440, 32, 3) && raw(header, 2456, 2449, 1, 16, 3) &&
                    source.read_asset(header + 2592, 115, failure);
            }
        };
    }

    bool read_weapons(SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure) {
        if (kind == 60) {
            return WeaponsReader(source, failure).attachment(header);
        }
        if (kind == 61) {
            return WeaponsReader(source, failure).weapon(header);
        }
        failure = {"unsupported_fastfile_structure", "FF24 weapon structure is not handled by this reader"};
        return false;
    }
}
