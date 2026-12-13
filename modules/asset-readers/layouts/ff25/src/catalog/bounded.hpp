#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include "occurrence.hpp"
#include "../native/fastfile/source_input.hpp"
#include "../native/fastfile/asset_directory.hpp"
#include "../native/fastfile/localized_strings.hpp"
namespace qcodex::asset_readers::ff25::catalog_detail {
    /// @brief 目录哈希对应的已验证本地化记录种类。
    inline std::optional<std::uint32_t> localized_kind(std::uint32_t type) {
        switch (type) {
        case 0x2f640f0a:
            return 55;
        case 0xad8ae19d:
            return 239;
        default:
            return {};
        }
    }
    inline bool localized_type(std::uint32_t type) {
        return localized_kind(type).has_value();
    }
    /** @brief 已核验原始身份的单条序列化范围；范围可用时只拥有该条字节，否则借用完整补丁结果。 */
    struct BoundedAsset {
        asset::SourceReceipt receipt;
        ff::AssetRange range;
        std::uint32_t source_changelist = 0;
        memory::Lease charge;
        ff::Bytes selected;
        std::shared_ptr<const ff::SourceInput> full;
        std::shared_ptr<const asset::DataBodyView> body;
        ff::ByteSpan bytes() const {
            return full ? ff::ByteSpan(full->payload.body).subspan(range.offset, range.size) : ff::ByteSpan(selected);
        }
    };
    bool bounded_asset(const source::SourceContext &,
        const asset::AssetRef &,
        const ff::SourceInputLoader &,
        BoundedAsset &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        bool include_body = false);
    bool bounded_localize(ff::ByteSpan,
        const ff::AssetRange &,
        const iw_fastfile::RecordLayout &,
        std::uint64_t,
        asset::LocalizedEntry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        native::strings::Codec = native::strings::Codec::r13_legacy);
} // namespace qcodex::asset_readers::ff25::catalog_detail
