#include "../source_exporter.hpp"
#include "../material.hpp"
namespace qcodex::exporting::detail {
    void register_material_json(std::vector<ExportFactory> &factories) {
        factories.push_back(source_factory<MaterialConfiguration, MaterialExport>(
            {"builtin.material.json",
                localization::message("message.service.json_material"),
                "qcodex.material",
                "json"},
            [](const SourceData &data,
                const ExecuteRequest &request,
                const MaterialConfiguration &options,
                MaterialExport &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) {
            return prepare_material(data, request, options, operation_output, operation_failure, stop);
        },
            [](MaterialExport &prepared,
                const MaterialConfiguration &options,
                Transaction &transaction,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) {
            return encode_material(prepared, options, transaction, operation_failure, stop);
        }));
    }
}
