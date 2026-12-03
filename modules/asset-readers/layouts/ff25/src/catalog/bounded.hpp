#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "occurrence.hpp"
#include "../native/fastfile/source_input.hpp"
#include "../native/fastfile/asset_directory.hpp"
#include "../native/fastfile/localized_strings.hpp"
namespace qcodex::asset_readers::ff25::catalog_detail {
    inline bool localized_type(std::uint32_t type) {
        return type == 0x2f640f0a || type == 0xad8ae19d;
    }
    /** @brief 已核验原始身份的单条序列化范围；范围可用时只拥有该条字节，否则借用完整补丁结果。 */
    struct BoundedAsset {
        asset::SourceReceipt receipt;
        ff::AssetRange range;
        memory::Lease charge;
        ff::Bytes selected;
        std::shared_ptr<const ff::SourceInput> full;
        ff::ByteSpan bytes() const {
            return full ? ff::ByteSpan(full->payload.body).subspan(range.offset, range.size) : ff::ByteSpan(selected);
        }
    };
    bool bounded_asset(const source::SourceContext &,
        const asset::AssetRef &,
        const ff::SourceInputLoader &,
        BoundedAsset &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool bounded_localize(ff::ByteSpan,
        const ff::AssetRange &,
        std::uint64_t,
        asset::LocalizedEntry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        native::strings::Codec = native::strings::Codec::r13_legacy);
} // namespace qcodex::asset_readers::ff25::catalog_detail
