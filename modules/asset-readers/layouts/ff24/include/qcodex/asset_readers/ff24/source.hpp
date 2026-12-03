#pragma once
#include <qcodex/asset/source.hpp>
#include <qcodex/material/program_inputs.hpp>
namespace qcodex::cache {
    class ICache;
}
namespace qcodex::asset_readers::ff24 {
    /**
     * @brief 创建此布局的原始读取器，缓存路径不改变输入只读约束。
     * @param[in] cpu_cache 运行时共享 CPU 缓存及成本服务；复用只读来源准备，不得为空。
     */
    std::unique_ptr<asset::ISourceAdapter> create_source_adapter(std::filesystem::path cache,
        std::shared_ptr<cache::ICache> cpu_cache,
        std::shared_ptr<const names::IDictionary>,
        std::shared_ptr<const material::IProgramInputsResolver>);
}
