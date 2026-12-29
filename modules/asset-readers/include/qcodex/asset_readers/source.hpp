#pragma once
namespace qcodex::database {
    class AssetRepository;
}
#include <qcodex/asset/source.hpp>
#include <qcodex/material/program_inputs.hpp>
#include <qcodex/cache/contracts.hpp>
namespace qcodex::asset_readers {
    namespace ff25 {
        struct ModelLayouts;
    }
    /**
     * @brief 创建全部原始来源读取器，注入缓存和共享声明解析依赖。
     */
    std::vector<std::unique_ptr<asset::ISourceAdapter>> create_source_adapters(database::AssetRepository &artifacts,
        const std::filesystem::path &cache,
        std::shared_ptr<cache::ICache>,
        std::shared_ptr<const material::IProgramInputsResolver>,
        std::shared_ptr<const names::IDictionary>,
        std::shared_ptr<const ff25::ModelLayouts>);
}
