#pragma once
namespace qcodex::database {
    class AssetRepository;
}
#include <qcodex/cache/contracts.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/material/program_inputs.hpp>
#include <qcodex/names/dictionary.hpp>

namespace qcodex::asset_readers::ff25 {
    struct ModelLayouts;
    /**
     * @brief 创建此布局的原始读取器，缓存路径不改变输入只读约束。
     */
    std::unique_ptr<asset::ISourceAdapter> create_source_adapter(database::AssetRepository &artifacts,
        std::filesystem::path cache,
        std::shared_ptr<cache::ICache>,
        std::shared_ptr<const material::IProgramInputsResolver>,
        std::shared_ptr<const names::IDictionary>,
        std::shared_ptr<const ModelLayouts>,
        bool containers_only = false);
}
