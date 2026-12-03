#pragma once
#include <qcodex/asset/asset_ref.hpp>

namespace qcodex::asset {
    /**
     * @brief 目录中某个来源文件的冻结引用，包含格式、修订与代次。
     */
    struct SourceRef {
        source::FormatIdentity identity;
        std::string adapter_revision, reader_revision, catalog_id, source_id;
        std::uint64_t source_generation = 0;
        std::filesystem::path path;
        std::string revision, format;
        std::optional<std::string> observation_key;
        bool operator==(const SourceRef &) const = default;
    };
    /**
     * @brief 来源对象绑定的输入摘要及其原生条目范围。
     */
    struct SourceObjectContent {
        std::string input_sha256;
        std::uint64_t ordinal_base = 0, declared_slots = 0;
        bool operator==(const SourceObjectContent &) const = default;
    };
    /**
     * @brief 来源对象的原始范围和可用性说明；offset/size 单位为字节。
     */
    struct SourceObject {
        std::string key, format;
        std::uint64_t ordinal = 0, offset = 0, size = 0;
        bool remote_only = false;
        std::optional<SourceObjectContent> content;
        bool operator==(const SourceObject &) const = default;
    };
}
