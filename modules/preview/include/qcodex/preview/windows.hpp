#pragma once
#include <qcodex/localization/message.hpp>
#include <glaze/json/generic_fwd.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace qcodex::preview {
    /**
     * @brief 有界文本窗口，offset/total_bytes 以原始字节计，truncated 保留截断状态。
     */
    struct TextWindow {
        std::uint64_t offset = 0;
        std::optional<std::uint64_t> total_bytes;
        std::string text;
        bool truncated = false;
        std::string encoding;
    };
    /**
     * @brief 结构化值的有界呈现及可用原始字节长度。
     */
    struct StructuredWindow {
        glz::generic_sorted_u64 value;
        bool truncated = false;
        std::optional<std::uint64_t> total_bytes;
    };
    /**
     * @brief 原始字节窗口、偏移与表示格式，不暴露宿主指针。
     */
    struct BinaryWindow {
        std::uint64_t offset = 0;
        std::optional<std::uint64_t> total_bytes;
        std::vector<std::uint8_t> bytes;
        std::string representation;
    };
    /**
     * @brief 文本视图的标题、正文和结构化元数据。
     */
    struct TextPresentation {
        localization::Text title;
        std::string body;
        /// @brief 完整 JSON 元数据；由工厂按已知记录编码，保留显式 null。
        std::string metadata_json;
    };
}
