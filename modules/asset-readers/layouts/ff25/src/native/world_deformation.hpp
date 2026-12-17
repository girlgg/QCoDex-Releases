#pragma once
#include "instance_pose.hpp"
#include "feature_layouts.hpp"

namespace qcodex::asset_readers::ff25::native {
    namespace geometry {
        struct MeshSnapshot;
    }
    /// @brief 核对派生网格与原始有序拓扑，仅读取不参与曲线变形的材质属性。
    bool curve_material_source(const asset::MeshData &mesh, geometry::MeshSnapshot &output);

    namespace spline_source {
        /** @brief 仅实际 World 曲线预览拥有的原槽到派生槽映射；原完整来源不改写。 */
        struct MaterialReference {
            std::string policy;
            asset::AssetRef world;
            std::uint32_t original_slot = 0, preview_slot = 0;
        };
        /** @brief 由真实 spline producer 生成的参考帧；原 source_mesh 只证明输入，不冒充变形输出。
         * @note generated_qtangents 是有序 binary32 参考算法的实际输出，不是原 GPU 当前页观测。
         */
        struct SnapshotV2 {
            serialization::Binary source_mesh;
            instance_pose::SplinePlacement source;
            std::vector<std::uint32_t> generated_qtangents;
            std::optional<MaterialReference> material_reference;
        };
        struct Snapshot : SnapshotV2 {
            /// @brief 非归档默认的样条盘面定义由实际源生成并保留。
            std::optional<SplineRecipe> recipe;
        };
        /** @brief 只解码真实 schema2 曲线来源；旧 schema1 不授予新帧资格。 */
        bool read(const asset::ProviderPayload &, Snapshot &, diagnostics::Failure &);
        /** @brief 完整序列化实际曲线帧及槽映射，成功后才发布。 */
        bool retain(const Snapshot &, asset::ProviderPayload &, diagnostics::Failure &);
    }
    /**
     * @brief 用kind2的96B原始输入构造静态参考曲线，保留原网格与完整输入证据。
     * @param[in] source 已由World绑定的原始行，不从模型名推断曲线类型。
     * @param[in,out] mesh 成功后发布参考几何；失败不修改。
     * @note 输出为原生UGB世界坐标；场景实例不再套用原始姿态。
     * @note 不重建逐帧风动、相机最小线宽或地面变形；调用方须保留这些未验收分支。
     */
    bool procedural_rest_geometry(const instance_pose::ProceduralPlacement &source,
        const FeatureRecord &layout,
        asset::MeshData &mesh,
        diagnostics::Failure &failure,
        std::stop_token stop);
    /**
     * @brief 按当前generate_spline_pages位置、方向及输出量化路径生成静态spline几何。
     * @param[in] source 完整绑定的20B实例、88B段、24B边界与实际全局区间。
     * @param[in,out] mesh 原始模型网格，成功后发布派生几何并保留原始CBOR；失败不修改。
     * @param[in] packed_frame_reference 实际 World 曲线调用方选择有限有序 binary32 参考域；默认保留旧路径。
     * @note 输出为文件配方的世界坐标参考；标量 sqrt、sin/cos、dot 及 std::fma 不声明与原 GPU 逐位相同。
     */
    bool spline_geometry(const instance_pose::SplinePlacement &source,
        asset::MeshData &mesh,
        diagnostics::Failure &failure,
        std::stop_token stop,
        bool packed_frame_reference = false,
        const SplineRecipe *recipe = nullptr);
}
