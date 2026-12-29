#pragma once
#include <qcodex/asset/asset_ref.hpp>
#include <qcodex/diagnostics/failure.hpp>
namespace qcodex::asset {
    /** @brief 完整资产引用的 UTF-8 交换投影；显示名不参与身份，私有定位字节保持十六进制。 */
    struct AssetReferenceDescription {
        struct Identity {
            std::string provider, game, build;
            bool operator==(const Identity &) const = default;
        };
        struct Payload {
            std::string provider, format;
            std::uint32_t version = 0;
            std::string hex;
            bool operator==(const Payload &) const = default;
        };
        Identity identity;
        std::string adapter_revision, reader_revision, catalog_id, source_id, asset_id;
        std::uint64_t source_generation = 0, ordinal = 0;
        std::string source_path, source_revision;
        std::optional<std::string> source_observation;
        std::string type_id;
        std::optional<std::string> native_key, object_key;
        Payload payload;
        bool operator==(const AssetReferenceDescription &) const = default;
    };
    /** @brief 编码实际完整引用的路径和定位字节，成功才替换输出，不重读或选择同名资产。 */
    bool describe_asset_reference(const asset::AssetRef &, AssetReferenceDescription &, diagnostics::Failure &);
    /** @brief 解码完整交换引用的UTF-8路径和定位字节；不按名称或原始键重新选择来源。 */
    bool restore_asset_reference(const AssetReferenceDescription &, asset::AssetRef &, diagnostics::Failure &);
}
