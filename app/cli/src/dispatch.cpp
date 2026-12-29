#include "dispatch.hpp"
#include <qcodex/application/material_services.hpp>
#include <qcodex/diagnostics/crash.hpp>

namespace qcodex::cli {
    int execute(Services &services,
        const CommandLine &request,
        application::MaterialServices &materials,
        const application::PerformanceInput *performance,
        std::ostream &output,
        std::ostream &errors,
        std::stop_token stop) {
        switch (request.command) {
        case Command::lui_execute:
        case Command::lui_load:
        case Command::catalog_status:
        case Command::asset_types:
        case Command::asset:
        case Command::catalog_sources:
        case Command::catalog_compact:
        case Command::asset_references:
        case Command::catalog_refresh:
        case Command::catalog_query:
        case Command::catalog_objects:
        case Command::catalog_text:
        case Command::record_data:
        case Command::material_data:
        case Command::model_data:
        case Command::scene_data:
            return run_catalog(services, materials, request, output, errors, stop);
        case Command::capabilities:
        case Command::domains:
        case Command::providers:
        case Command::parse_audit:
        case Command::probe_source:
        case Command::inspect_source:
        case Command::localize:
        case Command::resources:
        case Command::register_resource:
        case Command::select_resource:
        case Command::relocate_resource:
        case Command::remove_resource:
        case Command::update_resources:
            return run_sources(services, request, output, errors, stop);
        case Command::name_lookup:
        case Command::asset_names:
        case Command::export_missing_names:
        case Command::export_name_targets:
        case Command::import_names:
        case Command::import_name_publication:
        case Command::name_import_status:
        case Command::verify_name_imports:
        case Command::clear_name_imports:
        case Command::names_index:
        case Command::names_recover:
        case Command::names_status:
            return run_names(services, request, output, errors, stop);
        case Command::playback:
        case Command::animation_data:
            return run_animation(services, request, output, errors, stop);
        case Command::audio_data:
            return run_audio(services, request, output, errors, stop);
        case Command::compose:
        case Command::vm_sequence:
        case Command::roster:
            return run_composition(services, request, output, errors, stop);
        case Command::export_inspect:
        case Command::export_assets:
        case Command::export_list:
        case Command::export_describe:
        case Command::export_image:
            return run_export(services, request, output, errors, stop);
        case Command::preview:
        case Command::preview_audit:
        case Command::material_scan:
            return run_preview(services, request, materials, performance, output, errors, stop);
        case Command::dictionary:
            return run_dictionary(errors, output, services.name_dictionary, request.dictionary(), stop);
        default:
            diagnostics::fatal("Command has no CLI execution path");
        }
    }
} // namespace qcodex::cli
