#include <qcodex/serialization/binary.hpp>
#include <qcodex/localization/message.hpp>
#include "materials.hpp"
#include "geometry.hpp"
#include "world_deformation.hpp"
#include "material_packet.hpp"
#include "read_progress.hpp"
#include "shaders.hpp"
#include <format>
namespace qcodex::asset_readers::ff25::native {
    asset::ProviderPayload MaterialReader::mark_receivers(std::size_t slots) const {
        asset::ProviderPayload payload{"native", "ff.world_mark_receivers", 1};
        payload.bytes.resize(slots);
        for (const auto &binding : result.model_slots) {
            if (binding.slot < slots && binding.material && *binding.material < mark_permissions.size()) {
                payload.bytes[binding.slot] = static_cast<std::uint8_t>(mark_permissions[*binding.material]);
            }
        }
        return payload;
    }

    void MaterialReader::request_reference_world_surface() {
        world_surface_requested = true;
    }

    bool MaterialReader::scene_materials(std::span<const std::optional<View>> views,
        std::vector<std::optional<std::string>> &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::GeometryReadProgressSink &progress) {
        std::vector<std::optional<std::string>> keys;
        keys.reserve(views.size());
        ReadStage materials(progress, asset::GeometryReadPhase::materials, views.size());
        for (const auto view : views) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            asset::ModelMaterialBinding binding;
            binding.slot = static_cast<std::uint32_t>(result.model_slots.size());
            std::optional<std::string> key;
            if (diagnostics::Failure attempt_1_failure; ![&]() -> bool {
                if (view) {
                    std::uint32_t read_1;
                    if (!material(*view, read_1, attempt_1_failure)) {
                        return false;
                    }
                    binding.material = read_1;
                    key = result.materials.at(*binding.material).logical_key;
                    if (world_surface_requested) {
                        reference_world_materials.insert(read_1);
                    }
                } else {
                    binding.diagnostic = asset::DataDiagnostic{
                        "null_material", qcodex::localization::message("message.materials.empty_material_reference")};
                }
                return true;
            }()) {
                const auto &e = attempt_1_failure;
                if (e.code == "cancelled" || e.code == "source_changed") {
                    operation_failure = diagnostics::Failure(e);
                    return false;
                }
                binding.diagnostic = asset::DataDiagnostic{e.code, e.message};
            }
            keys.push_back(std::move(key));
            result.model_slots.push_back(std::move(binding));
            materials.update(keys.size());
        }
        operation_output = std::move(keys);
        return true;
    }
}
