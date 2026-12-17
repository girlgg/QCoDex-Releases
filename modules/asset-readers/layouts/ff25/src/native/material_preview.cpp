#include <qcodex/localization/message.hpp>
#include "material_preview.hpp"
#include <qcodex/diagnostics/cancellation.hpp>

namespace qcodex::asset_readers::ff25::native {
    bool prepare_material_preview(const asset::AppearanceData &appearance,
        std::uint32_t index,
        const material::InstanceDesc &authored,
        std::span<const asset::MeshData> meshes,
        const material::IProgramInputsResolver &programs,
        asset::MaterialPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (index >= appearance.materials.size()) {
            operation_failure = diagnostics::Failure{"invalid_content", "Material preview index is out of range"};
            return false;
        }
        const auto &source = appearance.materials[index];
        material_evidence::MaterialSnapshot raw;
        if (diagnostics::Failure raw_failure; !material_evidence::read(source.payload, raw, raw_failure)) {
            operation_failure = raw_failure;
            return false;
        }
        if (!source.adaptation || source.adaptation->selected >= source.adaptation->candidates.size()) {
            operation_failure = diagnostics::Failure{"required_input_missing",
                qcodex::localization::message("message.source.preview_has_no_selected_source")};
            return false;
        }
        const auto &selected = source.adaptation->candidates[source.adaptation->selected];
        if (!selected.instance || selected.source_preparation != asset::MaterialSourcePreparation::ready) {
            operation_failure = diagnostics::Failure{"required_input_missing",
                qcodex::localization::message("message.material-preview.selected_preview_source_was_not_prepared")};
            return false;
        }
        const auto &baseline = *selected.instance;
        if (authored.algorithm != baseline.algorithm || authored.program != baseline.program) {
            operation_failure = diagnostics::Failure{"material_config_invalid",
                qcodex::localization::message("message.material-preview.preview_changed_the_source_mother_program")};
            return false;
        }
            asset::DataDiagnostic unavailable;
            const auto input = basic_slot_input(raw, appearance.images.size(), unavailable);
            if (!input) {
                operation_failure = diagnostics::Failure{unavailable.code, unavailable.message};
                return false;
            }
            return model::reprepare_basic_material(
                input, appearance, index, authored, meshes, programs, operation_output, operation_failure, stop);
    }
}
