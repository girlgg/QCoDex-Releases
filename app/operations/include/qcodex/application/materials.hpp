#pragma once
#include <qcodex/serialization/json.hpp>
#include <map>
#include <qcodex/composition/weapons.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/materials/compiler.hpp>
#include <qcodex/preview/service.hpp>
namespace qcodex::jobs {
    class Executor;
}
namespace qcodex::application {
    /// @brief 预览实例的实际组合程序和图像输入对应关系。图像共用时保留全部用途。
    struct MaterialInspection {
        std::shared_ptr<const materials::MaterialProgram> program;
        std::map<std::uint32_t, std::vector<std::string>> image_inputs;
    };
    /// @brief 从已选择的候选组合有效声明，不编译 GPU 程序或解析私有载荷。
    bool inspect_material(const materials::Compiler &,
        const material::InstanceDesc &,
        MaterialInspection &,
        diagnostics::Failure &,
        std::stop_token = {});

    /**
     * @brief 材质扫描的范围、输入清单、预览选择与输出位置。
     */
    struct MaterialScanRequest {
        std::filesystem::path output_directory, asset_list, compare_directory;
        std::string scope = "materials";
        /// @brief 模型普查可选的完整目录来源筛选；空值扫描已登记全部模型。
        std::string source_id;
        std::vector<std::string> assets;
        std::vector<std::string> preview_assets;
        std::optional<std::uint32_t> preview_lod;
        std::vector<std::filesystem::path> documents;
        std::optional<std::uint64_t> limit;
        bool resume = false;
        /// @brief 普查后独立编译实际选中程序变体；不加载图像或验证 GPU。
        bool validate_programs = false;
        /// @brief 同时驻留的来源批次数；默认两个，不改变全局工作池。
        std::uint32_t source_parallelism = 2;
    };

    /**
     * @brief 已扫描数、当前名称 / 状态及实际错误数。
     */
    struct ScanProgress {
        std::uint64_t scanned = 0;
        std::string name, status;
        std::uint64_t errors = 0;
        std::uint64_t total = 0;
    };
    using ScanProgressSink = std::function<void(const ScanProgress &)>;
    /// @brief 已扫描来源的实际几何用量，不以缺失数据补猜数量。
    struct MaterialScanGeometry {
        std::uint64_t mesh_count = 0, triangles = 0, mesh_instances = 0, instanced_triangles = 0,
                      all_lod_mesh_instances = 0, all_lod_instanced_triangles = 0;
        bool operator==(const MaterialScanGeometry &) const = default;
    };
    /// @brief 已观察范围、唯一材质与错误统计；unknown_material_count 的 null 表示枚举尚未证明完整。
    struct MaterialScanTotals {
        std::uint64_t sources = 0, scanned_sources = 0, unattempted_sources = 0, failed_sources = 0,
                      incomplete_sources = 0, new_sources = 0;
        std::map<std::string, std::uint64_t> statuses;
        std::uint64_t unique_materials = 0, error_materials = 0, material_occurrences = 0, error_occurrences = 0;
        std::map<std::string, std::uint64_t> error_codes, failure_stages;
        /// @brief 实际检查的支持程度出现次数；not_checked 与四类结论分开。
        std::map<std::string, std::uint64_t> support_occurrences;
        std::uint64_t recognized_algorithms = 0, techset_groups = 0, incomplete_techset_groups = 0, groups = 0;
        MaterialScanGeometry geometry, error_geometry;
        std::map<std::string, std::uint64_t> geometry_bases;
        std::string geometry_scope = "sum_of_scanned_source_occurrences";
        bool enumeration_complete = false;
        std::optional<std::uint64_t> unknown_material_count;
        bool cancelled = false;
    };
    /// @brief 错误分组的摘要；grouping 是提供方生成的 JSON 证据片段，应用层不声明其私有字段。
    struct MaterialScanGroupSummary : MaterialScanGeometry {
        std::string code;
        glz::raw_json grouping{"{}"};
        std::uint64_t materials = 0;
        std::vector<std::string> geometry_bases;
    };
    /// @brief 扫描终端摘要及完整错误清单位置。
    struct MaterialScanSummary {
        std::string schema = "qcodex.material-scan-result/1";
        MaterialScanTotals totals;
        std::vector<MaterialScanGroupSummary> top_groups;
        std::string errors_txt;
    };
    /**
     * @brief 实际扫描摘要及取消标记，保留诊断分支而不补猜未验证语义。
     */
    struct ScanReport {
        MaterialScanSummary summary;
        bool cancelled = false;
    };
    /** @brief 以来源批次普查全部模型材质关系，原生支持与真实预览范围分别记录。 */
    bool scan_model_materials(const ScanProgressSink &,
        const catalog::Service &,
        const assets::SourceService &,
        const materials::Compiler &,
        jobs::Executor &,
        const source::SourceContext &,
        std::span<const std::string>,
        const MaterialScanRequest &,
        ScanReport &,
        diagnostics::Failure &,
        std::stop_token);
    bool scan_catalog_materials(const ScanProgressSink &,
        const catalog::Service &,
        const materials::Compiler &,
        const source::SourceContext &,
        std::span<const std::string> material_types,
        const MaterialScanRequest &,
        ScanReport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool scan_document_materials(const ScanProgressSink &,
        const materials::Compiler &,
        const MaterialScanRequest &,
        ScanReport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool scan_preview_materials(const ScanProgressSink &,
        const catalog::Service &,
        const preview::Service &,
        const materials::Compiler &,
        const source::SourceContext &,
        const MaterialScanRequest &,
        ScanReport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const composition::ICharacters &characters,
        const composition::IWeapons &weapons);
} // namespace qcodex::application

template<> struct glz::meta<qcodex::application::MaterialScanGeometry> {
    using T = qcodex::application::MaterialScanGeometry;
    static constexpr auto value = glz::object("mesh_count",
        qcodex::serialization::IntegerField<&T::mesh_count>::value,
        "triangles",
        qcodex::serialization::IntegerField<&T::triangles>::value,
        "mesh_instances",
        qcodex::serialization::IntegerField<&T::mesh_instances>::value,
        "instanced_triangles",
        qcodex::serialization::IntegerField<&T::instanced_triangles>::value,
        "all_lod_mesh_instances",
        qcodex::serialization::IntegerField<&T::all_lod_mesh_instances>::value,
        "all_lod_instanced_triangles",
        qcodex::serialization::IntegerField<&T::all_lod_instanced_triangles>::value);
};
template<> struct glz::meta<qcodex::application::MaterialScanGroupSummary> {
    using T = qcodex::application::MaterialScanGroupSummary;
    static constexpr auto value = glz::object("mesh_count",
        &T::mesh_count,
        "triangles",
        &T::triangles,
        "mesh_instances",
        &T::mesh_instances,
        "instanced_triangles",
        &T::instanced_triangles,
        "all_lod_mesh_instances",
        &T::all_lod_mesh_instances,
        "all_lod_instanced_triangles",
        &T::all_lod_instanced_triangles,
        "code",
        &T::code,
        "grouping",
        &T::grouping,
        "materials",
        &T::materials,
        "geometry_bases",
        &T::geometry_bases);
};
