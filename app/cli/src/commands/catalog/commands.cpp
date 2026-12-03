#include "console/cancellation.hpp"
#include <qcodex/cli/application.hpp>
#include <qcodex/application/catalog.hpp>
#include <qcodex/preview/service.hpp>
#include <iostream>
#include "dispatch.hpp"
#include <qcodex/diagnostics/crash.hpp>

namespace qcodex::cli {
    int run_catalog(Services &services,
        const CommandLine &request,
        std::ostream &output,
        std::ostream &errors,
        std::stop_token stop) {
        switch (request.command) {
        case Command::catalog_status:
        case Command::asset_types:
        case Command::asset:
        case Command::catalog_sources: {
            source::SourceContext installation;
            if (diagnostics::Failure installation_input_failure; !services.resolve_installation(request.location,
                    request.resource_id,
                    installation,
                    installation_input_failure,
                    stop,
                    request.text_encoding,
                    request.command == Command::catalog_status)) {
                return report_failure(errors, installation_input_failure);
            }
            if (request.command == qcodex::cli::Command::catalog_sources) {
                catalog::CatalogSources read_1_input_value;
                if (diagnostics::Failure read_1_input_failure; !services.catalog.sources(installation,
                        read_1_input_value,
                        read_1_input_failure,
                        {request.object_query.text, request.object_query.limit},
                        stop)) {
                    return report_failure(errors, read_1_input_failure);
                }
                auto read_1 = std::move(read_1_input_value);
                if (diagnostics::Failure checked_failure;
                    !qcodex::cli::write_sources(output, std::move(read_1), checked_failure)) {
                    return report_failure(errors, checked_failure);
                }

            } else if (request.command == qcodex::cli::Command::asset) {
                catalog::CatalogEntry read_2_input_value;
                if (diagnostics::Failure read_2_input_failure; !services.catalog.asset(
                        installation, request.asset_id, read_2_input_value, read_2_input_failure, stop)) {
                    return report_failure(errors, read_2_input_failure);
                }
                auto read_2 = std::move(read_2_input_value);
                if (diagnostics::Failure checked_failure;
                    !qcodex::cli::write_asset(output, std::move(read_2), checked_failure)) {
                    return report_failure(errors, checked_failure);
                }

            } else {
                qcodex::catalog::CatalogQuery query;
                query.limit = 1;
                query.include_summary = true;
                catalog::CatalogPage page_input_value;
                if (diagnostics::Failure page_input_failure;
                    !services.catalog.query(installation, page_input_value, page_input_failure, query, stop)) {
                    return report_failure(errors, page_input_failure);
                }
                auto page = std::move(page_input_value);
                if (request.command == qcodex::cli::Command::catalog_status) {
                    std::vector<catalog::CatalogSource> sources;
                    if (diagnostics::Failure failure;
                        !services.catalog.source_status(installation, sources, failure, stop)) {
                        return report_failure(errors, failure);
                    }
                    if (diagnostics::Failure checked_failure;
                        !qcodex::cli::write_catalog_status(output, page, sources, checked_failure)) {
                        return report_failure(errors, checked_failure);
                    }

                } else {
                    if (diagnostics::Failure checked_failure;
                        !qcodex::cli::write_asset_types(output, page, checked_failure)) {
                        return report_failure(errors, checked_failure);
                    }
                }
            }
            return 0;
        }
        case Command::catalog_compact: {
            source::SourceContext installation;
            if (diagnostics::Failure installation_input_failure; !services.resolve_installation(request.location,
                    request.resource_id,
                    installation,
                    installation_input_failure,
                    stop,
                    request.text_encoding,
                    true)) {
                return report_failure(errors, installation_input_failure);
            }
            database::Maintenance read_1_input_value;
            if (diagnostics::Failure read_1_input_failure;
                !services.catalog.compact(installation, read_1_input_value, read_1_input_failure, stop)) {
                return report_failure(errors, read_1_input_failure);
            }
            auto read_1 = std::move(read_1_input_value);
            if (diagnostics::Failure checked_failure;
                !qcodex::cli::write_compaction(output, std::move(read_1), checked_failure)) {
                return report_failure(errors, checked_failure);
            }
            return 0;
        }
        case Command::asset_references:
        case Command::catalog_refresh:
        case Command::catalog_query:
        case Command::catalog_objects:
        case Command::catalog_text:
        case Command::record_data:
        case Command::material_data:
        case Command::model_data:
        case Command::scene_data: {
            source::SourceContext installation;
            if (diagnostics::Failure installation_input_failure; !services.resolve_installation(request.location,
                    request.resource_id,
                    installation,
                    installation_input_failure,
                    stop,
                    request.text_encoding,
                    request.command == Command::catalog_refresh && request.sources.empty())) {
                return report_failure(errors, installation_input_failure);
            }
            if (request.command == qcodex::cli::Command::catalog_refresh) {
                catalog::RefreshRequest refresh{installation,
                    {request.sources.empty() ? catalog::SourceScope::all : catalog::SourceScope::selected,
                        request.sources},
                    request.force_refresh,
                    true};
                refresh.refresh_definitions = request.refresh_definitions;
                const auto report =
                    services.catalog_loading.refresh(std::move(refresh), stop, catalog_progress(errors));
                if (diagnostics::Failure failure; !qcodex::cli::write_refresh(output,
                        report,
                        failure,
                        report.failure ? (report.cancelled ? "cancelled" : "partial") : std::string_view{})) {
                    return report_failure(errors, failure);
                }
                if (report.failure) {
                    return report_failure(errors, *report.failure);
                }
                return 0;
            }
            if (request.command == qcodex::cli::Command::asset_references) {
                asset::ReferenceGraph read_1_input_value;
                if (diagnostics::Failure read_1_input_failure; !services.catalog.references(
                        installation, request.reference_query, read_1_input_value, read_1_input_failure, stop)) {
                    return report_failure(errors, read_1_input_failure);
                }
                auto read_1 = std::move(read_1_input_value);
                diagnostics::Failure failure;
                if (!qcodex::cli::write_references(output, read_1, failure)) {
                    return report_failure(errors, failure);
                }
                return 0;
            }
            if (request.command == qcodex::cli::Command::catalog_objects) {
                catalog::CatalogObjectPage read_2_input_value;
                if (diagnostics::Failure read_2_input_failure; !services.catalog.objects(
                        installation, read_2_input_value, read_2_input_failure, request.object_query, stop)) {
                    return report_failure(errors, read_2_input_failure);
                }
                auto read_2 = std::move(read_2_input_value);
                if (diagnostics::Failure checked_failure;
                    !qcodex::cli::write_objects(output, std::move(read_2), checked_failure)) {
                    return report_failure(errors, checked_failure);
                }
                return 0;
            }
            if (request.command == qcodex::cli::Command::material_data) {
                qcodex::asset::MaterialReadOptions options;

                options.shaders = request.shaders;
                std::shared_ptr<const asset::SourceMaterial> source_input_value;
                if (diagnostics::Failure source_input_failure; !application::read_material(services.catalog,
                        installation,
                        request.asset_id,
                        std::move(options),
                        preview::Configuration{1,
                            {{"decode_images", request.images},
                                {"all_images", request.all_images},
                                {"mip",
                                    request.mip ? glz::generic_sorted_u64(std::uint64_t(*request.mip))
                                                : glz::generic_sorted_u64{}}}},
                        source_input_value,
                        source_input_failure,
                        stop)) {
                    return report_failure(errors, source_input_failure);
                }
                auto source = std::move(source_input_value);
                if (diagnostics::Failure checked_failure;
                    !qcodex::cli::write_material(output, *source, checked_failure)) {
                    return report_failure(errors, checked_failure);
                }
                return 0;
            }
            if (request.command == qcodex::cli::Command::model_data) {
                qcodex::asset::ModelReadOptions options;
                for (const auto &id : request.dependency_assets) {
                    catalog::CatalogEntry entry;
                    diagnostics::Failure failure;
                    if (!services.catalog.asset(installation, id, entry, failure, stop)) {
                        return report_failure(errors, failure);
                    }
                    options.dependency_selections.push_back(std::move(entry.ref));
                }
                options.shaders = request.shaders;
                options.materials = request.materials;
                std::shared_ptr<const asset::SourceModel> source_input_value;
                if (diagnostics::Failure source_input_failure; !application::read_model(services.catalog,
                        installation,
                        request.asset_id,
                        std::move(options),
                        preview::Configuration{1,
                            {{"decode_images", request.images},
                                {"all_images", request.all_images},
                                {"mip",
                                    request.mip ? glz::generic_sorted_u64(std::uint64_t(*request.mip))
                                                : glz::generic_sorted_u64{}},
                                {"lod", std::uint64_t(request.lod)}}},
                        source_input_value,
                        source_input_failure,
                        stop)) {
                    return report_failure(errors, source_input_failure);
                }
                auto source = std::move(source_input_value);
                if (diagnostics::Failure checked_failure; !qcodex::cli::write_model(output, *source, checked_failure)) {
                    return report_failure(errors, checked_failure);
                }
                return 0;
            }
            if (request.command == qcodex::cli::Command::scene_data) {
                qcodex::asset::SceneReadOptions options;

                options.shaders = request.shaders;
                options.materials = request.materials;
                std::shared_ptr<const asset::SourceScene> source_input_value;
                if (diagnostics::Failure source_input_failure; !application::read_scene(services.catalog,
                        installation,
                        request.asset_id,
                        std::move(options),
                        preview::Configuration{1,
                            {{"decode_images", request.images},
                                {"all_images", request.all_images},
                                {"mip",
                                    request.mip ? glz::generic_sorted_u64(std::uint64_t(*request.mip))
                                                : glz::generic_sorted_u64{}}}},
                        source_input_value,
                        source_input_failure,
                        stop)) {
                    return report_failure(errors, source_input_failure);
                }
                auto source = std::move(source_input_value);
                if (diagnostics::Failure checked_failure; !qcodex::cli::write_scene(output, *source, checked_failure)) {
                    return report_failure(errors, checked_failure);
                }
                return 0;
            }
            if (request.command == qcodex::cli::Command::catalog_query) {
                catalog::CatalogPage page;
                if (diagnostics::Failure page_failure; !application::query_catalog(services.catalog,
                        installation,
                        {request.query, request.catalog_page, request.catalog_generation.value_or(0)},
                        page,
                        page_failure,
                        stop)) {
                    return report_failure(errors, page_failure);
                }
                if (diagnostics::Failure checked_failure; !cli::write_catalog(output, page, checked_failure)) {
                    return report_failure(errors, checked_failure);
                }

            } else if (request.command == qcodex::cli::Command::record_data) {
                catalog::CatalogEntry entry_input_value;
                if (diagnostics::Failure entry_input_failure; !services.catalog.asset(
                        installation, request.asset_id, entry_input_value, entry_input_failure, stop)) {
                    return report_failure(errors, entry_input_failure);
                }
                auto entry = std::move(entry_input_value);
                if (!entry.record_available) {
                    return report_failure(errors, {"unsupported_asset", "This asset has no native record view"});
                }
                qcodex::preview::Request preview_request;
                preview_request.origin = qcodex::preview::AssetOrigin{entry.ref};
                preview_request.previewer_id = "builtin.preview.record";
                qcodex::preview::Session session_input_value;
                if (diagnostics::Failure session_input_failure; !services.previews.open(
                        installation, std::move(preview_request), session_input_value, session_input_failure)) {
                    return report_failure(errors, session_input_failure);
                }
                auto session = std::move(session_input_value);
                std::shared_ptr<const qcodex::preview::Snapshot> snapshot_input_value;
                if (diagnostics::Failure snapshot_input_failure;
                    !session.wait(snapshot_input_value, snapshot_input_failure, stop)) {
                    return report_failure(errors, snapshot_input_failure);
                }
                auto snapshot = std::move(snapshot_input_value);
                const auto *record = std::get_if<std::shared_ptr<const asset::SourceRecord>>(&snapshot->source);
                if (!record || !*record) {
                    return report_failure(
                        errors, {"unsupported_asset", "The selected preview has no native record view"});
                }
                if (diagnostics::Failure checked_failure; !qcodex::cli::write_record(
                        output, **record, checked_failure, snapshot->record_hex, snapshot->record_metadata)) {
                    return report_failure(errors, checked_failure);
                }

            } else {
                catalog::CatalogEntry entry_input_value;
                if (diagnostics::Failure entry_input_failure; !services.catalog.asset(
                        installation, request.asset_id, entry_input_value, entry_input_failure, stop)) {
                    return report_failure(errors, entry_input_failure);
                }
                auto entry = std::move(entry_input_value);
                asset::SourceText text_input_value;
                if (diagnostics::Failure text_input_failure;
                    !services.catalog.text(installation, entry.ref, text_input_value, text_input_failure, stop)) {
                    return report_failure(errors, text_input_failure);
                }
                auto text = std::move(text_input_value);
                if (diagnostics::Failure checked_failure; !qcodex::cli::write_text(output, text, checked_failure)) {
                    return report_failure(errors, checked_failure);
                }
            }
            return 0;
        }
        default:
            diagnostics::fatal("Command routed to the wrong CLI group");
        }
    }

} // namespace qcodex::cli
