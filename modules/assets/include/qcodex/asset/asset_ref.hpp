#pragma once
#include <qcodex/source/context.hpp>

namespace qcodex::asset {
    /**
     * @brief 由 provider_id、format 和 version 指定的私有定位载荷；仅所属提供方解释 bytes。
     */
    struct ProviderPayload {
        std::string provider_id, format;
        std::uint32_t version = 0;
        std::vector<std::uint8_t> bytes;
        bool operator==(const ProviderPayload &) const = default;
    };
    /**
     * @brief 捕获目录、来源修订、原始条目及提供方载荷的完整资产身份。
     * @note 显示名称不参与本引用；异步读取与导出发布前仍须核验修订、依赖和 lease。
     */
    struct AssetRef {
        source::FormatIdentity identity;
        std::string adapter_revision, reader_revision;
        std::string catalog_id, source_id, asset_id;
        /**
         * @brief 目录来源代次及原生条目序号；不因名称更新重编号。
         */
        std::uint64_t source_generation = 0, ordinal = 0;
        std::filesystem::path source_path;
        std::string source_revision, type_id;
        std::optional<std::string> source_observation;
        /**
         * @brief 可用时保留原生键；不以显示名称替代。
         */
        std::optional<std::string> native_key;
        /**
         * @brief 所属提供方重读原始资产所需的私有定位信息。
         */
        ProviderPayload payload;
        std::optional<std::string> object_key;
        bool operator==(const AssetRef &) const = default;
    };
}
