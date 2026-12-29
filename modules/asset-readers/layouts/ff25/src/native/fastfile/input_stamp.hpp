#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "source_input.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile {
    /** @brief 实际直接来源的进程内观察键及强只读租约，不是全文件哈希或磁盘缓存身份。
     * @note 共用来源加载器的 FF/FP 或容器拥有者；实际流依赖由消费它们的读取链核验。
     */
    class InputStamp final : public asset::ISourceLease {
    public:
        static bool observe(const source::SourceContext &,
            const std::filesystem::path &,
            const SourceInputLoader &,
            std::shared_ptr<const InputStamp> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {});
        bool relation_inputs(asset::RelationInputs &inputs) const override {
            return inputs.collect(physical->lease);
        }
        bool verify(diagnostics::Failure &operation_failure) const override;
        const std::string &key() const {
            return stamp_key;
        }
        /// @brief 编码指定来源的直接物理输入；有序前序会话仍由 PackageLoader 单独绑定。
        bool zone_key(const source::SourceContext &,
            const SourceInputLoader &,
            const std::filesystem::path &,
            std::string &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        const std::vector<asset::SourceComponent> &components() const {
            return input_components;
        }

    private:
        std::shared_ptr<const PhysicalInputs> physical;
        std::vector<asset::SourceComponent> input_components;
        std::string stamp_key, context_key;
    };
} // namespace qcodex::asset_readers::ff25::native::fastfile
