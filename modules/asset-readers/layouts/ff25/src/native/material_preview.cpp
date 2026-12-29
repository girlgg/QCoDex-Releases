#include <qcodex/localization/message.hpp>
#include "material_preview.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>

namespace qcodex::asset_readers::ff25::native {
    bool prepare_material_preview(const asset::AppearanceData &appearance,
        std::uint32_t index,
        const material::InstanceDesc &authored,
        asset::MeshView meshes,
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
        // 重新解释原生首层。场景来源只能取自本次已冻结的基线，不能取用户编辑值。
        model::BasicMaterialInput::ColorDistribution distribution;
        if (baseline.textures.contains("instance_palette")) {
            const auto floats = [&](const char *name) -> const std::vector<float> * {
                const auto it = baseline.params.find(name);
                return it == baseline.params.end() ? nullptr : std::get_if<std::vector<float>>(&it->second);
            };
            const auto *value = floats("instance_default");
            const auto grid = baseline.textures.find("instance_grid");
            const auto *mapping = floats("instance_mapping");
            if (!value || value->size() != 1 ||
                (grid != baseline.textures.end() &&
                    (grid->second.image >= appearance.images.size() || !mapping ||
                        mapping->size() != distribution.mapping.size()))) {
                operation_failure = {"invalid_content", "Invalid frozen color distribution"};
                return false;
            }
            distribution.value = value->front();
            if (grid != baseline.textures.end()) {
                distribution.image = grid->second.image;
                std::copy(mapping->begin(), mapping->end(), distribution.mapping.begin());
            }
        }
        const auto image_count = distribution.image ? std::size_t(*distribution.image) : appearance.images.size();
        const auto input = basic_slot_input(raw, image_count, unavailable, distribution);
        if (!input) {
            operation_failure = diagnostics::Failure{unavailable.code, unavailable.message};
            return false;
        }
        return model::reprepare_basic_material(
            input, appearance, index, authored, meshes, programs, operation_output, operation_failure, stop);
    }
}
