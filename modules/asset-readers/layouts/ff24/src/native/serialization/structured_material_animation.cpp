#include "structured_material_animation.hpp"
#include "source_state.hpp"
#include "structured_table_fields.hpp"

namespace qcodex::asset_readers::ff24::native::serialization {
    bool read_material_animation(
        SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure) {
        switch (kind) {
        case 229:
        case 230:
            // 03af6e60 / 03af7020：四个24B内嵌描述符，分别是20B/12B原始采样行。
            for (std::size_t index = 0; index < 4; ++index) {
                const auto offset = 16 + index * 24;
                if (!source.read_counted_payload(
                        header, offset, offset + 8, 4, kind == 229 ? 20 : 12, 3, failure, true)) {
                    return false;
                }
            }
            return true;
        case 231:
            // 03af5910：16B行+8是typed118；原始采样标量已在行内。
            return table_fields::counted_fields(source,
                header,
                8,
                16,
                4,
                16,
                7,
                true,
                true,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_asset(rows + index * 16 + 8, 118, failure)) {
                        return false;
                    }
                }
                return true;
            },
                failure);
        case 232:
            // 03af5590：按文件读取顺序处理十四个槽，不将参数名称替换成预览规则。
            return source.read_asset(header + 8, 196, failure) && source.read_asset(header + 16, 196, failure) &&
                source.read_asset(header + 24, 196, failure) && source.read_asset(header + 32, 229, failure) &&
                source.read_asset(header + 40, 196, failure) && source.read_asset(header + 48, 229, failure) &&
                source.read_asset(header + 56, 196, failure) && source.read_asset(header + 64, 230, failure) &&
                source.read_asset(header + 72, 196, failure) && source.read_asset(header + 80, 247, failure) &&
                source.read_asset(header + 88, 196, failure) && source.read_asset(header + 96, 246, failure) &&
                source.read_asset(header + 104, 196, failure) && source.read_asset(header + 112, 231, failure);
        case 246:
        case 247:
            // 03af5d50 / 03af71e0：四个16B描述符，首偏移16/8；采样为原始8B值。
            for (std::size_t index = 0; index < 4; ++index) {
                const auto offset = (kind == 246 ? 16 : 8) + index * 16;
                if (!source.read_counted_payload(header, offset, offset + 8, 4, 8, 3, failure, true)) {
                    return false;
                }
            }
            return true;
        default:
            failure = {"invalid_fastfile", "FF24 material animation reader received an unrelated asset kind"};
            return false;
        }
    }
}
