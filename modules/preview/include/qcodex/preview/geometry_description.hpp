#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>
namespace qcodex::preview {
    /** @brief 实际启用材质行为的 warning/error，不记录逐项成功或未选候选。 */
    struct GeometryMaterialIssue {
        std::string severity, stage, code, behavior, message;
    };
    /// @brief 一个准备网格的实际材质输入状态，诊断缺省时不生成诊断字段。
    struct GeometryMaterialDescription {
        std::uint32_t mesh = 0, slot = 0;
        std::string algorithm, program, program_identity;
        bool inputs_prepared = false, referenced = false;
        /// @brief 来源输入及全部声明图像已准备；不代表实际窗口换帧或原生游戏帧等价。
        bool resources_prepared = false;
        std::optional<std::uint32_t> image;
        std::optional<std::string> failure_stage;
        std::optional<std::string> code, message;
        /// @brief 未检查时缺省；与输入、图像准备及实际 GPU 绘制分别表达。
        std::optional<std::string> support_state;
        std::vector<GeometryMaterialIssue> issues;
        /// @brief 原始来源资产及其材质表索引。slot 仍是网格的槽编号。
        std::optional<std::string> source_asset;
        std::optional<std::uint32_t> source_material;
    };
    struct GeometryImageDiagnostic {
        std::uint32_t image = 0;
        std::string code, message;
    };
    /// @brief 来源提供方已声明的覆盖单元，标识保持原始资产/对象标识，不从显示名推导。
    struct GeometryCoverageDescription {
        std::string asset_id, object, capability;
        bool available = false;
        std::optional<std::uint32_t> lod, surface, slot, mesh;
        std::optional<std::string> code, message;
    };
    /// @brief 几何、材质输入和覆盖情况的普通描述；不持有文档、GPU 资源或可编辑会话。
    struct GeometryDescription {
        std::uint64_t vertices = 0, triangles = 0, meshes = 0, restricted = 0, instances = 0;
        std::vector<GeometryMaterialDescription> materials;
        std::uint64_t material_inputs_prepared = 0, material_mesh_count = 0, material_failures = 0;
        std::uint64_t material_resources_prepared = 0;
        std::string material_first_error;
        std::uint64_t material_image_uploads = 0;
        std::vector<GeometryImageDiagnostic> material_image_diagnostics;
        std::optional<std::string> asset_id;
        std::string kind;
        std::optional<std::string> name, origin, algorithm;
        std::optional<std::uint32_t> lod;
        std::optional<std::size_t> parts;
        std::optional<std::vector<GeometryCoverageDescription>> coverage;
        std::optional<std::uint64_t> verified_units, unavailable_units;
        std::optional<std::string> coverage_first_error, geometry_state;
    };
    /// @brief 直接编码几何描述；保留既有字段名与字段存在性，成功才发布完整 JSON。
    bool geometry_description_json(const GeometryDescription &, std::string &, diagnostics::Failure &);
}
