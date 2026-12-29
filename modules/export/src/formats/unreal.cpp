#include "../model.hpp"
#include "../source_exporter.hpp"

namespace qcodex::exporting::detail {
    /// @brief 入口只引用本事务已登记的附件和摘要。工程接收器另行确认导入和保存。
    bool encode_project_package(ModelExport &prepared,
        const ModelConfiguration &config,
        Transaction &transaction,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::filesystem::path file, path, geometry, stream;
        const auto levels = prepared.documents.size() / prepared.parts();
        const auto &source =
            prepared.assembly ? prepared.assembly->graph->roots.front() : prepared.documents.front()->asset;
        const auto &identity = prepared.assembly && prepared.assembly->graph->selection_id
            ? *prepared.assembly->graph->selection_id
            : source.asset_id;
        if (!transaction.primary("qcue", file, failure) || !transaction.reserve(file, path, failure)) {
            return false;
        }
        if (transaction.live()) {
            if (!transaction.begin_blocks(identity, failure)) {
                return false;
            }
        } else if (!transaction.primary("qcgeo", geometry, failure) ||
            !transaction.reserve(geometry, stream, failure)) {
            return false;
        }
        if (!prepare_project(prepared, config, transaction, stream, failure, stop) ||
            (!transaction.live() && !transaction.record(geometry, "geometry", failure))) {
            return false;
        }
        std::string text;
        std::unique_ptr<NewFile> output;
        return encode_json_record(glz::obj{"schema",
                                      transaction.live() ? "qcodex.live/2" : "qcodex.unreal/1",
                                      "asset_id",
                                      identity,
                                      "lod_count",
                                      levels,
                                      "parts",
                                      prepared.parts(),
                                      "assembly",
                                      prepared.assembly.has_value(),
                                      "files",
                                      transaction.recorded_files()},
                   text,
                   failure) &&
            NewFile::open(path, output, failure) && output->write(text, failure) && output->sync(failure) &&
            output->close(failure) &&
            transaction.record(file,
                "primary",
                failure,
                glz::obj{"lod_count", levels, "parts", prepared.parts(), "scale", config.scale});
    }
    void register_unreal(std::vector<ExportFactory> &factories) {
        factories.push_back(source_factory<ModelConfiguration, ModelExport>(
            {"builtin.model.unreal", "Unreal Connect", "qcodex.model", "qcue"}, prepare_model, encode_project_package));
        factories.push_back(source_factory<ModelConfiguration, CompositionExport>(
            {"builtin.composition.unreal", "Composition Unreal Connect", "qcodex.composition", "qcue"},
            prepare_composition,
            encode_project_package));
    }
}
