#include "structured_physics.hpp"
#include "source_state.hpp"

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        /** @brief presence非空时核验原生i8/i32数量；空槽不解释未消费的数量字段。 */
        bool signed_presence_count(SourceState &source,
            std::uint64_t slot,
            std::uint64_t count_at,
            std::size_t count_width,
            std::size_t &count,
            diagnostics::Failure &failure) {
            std::uint64_t present;
            if (!source.value(slot, 8, present, failure)) {
                return false;
            }
            count = 0;
            if (!present) {
                return true;
            }
            std::uint64_t raw_count;
            if (!source.value(count_at, count_width, raw_count, failure)) {
                return false;
            }
            if (raw_count & (std::uint64_t{1} << (count_width * 8 - 1))) {
                failure = {"invalid_fastfile", "FF24 physics has a negative serialized element count"};
                return false;
            }
            count = static_cast<std::size_t>(raw_count);
            return true;
        }

        /** @brief 03afeeb0/03aff3f0：main24的i32数量控制72B SFX或32B VFX行；首槽是typed资产。 */
        bool event_main(SourceState &source, std::uint64_t main, bool visual, diagnostics::Failure &failure) {
            std::size_t count;
            if (!signed_presence_count(source, main + 16, main + 8, 4, count, failure)) {
                return false;
            }
            const std::size_t record_bytes = visual ? 32 : 72;
            return source.read_fields(
                main + 16, count, record_bytes, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_asset(rows + index * record_bytes, visual ? 62 : 200, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }

        /** @brief 03aff150/03aff690：16B私有图的两个槽都是presence，secondary各有不同固定行宽。 */
        bool event_graph(SourceState &source, std::uint64_t graph, bool visual, diagnostics::Failure &failure) {
            if (!source.read_fields(graph, 1, 24, 7, true, [&](std::uint64_t main, diagnostics::Failure &failure) {
                return event_main(source, main, visual, failure);
            }, failure)) {
                return false;
            }
            return source.read_fields(
                graph + 8, 1, 16, 7, true, [&](std::uint64_t secondary, diagnostics::Failure &failure) {
                if (!visual) {
                    return source.read_counted_payload(secondary, 8, 0, 4, 40, 7, failure, true);
                }
                std::size_t count;
                if (!signed_presence_count(source, secondary + 8, secondary, 4, count, failure)) {
                    return false;
                }
                return source.read_fields(
                    secondary + 8, count, 16, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!source.check_cancel(failure) || !source.read_string(rows + index * 16, failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }, failure);
        }

        /** @brief 03aff060/03aff5a0：外层数组为presence，行内typed槽仍走完整资产引用入口。 */
        bool asset_array(SourceState &source,
            std::uint64_t slot,
            std::size_t count,
            std::uint32_t kind,
            diagnostics::Failure &failure) {
            return source.read_fields(
                slot, count, 8, 7, true, [&](std::uint64_t pointers, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_asset(pointers + index * 8, kind, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }

        /** @brief kind3的32B私有行：i32计数的presence typed62数组后，依次读取另外两个typed62槽。 */
        bool asset_effects(SourceState &source, std::uint64_t record, diagnostics::Failure &failure) {
            std::size_t count;
            return signed_presence_count(source, record + 8, record, 4, count, failure) &&
                asset_array(source, record + 8, count, 62, failure) && source.read_asset(record + 16, 62, failure) &&
                source.read_asset(record + 24, 62, failure);
        }

        /** @brief 03aff850：48B debug行包含12B坐标、2B索引和4B值的三个独立presence数组。 */
        bool debug_record(SourceState &source, std::uint64_t record, diagnostics::Failure &failure) {
            return source.read_counted_payload(record, 8, 0, 4, 12, 3, failure) &&
                source.read_counted_payload(record, 24, 16, 4, 2, 1, failure) &&
                source.read_counted_payload(record, 40, 32, 4, 4, 3, failure);
        }

        /** @brief 03aff730：根内已读的128B记录，五个u32数量分别控制48B presence行数组。 */
        bool debug_tables(SourceState &source, std::uint64_t tables, diagnostics::Failure &failure) {
            for (const auto offset : {48u, 64u, 80u, 96u, 112u}) {
                std::uint64_t count;
                if (!source.value(tables + offset, 4, count, failure) ||
                    !source.read_fields(tables + offset + 8,
                        count,
                        48,
                        7,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!debug_record(source, rows + index * 48, failure)) {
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
    }

    bool read_physics_library(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return source.read_counted_payload(header, 16, 12, 4, 1, 15, failure);
    }

    bool read_physics_sfx_event(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return source.read_fields(header + 8, 1, 16, 7, true, [&](std::uint64_t graph, diagnostics::Failure &failure) {
            return event_graph(source, graph, false, failure);
        }, failure);
    }

    bool read_physics_vfx_event(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return source.read_fields(header + 8, 1, 16, 7, true, [&](std::uint64_t graph, diagnostics::Failure &failure) {
            return event_graph(source, graph, true, failure);
        }, failure);
    }

    bool read_physics_asset(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        if (!source.read_counted_payload(header, 8, 16, 4, 1, 15, failure) ||
            !source.read_counted_payload(header, 40, 28, 4, 4, 3, failure, true) ||
            !source.read_counted_payload(header, 48, 28, 4, 4, 3, failure, true)) {
            return false;
        }
        for (std::size_t index = 0; index < 4; ++index) {
            std::size_t count;
            const auto slot = header + 64 + index * 8;
            if (!signed_presence_count(source, slot, header + 56 + index, 1, count, failure) ||
                !asset_array(source, slot, count, index % 2 ? 2 : 1, failure)) {
                return false;
            }
        }
        std::size_t effects_count;
        if (!signed_presence_count(source, header + 104, header + 96, 4, effects_count, failure)) {
            return false;
        }
        return source.read_fields(
            header + 104, effects_count, 32, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < effects_count; ++index) {
                if (!asset_effects(source, rows + index * 32, failure)) {
                    return false;
                }
            }
            return true;
        }, failure);
    }

    bool read_physics_pipeline(SourceState &source, std::uint64_t, diagnostics::Failure &failure) {
        return source.check_cancel(failure);
    }

    bool read_physics_shape(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return source.read_counted_payload(header, 16, 8, 4, 1, 15, failure) &&
            source.read_asset(header + 40, 200, failure);
    }

    bool read_physics_debug_data(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        if (!debug_tables(source, header + 8, failure)) {
            return false;
        }
        for (const auto offset : {184u, 272u}) {
            if (!source.read_counted_payload(header, offset + 8, offset, 4, 12, 3, failure) ||
                !source.read_counted_payload(header, offset + 16, offset, 4, 1, 0, failure) ||
                !source.read_counted_payload(header, offset + 24, offset, 4, 4, 3, failure)) {
                return false;
            }
        }
        return true;
    }
}
