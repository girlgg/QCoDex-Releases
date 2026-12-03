#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "transport.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile {
    namespace zone {
        struct PreparedDirectory;
    }
    struct AssetRange {
        std::uint64_t key = 0, offset = 0, size = 0;
        std::uint32_t type_hash = 0;
    };
    struct AssetDirectory {
        std::uint64_t scriptstrings = 0, directory_end = 0;
        std::vector<AssetRange> assets;
    };
    /** @brief 从已核验的有效metadata读取类型、原始键及候选长度；此时尚未绑定正文偏移。 */
    bool asset_directory(const NativePayload &,
        AssetDirectory &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
    /** @brief 将metadata目录与实际BODY前缀绑定并核验完整范围闭合，返回可复用原生目录。 */
    bool prepare_asset_directory(const NativePayload &,
        AssetDirectory &,
        std::shared_ptr<const zone::PreparedDirectory> &,
        diagnostics::Failure &,
        std::stop_token = {});
    // Scheduling hint only. Publication still verifies the effective FF/FP body.

} // namespace qcodex::asset_readers::ff25::native::fastfile
