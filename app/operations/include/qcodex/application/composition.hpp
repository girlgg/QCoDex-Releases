#pragma once
#include <qcodex/composition/graph.hpp>
#include <qcodex/sources/library.hpp>
#include <qcodex/export/service.hpp>
#include <qcodex/application/catalog.hpp>
namespace qcodex::application {
    /// @brief 从组装树单行冻结的定义、原生选择与文件名标签。
    struct AssemblySelection {
        asset::AssetRef definition;
        composition::GraphRequest request;
        std::string name;
    };
    /// @brief 重读单个组装并核对所选来源，工程身份不受显示名称和导出设置影响。
    bool compose_selection(const composition::ICompositionGraph &,
        const source::SourceContext &,
        const AssemblySelection &,
        composition::GraphSnapshot &,
        diagnostics::Failure &,
        std::stop_token);
    bool save_composition(const composition::GraphSnapshot &,
        const std::filesystem::path &,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    /**
     * @brief 完成的组装图快照及可选的实际导出报告。
     */
    struct CompositionResult {
        composition::GraphSnapshot snapshot;
        std::optional<exporting::Report> exported;
    };
    bool compose_graph(const sources::Library &,
        const composition::ICompositionGraph &,
        const exporting::Service &,
        const composition::GraphRequest &,
        const std::filesystem::path &output,
        const std::filesystem::path &export_directory,
        const exporting::ModelConfiguration &configuration,
        std::span<const std::string> formats,
        bool live,
        CompositionResult &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
} // namespace qcodex::application
