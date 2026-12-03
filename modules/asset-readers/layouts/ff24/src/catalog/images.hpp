#pragma once
#include <qcodex/cache/contracts.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include "../native/cdn.hpp"
#include <qcodex/asset/source.hpp>
namespace qcodex::asset_readers::ff24::native {
    struct ImageInput;
}
namespace qcodex::asset_readers::ff24::catalog_detail {
    class ContentLease;
    /** @brief 读取已核验的图像快照，并将所用纹理流加入当前请求的共享 lease。 */
    bool read_image_data(const native::ImageInput &,
        const source::SourceContext &,
        const asset::ImageReadOptions &,
        const native::CdnStore &,
        const compression::Oodle &,
        ContentLease &,
        asset::ImageData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool image_available(const asset::AssetRef &);
    bool image(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &,
        const asset::AssetRef &,
        const asset::ImageReadOptions &,
        const native::CdnStore &,
        asset::SourceImage &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const catalog::IReferences *);
} // namespace qcodex::asset_readers::ff24::catalog_detail
