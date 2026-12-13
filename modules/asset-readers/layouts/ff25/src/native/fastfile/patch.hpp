#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "transport.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile {
    struct MetadataHeader {
        std::array<std::uint8_t, 0x6150> fields{};
        std::size_t cursor = 0;
        // The original caller does not use this observation as authentication.
        // Blob XXH3 integrity is a separate mandatory check; no RSA claim.
        std::optional<bool> digest_matches;
        std::uint64_t blob_size() const;
        std::uint64_t blob_hash() const;
        std::uint64_t delta_size() const;
        /// @brief 原 metadata 声明的地图来源策略位，缺省为零。
        std::uint32_t map_source_mask() const;
    };
    bool metadata_header(ByteSpan,
        std::string_view name,
        MetadataHeader &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {});
    bool decode_delta(ByteSpan source,
        ByteSpan delta,
        std::size_t target_size,
        Bytes &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {});
    /** @brief 在已核验且合成metadata的私有载荷上补全正文，不重复读取头部或metadata。 */
    bool complete_body(const BodySource &,
        const BlockDecoder &,
        NativePayload &,
        diagnostics::Failure &,
        std::stop_token = {},
        std::uint64_t prefix_length = 0);
    /** @brief 核验base metadata并应用metadata delta；正文位置由BodySource独立保留。 */
    bool apply_metadata_patch(NativePayload,
        std::string_view name,
        NativePayload &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {});
} // namespace qcodex::asset_readers::ff25::native::fastfile
