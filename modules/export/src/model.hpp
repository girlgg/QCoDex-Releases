#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/export/contracts.hpp>
#include <qcodex/export/exporter.hpp>
#include "geometry.hpp"
#include <qcodex/composition/graph.hpp>
#include "transaction.hpp"
namespace qcodex::catalog {
    class Service;
}
namespace qcodex::exporting::detail {
    struct ModelExport {
        static constexpr std::string_view contract = "qcodex.model";
        /// @brief 各 LOD 的不可变原始来源，目标兼容处理不得更改共享网格。
        std::vector<std::shared_ptr<const asset::SourceModel>> documents;
        std::vector<localization::Text> warnings;
        /// @brief 拼装按 LOD 优先、部件次序排列来源。各层复用图持有的实例和同一副骨架。
        struct Assembly {
            std::shared_ptr<const composition::GraphSnapshot> graph;
            asset::SkeletonData skeleton;
            std::vector<std::vector<const composition::GraphNode *>> instances;
        };
        std::optional<Assembly> assembly;
        std::size_t parts() const {
            return assembly ? assembly->instances.size() : 1;
        }
        /// @brief 普通模型仅有一个无需变换的实例。
        std::span<const composition::GraphNode *const> instances(std::size_t index) const {
            static constexpr const composition::GraphNode *original[] = {nullptr};
            if (assembly) {
                return assembly->instances[index % parts()];
            }
            return original;
        }
        const asset::SkeletonData *rig(std::size_t index) const {
            const auto &source = documents[index]->model.skeleton;
            return assembly ? &assembly->skeleton : (source ? &*source : nullptr);
        }
        bool verify(diagnostics::Failure &operation_failure) const;
        bool inputs(std::string &operation_output, diagnostics::Failure &operation_failure) const;
    };
    /// @brief 全部几何成员借用相同的模型准备路径。每份来源只保留一次，实例关系归图。
    struct CompositionExport : ModelExport {
        static constexpr std::string_view contract = "qcodex.composition";
        bool verify(
            const catalog::Service &, const source::SourceContext &, diagnostics::Failure &, std::stop_token) const;
    };
    bool prepare_composition(const PrepareRequest &,
        const ModelConfiguration &,
        CompositionExport &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 先应用来源空间的刚体放置，仅位置叠加平移，保留切线第四分量。
    void place_vector(std::span<float> value, const asset::BoneTransform &placement, bool position);
    /// @brief 读源和图校验已核对骨骼索引与映射范围。
    inline std::uint16_t mapped_joint(const composition::GraphNode *instance, std::uint16_t joint) {
        return instance ? static_cast<std::uint16_t>(instance->bone_map.at(joint)) : joint;
    }
    bool prepare_supported_composition(const PrepareRequest &,
        const ModelConfiguration &,
        CompositionExport &,
        diagnostics::Failure &,
        std::stop_token);
    bool record_composition(const ModelExport &, Transaction &, diagnostics::Failure &);
    bool prepare_model(const PrepareRequest &,
        const ModelConfiguration &,
        ModelExport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    /// @brief FBX 与 glTF 在完整读源后检查变形能力，仅允许显式选择的参考姿态回退。
    bool prepare_supported_model(
        const PrepareRequest &, const ModelConfiguration &, ModelExport &, diagnostics::Failure &, std::stop_token);
    using ModelImages = std::vector<std::vector<std::optional<std::string>>>;
    /// @brief CAST、Blender 和 Unreal 都保留原始权重，并报告线性蒙皮无法重现的曲面。
    void report_linear_skinning(ModelExport &);
    /// @brief 共用图像和拼装原始通道。工程目标的独立模型也需要来源记录。
    bool prepare_model_attachments(ModelExport &,
        const ModelConfiguration &,
        Transaction &,
        ModelImages &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        bool include_sources = false);
    /// @brief Blender 与 Unreal 共用原生附件和局部几何流。每个来源层只写一次，实例由 node_ids 关联图节点。
    bool prepare_project(ModelExport &,
        const ModelConfiguration &,
        Transaction &,
        const std::filesystem::path &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 两种实时接收器及离线 Unreal 共用带摘要的工程包。
    bool encode_project_package(
        ModelExport &, const ModelConfiguration &, Transaction &, diagnostics::Failure &, std::stop_token);
    bool record_model_lods(const ModelExport &,
        float,
        Transaction &,
        const std::filesystem::path &,
        diagnostics::Failure &operation_failure);
} // namespace qcodex::exporting::detail
