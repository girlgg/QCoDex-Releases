#pragma once
#include "serialization/content.hpp"
#include "streams.hpp"
#include <qcodex/asset/parse_audit.hpp>
#include <functional>

namespace qcodex::asset_readers::ff24::native {
    /** @brief 借用目录解析出的真实逻辑来源；调用方保留来源、完整引用及租约直到检查返回。 */
    struct ModelAuditSource {
        const serialization::Memory *memory = nullptr;
        std::size_t header = 0;
    };
    /// @brief 仅按已声明完整类型与原键解析依赖，不按名称或首个同键来源选择。
    using ModelAuditDependency =
        std::function<bool(std::uint32_t kind, std::uint64_t key, ModelAuditSource &, diagnostics::Failure &)>;
    /// @brief 读取原生表面声明的完整几何流；调用方保留流来源租约直到检查返回。
    using ModelAuditStreams =
        std::function<bool(std::uint64_t key, std::size_t decoded_bytes, StreamData &, diagnostics::Failure &)>;
    /** @brief 在已冻结来源中检查模型、表面集和实际几何，按声明回调读取依赖与外部流。
     * @note 缺少读取回调的流、未知变形及所属模型绑定保持独立诊断，不合成成功数据。
     */
    bool audit_model(const serialization::Memory &,
        std::uint32_t kind,
        std::size_t header,
        asset::ParseAuditRecord &,
        diagnostics::Failure &,
        std::stop_token,
        const ModelAuditDependency & = {},
        const ModelAuditStreams & = {});
    /// @brief 核验程序/动态骨骼、布料外层、目标索引及真实曲线引用，不假造运行时上下文。
    bool audit_model_auxiliary(const serialization::Memory &,
        std::uint32_t kind,
        std::size_t header,
        asset::ParseAuditRecord &,
        diagnostics::Failure &,
        std::stop_token,
        const ModelAuditDependency & = {});
}
