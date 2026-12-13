#pragma once

#include <qcodex/diagnostics/failure.hpp>
#include <filesystem>
#include <map>
#include <memory>
#include <string>

namespace qcodex::asset_readers {
    namespace ff24 {
        struct RootLayouts;
    }
    namespace ff25 {
        struct ModelLayouts;
    }

    /// @brief 一次运行装配的 FastFile 布局；实际读取绑定到所属格式的只读快照。
    struct FastFileLayouts {
        std::shared_ptr<const ff24::RootLayouts> fastfile24;
        std::shared_ptr<const ff25::ModelLayouts> fastfile25;
        std::map<std::string, std::shared_ptr<const ff24::RootLayouts>, std::less<>> ff24_sources;
        std::map<std::string, std::shared_ptr<const ff25::ModelLayouts>, std::less<>> ff25_sources;
    };

    /**
     * @brief 从已发布的布局包、上一个包或程序默认布局中装配有效快照。
     * @note 逐包核验摘要及各格式声明。配置目录中的同名文件在校验通过后覆盖整个装配。
     */
    FastFileLayouts load_fastfile_layouts(
        const std::filesystem::path &config, const std::filesystem::path &executable_directory);

    /** @brief 校验解包目录的清单、文件摘要和全部现有格式声明，成功返回清单摘要。 */
    bool validate_fastfile_layout_package(
        const std::filesystem::path &directory, std::string &digest, diagnostics::Failure &failure);
}
