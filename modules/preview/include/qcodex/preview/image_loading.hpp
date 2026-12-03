#pragma once
#include <qcodex/asset/source.hpp>
#include <functional>
#include <set>

namespace qcodex::preview {
    /** @brief 一个声明图像的原始读取结果；index 保持原始材质槽身份。 */
    struct MaterialImageResult {
        std::uint32_t index = 0;
        std::optional<asset::SourceMaterialImage> value;
        std::optional<asset::DataDiagnostic> error;
    };
    /** @brief 图像补载报告，保留原始来源、独立结果和取消信息；不授予文档发布权限。 */
    struct MaterialImagePatch {
        std::shared_ptr<const asset::SourceReceipt> source;
        std::shared_ptr<const asset::AppearanceData> appearance;
        std::vector<MaterialImageResult> images;
        bool cancelled = false;
        std::optional<asset::DataDiagnostic> failure;
    };
    /** @brief 按声明的诊断和 mip 选择本轮候选；不读取来源，不推测贴图语义。 */
    std::vector<std::uint32_t> material_image_candidates(
        const asset::AppearanceData &, const std::set<std::uint32_t> &, std::size_t window);
    /** @brief 一轮原始 mip 0 补载；读取窗口属于业务，网络连接限制由 HTTP 负责。 */
    struct MaterialImageRequest {
        source::SourceContext installation;
        asset::AssetRef owner;
        std::shared_ptr<const asset::SourceReceipt> source;
        std::shared_ptr<const asset::AppearanceData> appearance;

        std::size_t window = 4;
        std::set<std::uint32_t> skip;
        /// @note 在读取 worker 上调用；观察者必须自行保证寿命及线程安全。
        std::function<void(std::size_t, const asset::StreamProgress &)> stream;
        /// @brief 在协调线程报告已结清的候选数和总候选数，包括读取失败与取消；不表示成功图像数。
        std::function<void(std::size_t, std::size_t)> progress;
    };
}
