#pragma once
#include <qcodex/pipeline/kind.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/pipeline/scene_plan.hpp>

namespace qcodex::pipeline {
    /** @brief 模型或场景的只读来源，包含原始 mesh、放置、LOD、骨架和原生外观。复制仅延长来源寿命。 */
    struct SceneInput {
        asset::GeometryPreviewSource source;
        bool neutral_inspection = false;
    };

    /** @brief 应用装配的渲染管线。准备只使用请求输入，视图可变状态随准备结果保存。 */
    class Pipeline : public std::enable_shared_from_this<Pipeline> {
    public:
        /// @brief 已准备场景使用的实际实现。
        virtual Kind kind() const = 0;
        /// @brief 判断几何来源能否提供管线入口。具体材质与绘制能力在准备时核验。
        virtual bool accepts_geometry(const asset::SourceReceipt &) const = 0;
        virtual ~Pipeline() = default;
        /// @brief 编辑和报告复用本管线的程序编译器。
        const materials::Compiler &compiler() const {
            return *material_compiler;
        }
        /// @brief 从原始来源准备所选用途的材质，保留原生槽与实例关系。
        virtual bool prepare_materials(
            const SceneInput &, materials::PreparedMaterials &, diagnostics::Failure &, std::stop_token) const = 0;
        /// @brief 首次准备和编辑共用一次投影，输出持有延迟上传所需的来源。
        virtual bool project(const asset::GeometryPreviewSource &,
            const materials::PreparedMaterials &,
            const render::Matrix &,
            SceneGeometry &,
            diagnostics::Failure &,
            std::stop_token) const = 0;
        /// @brief 核验当前实现能否在基本体上提供全部输入。
        virtual bool supports_primitive(const materials::MaterialProgram &, diagnostics::Failure &) const = 0;
        /// @brief 用当前管线的基本体布局生成绘制。
        virtual bool primitive(std::shared_ptr<const materials::Instance>,
            int,
            SceneGeometry &,
            diagnostics::Failure &,
            std::stop_token) const = 0;
        /// @note 共享 Model / World 的 Lit、Unlit 和 wire 配方；几何保留来源坐标与准备的显示变换。可选不可变环境输入提供 HDR 图像和 SH，缺省仍使用原有黑色 fallback。
        virtual bool plan_scene(std::shared_ptr<const SceneGeometry>,
            const materials::PreparedImageUploads &,
            SceneView,
            std::string prefix,
            ScenePlan &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel,
            std::shared_ptr<const SceneGeometryRecipe> geometry) const = 0;
        /** @brief 后台场景准备；缺失入口并行编译，依赖未完成时释放当前 worker，完成后核验材质反射。 */
        virtual jobs::Work<ScenePlan> prepare_scene_async(std::shared_ptr<const SceneGeometry>,
            std::shared_ptr<const materials::PreparedImageUploads>,
            SceneView,
            std::string prefix,
            std::stop_token cancel,
            std::shared_ptr<const SceneGeometryRecipe> geometry) const = 0;

    protected:
        explicit Pipeline(std::shared_ptr<const materials::Compiler> compiler)
            : material_compiler(std::move(compiler)) {}

    private:
        std::shared_ptr<const materials::Compiler> material_compiler;
    };
} // namespace qcodex::pipeline
