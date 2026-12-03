#include "source_state.hpp"
#include "../model_record.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <bit>

namespace qcodex::asset_readers::ff24::native::serialization {
    /** @brief 按 03b24230 / 03b25700 的结构、计数和引用分支展开 FF24 模型。
     * @note 根232、Surfs80、Surface224、skeletal128的字段宽度各自固定；不解释游戏运行时对象。
     * 原始几何数值解码、材质准备及 native_fields 序列化由各自消费者负责。
     */
    namespace {
        /** @brief 读取固定头内已证宽度的无符号计数，不解释相邻未知字段。 */
        bool count(SourceState &source,
            std::uint64_t header,
            std::size_t offset,
            std::size_t width,
            std::size_t &output,
            diagnostics::Failure &failure) {
            std::uint64_t value;
            if (!source.value(header + offset, width, value, failure)) {
                return false;
            }
            source.observe_model_field(header + offset, {iw_fastfile::ModelFieldRead::Kind::scalar, width});
            output = static_cast<std::size_t>(value);
            return true;
        }

        /** @brief 读取无子引用的原始数组；普通编码引用只修复槽，不重复消费 BODY。 */
        bool raw_array(SourceState &source,
            std::uint64_t slot,
            std::size_t count,
            std::size_t stride,
            std::size_t alignment_mask,
            bool presence,
            diagnostics::Failure &failure) {
            std::optional<std::uint64_t> loaded;
            return source.read_array(slot, count, stride, alignment_mask, presence, loaded, failure);
        }

        /** @brief 32B surface 辅助描述的 u16 数组；对应 03adfbb0。 */
        bool auxiliary_fields(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            std::size_t element_count;
            if (!count(source, header, 16, 2, element_count, failure)) {
                return false;
            }
            return raw_array(source, header, element_count, 2, 1, false, failure);
        }

