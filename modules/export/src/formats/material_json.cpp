#include "../source_exporter.hpp"
#include "../material.hpp"
namespace qcodex::exporting::detail {
    void register_material_json(std::vector<ExportFactory> &factories) {
        factories.push_back(source_factory<MaterialConfiguration, MaterialExport>(
            {"builtin.material.json",
                localization::message("message.service.json_material"),
                "qcodex.material",
                "json"},
            prepare_material,
            encode_material));
    }
}
