#include "structured_animation_nodes.hpp"
#include "structured_table_fields.hpp"

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        using namespace table_fields;

        /** @brief 03b209e0与03b20590的24B/32B行：一个名字、typed7和typed225。 */
        bool child_nodes(SourceState &source,
            std::uint64_t header,
            std::size_t pointer_offset,
            std::size_t count_offset,
            std::size_t row_size,
            std::size_t name_offset,
            diagnostics::Failure &failure) {
            return counted_fields(source,
                header,
                pointer_offset,
                count_offset,
                4,
                row_size,
                7,
                true,
                false,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * row_size;
                    if (!source.read_string(row + name_offset, failure) ||
                        !source.read_asset(row + name_offset + 8, 7, failure) ||
                        !source.read_asset(row + name_offset + 16, 225, failure)) {
                        return false;
                    }
                }
                return true;
            },
                failure);
        }

        /** @brief 03b206b0：104B内嵌记录中的40B动画行与原始12B数据行。 */
        bool extended_children(SourceState &source, std::uint64_t variant, diagnostics::Failure &failure) {
            return counted_fields(source,
                       variant,
                       80,
                       72,
                       4,
                       40,
                       7,
                       true,
                       false,
                       [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 40;
                    if (!source.read_string(row, failure) || !source.read_string(row + 16, failure) ||
                        !source.read_asset(row + 24, 7, failure) || !source.read_asset(row + 32, 225, failure)) {
                        return false;
                    }
                }
                return true;
            },
                       failure) &&
                counted_bytes(source, variant, 96, 88, 4, 12, 3, true, false, failure);
        }
    }

    bool read_animation_node(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03b20360内联根正文：03b213f0以u32@root+8选择已经在root+24内的布局。
        std::uint64_t tag;
        if (!source.value(header + 8, 4, tag, failure)) {
            return false;
        }
        const auto variant = header + 24;
        switch (tag) {
        case 7:
            // 03b20590：72B固定视图已在父头，子行32B，首个名字在+8。
            return child_nodes(source, variant, 64, 56, 32, 8, failure);
        case 8:
            return extended_children(source, variant, failure);
        case 44:
            // 03b211d0：72B固定视图与24B子行。
            return child_nodes(source, variant, 64, 56, 24, 0, failure);
        case 46:
            // 03b21290：80B固定视图，先处理曲线再处理子行。
            return source.read_asset(variant + 48, 106, failure) &&
                child_nodes(source, variant, 72, 64, 24, 0, failure);
        case 47:
            // 03b21320：56B固定视图，先处理曲线再处理子行。
            return source.read_asset(variant + 24, 106, failure) &&
                child_nodes(source, variant, 48, 40, 24, 0, failure);
        default:
            // 其余已声明分支只在read_header=true时读取4B；此处已经包含在128B父头内。
            // 原始default同样无追加载荷；保留未命名tag及原始值，不编造执行语义。
            return true;
        }
    }
}