        /** @brief 模型 +120 的 56B 私有描述；typed 子资产仍由各自读取者解释。 */
        bool physics_fields(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            std::size_t dependency_count, selector;
            if (!count(source, header, 0, 1, dependency_count, failure) ||
                !count(source, header, 1, 1, selector, failure) ||
                !source.read_asset(header + 8, selector == 4 ? 140 : 3, failure) ||
                !source.read_asset(header + 16, 5, failure) || !source.read_asset(header + 24, 120, failure) ||
                !source.read_asset(header + 32, 141, failure)) {
                return false;
            }
            if (!source.read_fields(
                    header + 40, dependency_count, 8, 7, false, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < dependency_count; ++index) {
                    if (!source.read_asset(rows + index * 8, 110, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure)) {
                return false;
            }
            return raw_array(source, header + 48, 1, 96, 3, false, failure);
        }

        /** @brief 模型 +136 的 48B 私有记录；两份数组在逻辑流 13 中分别消费。 */
        bool packed_fields(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            std::size_t element_count;
            if (!count(source, header, 36, 1, element_count, failure)) {
                return false;
            }
            for (const auto offset : {16u, 24u}) {
                if (!source.push_stream(13, failure) ||
                    !raw_array(source, header + offset, element_count, 32, 15, false, failure) ||
                    !source.pop_stream(failure)) {
                    return false;
                }
            }
            return true;
        }

        /** @brief 模型 +176 的 24B 私有记录，两组长度分别来自 u16(+2/+4)。 */
        bool auxiliary_model_fields(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            std::size_t first_count, second_count;
            if (!count(source, header, 2, 2, first_count, failure) ||
                !count(source, header, 4, 2, second_count, failure) ||
                !raw_array(source, header + 8, first_count, 4, 3, false, failure)) {
                return false;
            }
            return raw_array(source, header + 16, second_count, 8, 3, false, failure);
        }

        /** @brief 模型 +200 的 16B 记录，presence 数组每行104B，保留 typed11/132。 */
        bool material_rows(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            std::size_t row_count;
            if (!count(source, header, 8, 4, row_count, failure)) {
                return false;
            }
            return source.read_fields(
                header, row_count, 104, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < row_count; ++index) {
                    const auto row = rows + index * 104;
                    if (!source.read_asset(row + 64, 11, failure) || !source.read_asset(row + 72, 132, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }

        /** @brief 模型 +224 的40B记录；后两组字节位于流3，最后一组仅检查presence。 */
        bool terminal_fields(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            std::size_t row_count, column_count;
            if (!count(source, header, 0, 1, row_count, failure) ||
                !count(source, header, 2, 2, column_count, failure) ||
                !raw_array(source, header + 8, row_count, 4, 3, false, failure) || !source.push_stream(3, failure) ||
                !raw_array(source, header + 16, row_count, 4, 3, false, failure) || !source.pop_stream(failure) ||
                !source.push_stream(3, failure) ||
                !raw_array(source, header + 24, row_count * column_count, 4, 3, true, failure)) {
                return false;
            }
            return source.pop_stream(failure);
        }
    } // namespace

    bool SourceState::read_model_record(std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure) {
        QCODEX_MEASURE_SCOPE(Ff24::ReadModelRecord);
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if ((kind != 8 && kind != 9) || assets.size() >= 256) {
            failure = {"invalid_fastfile", "Invalid FF24 model asset scope"};
            return false;
        }
        assets.emplace_back(kind, positions);
        if (capture_model && kind == 9 && assets.size() == 1) {
            model_header = header;
        }
        if (!take(header, kind == 9 ? model_record::root_size : 80, failure) || !push_stream(15, failure)) {
            return false;
        }
        if (!(kind == 9 ? read_model_body(header, failure) : read_surface_set(header, failure))) {
            return false;
        }
        if (!pop_stream(failure)) {
            return false;
        }
        assets.pop_back();
        return true;
    }

    bool SourceState::read_shared_buffer(std::uint64_t header, diagnostics::Failure &failure) {
        std::size_t flags, byte_count;
        if (!count(*this, header, 12, 1, flags, failure) || !count(*this, header, 8, 4, byte_count, failure)) {
            return false;
        }
        if (flags & 1) {
            return true;
        }
        if (!push_stream(7, failure) || !raw_array(*this, header, byte_count, 1, 15, false, failure)) {
            return false;
        }
        return pop_stream(failure);
    }

    bool SourceState::read_surface_set(std::uint64_t header, diagnostics::Failure &failure) {
        std::size_t surface_count;
        if (!count(*this, header, 40, 2, surface_count, failure)) {
            return false;
        }
        if (!read_fields(
                header + 8, surface_count, 224, 15, true, [&](std::uint64_t surfaces, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < surface_count; ++index) {
                const auto surface = surfaces + index * 224;
                std::size_t rigid_count, child_count;
                if (!count(*this, surface, 18, 1, rigid_count, failure) ||
                    !count(*this, surface, 19, 1, child_count, failure) ||
                    !read_fields(surface + 120,
                        1,
                        16,
                        7,
                        false,
                        [&](std::uint64_t shared_buffer, diagnostics::Failure &failure) {
                    return read_shared_buffer(shared_buffer, failure);
                },
                        failure) ||
                    !raw_array(*this, surface + 128, rigid_count, 12, 1, false, failure)) {
                    return false;
                }
                if (!read_fields(surface + 136,
                        child_count,
                        112,
                        7,
                        true,
                        [&](std::uint64_t children, diagnostics::Failure &failure) {
                    for (std::size_t child_index = 0; child_index < child_count; ++child_index) {
                        const auto child = children + child_index * 112;
                        for (const auto [pointer_offset, count_offset] :
                            {std::pair{64u, 28u}, {72u, 32u}, {80u, 52u}, {88u, 60u}}) {
                            std::size_t raw_length;
                            if (!count(*this, child, count_offset, 4, raw_length, failure)) {
                                return false;
                            }
                            const auto byte_count = count_offset == 32
                                ? std::size_t(static_cast<std::uint32_t>(raw_length * 2)) * 4
                                : raw_length & ~std::size_t{3};
                            if (!push_stream(14, failure) ||
                                !raw_array(*this, child + pointer_offset, byte_count, 1, 3, true, failure) ||
                                !pop_stream(failure)) {
                                return false;
                            }
                        }
                    }
                    return true;
                },
                        failure) ||
                    !raw_array(*this, surface + 200, rigid_count, 12, 3, false, failure) ||
                    !read_fields(
                        surface + 208, 1, 32, 15, false, [&](std::uint64_t auxiliary, diagnostics::Failure &failure) {
                    return auxiliary_fields(*this, auxiliary, failure);
                }, failure)) {
                    return false;
                }
            }
            return true;
        }, failure)) {
            return false;
        }
        return read_fields(
            header + 32, 1, 16, 7, false, [&](std::uint64_t shared_buffer, diagnostics::Failure &failure) {
            return read_shared_buffer(shared_buffer, failure);
        }, failure);
    }

    bool SourceState::read_skeletal_fields(std::uint64_t header, diagnostics::Failure &failure) {
        std::size_t ordinary_count, root_count, auxiliary_count, auxiliary_tail, indexed_count, extra_count;
        if (!count(*this, header, 0, 1, ordinary_count, failure) || !count(*this, header, 1, 1, root_count, failure) ||
            !count(*this, header, 2, 1, auxiliary_count, failure) ||
            !count(*this, header, 3, 1, auxiliary_tail, failure) ||
            !count(*this, header, 4, 2, indexed_count, failure) || !count(*this, header, 6, 2, extra_count, failure)) {
            return false;
        }
        const auto total_count = ordinary_count + extra_count;
        // 原读取器仅在相应指针非空时消费这个有符号表达式；空字段不改变推进。
        const auto child_count =
            static_cast<std::size_t>(static_cast<std::int64_t>(total_count) - static_cast<std::int64_t>(root_count));
        if (!raw_array(*this, header + 8, indexed_count, 2, 1, false, failure) ||
            !raw_array(*this, header + 16, indexed_count, 12, 3, false, failure) ||
            !raw_array(*this, header + 24, indexed_count, 16, 3, false, failure) ||
            !raw_array(*this, header + 32, indexed_count, 4, 3, false, failure) ||
            !read_asset(header + 40, 102, failure) || !read_asset(header + 48, 103, failure) ||
            !raw_array(*this, header + 56, auxiliary_count, 4, 3, false, failure) ||
            !raw_array(*this, header + 64, auxiliary_tail, 4, 3, false, failure) ||
            !raw_array(*this, header + model_record::parents, child_count, 2, 1, false, failure) ||
            !raw_array(*this, header + 80, child_count, 8, 1, false, failure) ||
            !raw_array(*this, header + 88, child_count, 12, 3, false, failure) ||
            !raw_array(*this, header + 96, ordinary_count, 1, 0, false, failure) ||
            !raw_array(*this, header + 104, total_count, 32, 15, false, failure) ||
            !raw_array(*this,
                header + model_record::identifiers,
                total_count,
                model_record::identifier_width,
                3,
                false,
                failure)) {
            return false;
        }
        return raw_array(*this, header + 120, total_count, 28, 3, false, failure);
    }

    bool SourceState::read_model_body(std::uint64_t header, diagnostics::Failure &failure) {
        std::size_t material_count, lod_count, image_count, auxiliary_count = 0;
        if (!count(*this, header, 16, 2, material_count, failure) || !count(*this, header, 18, 1, lod_count, failure) ||
            !count(*this, header, 22, 2, image_count, failure) ||
            !count(*this, header, 24, 1, auxiliary_count, failure) || !read_string(header + 8, failure) ||
            !raw_array(*this, header + 104, 1, 32, 3, false, failure) || !read_asset(header + 128, 77, failure) ||
            !read_fields(header + model_record::skeletal_slot,
                1,
                model_record::skeletal_size,
                7,
                false,
                [&](std::uint64_t skeleton, diagnostics::Failure &failure) {
            return read_skeletal_fields(skeleton, failure);
        },
                failure) ||
            !read_fields(header + 120,
                1,
                56,
                7,
                false,
                [&](std::uint64_t physics, diagnostics::Failure &failure) {
            return physics_fields(*this, physics, failure);
        },
                failure) ||
            !read_fields(header + 136, 1, 48, 15, false, [&](std::uint64_t packed, diagnostics::Failure &failure) {
            return packed_fields(*this, packed, failure);
        }, failure)) {
            return false;
        }
        if (!read_fields(header + model_record::materials,
                material_count,
                8,
                7,
                true,
                [&](std::uint64_t material_handles, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < material_count; ++index) {
                if (!read_asset(material_handles + index * 8, 11, failure)) {
                    return false;
                }
            }
            return true;
        },
                failure) ||
            !read_fields(header + model_record::lods,
                lod_count,
                model_record::lod_size,
                7,
                true,
                [&](std::uint64_t lods, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < lod_count; ++index) {
                const auto lod = lods + index * model_record::lod_size;
                if (!read_asset(lod, 8, failure)) {
                    return false;
                }
                std::uint64_t surface_set;
                if (!value(lod, 8, surface_set, failure)) {
                    return false;
                }
                if (surface_set) {
                    std::uint64_t surfaces;
                    if (!value(surface_set + 8, 8, surfaces, failure) || !write(lod + 8, surfaces, 8, failure)) {
                        return false;
                    }
                }
            }
            return true;
        },
                failure) ||
            !raw_array(*this, header + 160, auxiliary_count, 8, 3, false, failure) ||
            !raw_array(*this, header + 168, material_count, 4, 3, true, failure) ||
            !read_fields(header + 176,
                1,
                24,
                7,
                false,
                [&](std::uint64_t auxiliary, diagnostics::Failure &failure) {
            return auxiliary_model_fields(*this, auxiliary, failure);
        },
                failure) ||
            !read_fields(header + 192,
                image_count,
                40,
                7,
                true,
                [&](std::uint64_t images, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < image_count; ++index) {
                if (!read_asset(images + index * 40 + 32, 21, failure)) {
                    return false;
                }
            }
            return true;
        },
                failure) ||
            !read_fields(header + 200,
                1,
                16,
                7,
                true,
                [&](std::uint64_t materials, diagnostics::Failure &failure) {
            return material_rows(*this, materials, failure);
        },
                failure) ||
            !read_asset(header + 208, 232, failure) || !raw_array(*this, header + 216, 1, 88, 3, true, failure)) {
            return false;
        }
        return read_fields(header + 224, 1, 40, 7, false, [&](std::uint64_t terminal, diagnostics::Failure &failure) {
            return terminal_fields(*this, terminal, failure);
        }, failure);
    }
} // namespace qcodex::asset_readers::ff24::native::serialization
