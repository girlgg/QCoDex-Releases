#include "console/cancellation.hpp"
#include <qcodex/composition/roster_cache.hpp>
#include <qcodex/cli/application.hpp>
#include <qcodex/application/catalog.hpp>
#include <qcodex/application/lui.hpp>
#include "output.hpp"
#include <qcodex/preview/service.hpp>
#include <iostream>
#include "dispatch.hpp"
#include <qcodex/diagnostics/crash.hpp>

namespace qcodex::cli {
    /** @brief 只报告实际加载的函数统计，不向前端传递 Lua 状态或内部地址。 */
    struct LuaLoadReport {
        std::string schema = "qcodex.lui-load/1", status = "ok";
        std::string asset_id, native_key, module_path, sha256;
        std::size_t stored_bytes, bytecode_bytes;
        bool compressed;
        unsigned version, flags;
        std::size_t prototypes, instructions, upvalues, strings, hashes;
        bool loaded = true, executed = false;
    };

    /// @brief 模块与调用报告，构造函数的强引用由会话保留。
    struct LuaExecutionReport {
        std::string schema = "qcodex.lui-execute/1", status = "ok";
        lui::ExecutionReport execution;
        std::uint64_t added = 0, existing = 0, rejected = 0;
        std::string dictionary_error;
    };

    /// @brief 在初始化报告外单独交付控件树，保留原有 lui-execute 输出合同。
    struct WidgetReport {
        std::string schema = "qcodex.lui-build/1", status = "ok";
        lui::WidgetTree tree;
        LuaExecutionReport initialization;
    };

    /// @brief 分页查看与桌面共用的浏览索引覆盖及部件数量，不输出原生定位载荷。
    struct AssemblyCoverage {
        std::string asset_id, name, status;
        std::vector<std::string> sources, skin_sources;
        std::optional<composition::WeaponEvidence> evidence;
        std::size_t skins = 0, models = 0, variants = 0, blueprints = 0, slots = 0, options = 0, unavailable = 0;
    };
    struct AssemblyPage {
        std::string schema = "qcodex.assembly-page/1";
        std::uint64_t generation = 0, matched = 0;
        std::uint32_t page_number = 1, page_size = 0;
        std::vector<AssemblyCoverage> entries;
    };

    /// @brief 与桌面共用的当前预览变体、有效数值和程序阶段源码。
    struct ImplementationReport {
        std::string schema = "qcodex.material-implementation/1";
        std::string algorithm, program, variant;
        struct Parameter {
            std::string name, type;
            bool editable, supplied;
            material::Value value;
        };
        struct Texture {
            std::uint32_t slot;
            std::optional<std::uint32_t> image;
            std::vector<std::uint32_t> resources;
            std::vector<std::string> inputs;
        };
        struct Stage {
            std::string name;
            std::vector<std::string> entries;
            materials::Source source;
        };
        std::vector<Parameter> parameters;
        std::vector<Texture> textures;
        std::vector<asset::MaterialConstant> constants;
        std::vector<Stage> stages;
    };

    int run_catalog(Services &services,
        const application::MaterialServices &materials,
        const CommandLine &request,
        std::ostream &output,
        std::ostream &errors,
        std::stop_token stop) {
        switch (request.command) {
        case Command::lui_execute:
        case Command::lui_load:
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
            if (request.command == Command::lui_execute) {
                application::LuaExecution result;
                diagnostics::Failure failure;
                lui::PreviewInputs inputs{request.lua_initialization, request.lua_frontend};
                if (request.lua_build) {
                    inputs.construct =
                        lui::Construction{request.lua_factory, request.lua_controller, request.lua_flags};
                }
                if (!application::execute_lua(services.catalog,
                        services.memory,
                        services.name_dictionary,
                        installation,
                        {request.asset_id, request.lua_module},
                        inputs,
                        result,
                        failure,
                        stop)) {
                    if (!result.diagnostics.modules.empty()) {
                        diagnostics::Failure write_failure;
                        LuaExecutionReport report{.status = "error", .execution = std::move(result.diagnostics)};
                        const auto written = request.lua_build
                            ? write_json(output,
                                  WidgetReport{.status = "error", .initialization = std::move(report)},
                                  write_failure)
                            : write_json(output, report, write_failure);
                        if (!written) {
                            return report_failure(errors, write_failure);
                        }
                    }
                    return report_failure(errors, failure);
                }
                const LuaExecutionReport report{.execution = result.session->report(),
                    .added = result.names.added,
                    .existing = result.names.existing,
                    .rejected = result.names.rejected,
                    .dictionary_error = result.names.failure ? result.names.failure->code : ""};
                if (request.lua_build) {
                    if (!write_json(
                            output, WidgetReport{.tree = result.session->tree(), .initialization = report}, failure)) {
                        return report_failure(errors, failure);
                    }
                } else if (!write_json(output, report, failure)) {
                    return report_failure(errors, failure);
                }
                return 0;
            }
            if (request.command == Command::lui_load) {
                std::unique_ptr<lui::Session> session;
                diagnostics::Failure failure;
                if (!application::load_lua(services.catalog,
                        services.memory,
                        installation,
                        {request.asset_id, request.lua_module},
                        session,
                        failure,
                        stop)) {
                    return report_failure(errors, failure);
                }
                const auto &item = session->modules().front();
                const LuaLoadReport report{.asset_id = item.asset.asset_id,
                    .native_key = item.asset.native_key.value_or(""),
                    .module_path = item.module_path,
                    .sha256 = item.sha256,
                    .stored_bytes = item.stored_bytes,
                    .bytecode_bytes = item.bytecode_bytes,
                    .compressed = item.compressed,
                    .version = item.version,
                    .flags = item.flags,
                    .prototypes = item.prototypes,
                    .instructions = item.instructions,
                    .upvalues = item.upvalues,
                    .strings = item.strings,
                    .hashes = item.hashes};
                if (!write_json(output, report, failure)) {
                    return report_failure(errors, failure);
                }
                return 0;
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
            if (request.command == Command::catalog_query && request.location.empty() && !request.resource_id.empty() &&
                request.text_encoding.empty()) {
                source::Registration registration;
                diagnostics::Failure failure;
                if (!services.resource_library.catalog_registration(request.resource_id, registration, failure, stop)) {
                    return report_failure(errors, failure);
                }
                installation = std::move(registration.installation);
            } else if (diagnostics::Failure installation_input_failure;
                !services.resolve_installation(request.location,
                    request.resource_id,
                    installation,
                    installation_input_failure,
                    stop,
                    request.text_encoding,
                    request.command == Command::catalog_refresh && request.sources.empty() && !request.assembly_only)) {
                return report_failure(errors, installation_input_failure);
            }
            if (request.command == qcodex::cli::Command::catalog_refresh) {
                if (request.assembly_only) {
                    diagnostics::Failure failure;
                    std::uint64_t completed = 0;
                    const auto progress = [&](const composition::RosterProgress &p) {
                        completed = p.completed;
                        errors << "assembly_rosters " << completed << "/" << p.total.value_or(0) << " "
                               << localization::render(p.message) << "\n";
                    };
                    const catalog::SourceSelection selection{
                        request.sources.empty() ? catalog::SourceScope::all : catalog::SourceScope::selected,
                        request.sources};
                    if (!services.catalog_loading.prepare_assembly(
                            installation, failure, stop, progress, selection, request.force_refresh)) {
                        return report_failure(errors, failure);
                    }
                    output << "{\"status\":\"ok\",\"prepared_roots\":" << completed << "}\n";
                    return 0;
                }
                catalog::RefreshRequest refresh{installation,
                    {request.sources.empty() ? catalog::SourceScope::all : catalog::SourceScope::selected,
                        request.sources},
                    request.force_refresh,
                    true};
                refresh.refresh_definitions = request.refresh_definitions;
                refresh.fresh_discovery = !request.location.empty() && !installation.members.empty();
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

                options.shaders = request.shaders || request.implementation;
                std::shared_ptr<const asset::SourceMaterial> source_input_value;
                if (diagnostics::Failure source_input_failure; !application::read_material(services.catalog,
                        installation,
                        request.asset_id,
                        std::move(options),
                        preview::Configuration{1,
                            {{"decode_images", request.images || request.implementation},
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
                if (request.implementation) {
                    if (!materials.compiler || source->material >= source->appearance.materials.size()) {
                        return report_failure(errors, {"material_unavailable", "Material not available"});
                    }
                    const auto &data = source->appearance.materials[source->material];
                    const auto &selection = data.adaptation;
                    if (!selection || selection->selected >= selection->candidates.size() ||
                        !selection->candidates[selection->selected].instance) {
                        return report_failure(errors, {"material_unavailable", "No selected material instance"});
                    }
                    const auto &instance = *selection->candidates[selection->selected].instance;
                    application::MaterialInspection inspected;
                    diagnostics::Failure failure;
                    if (!application::inspect_material(*materials.compiler, instance, inspected, failure, stop)) {
                        return report_failure(errors, failure);
                    }
                    const auto &program = *inspected.program;
                    ImplementationReport report;
                    report.algorithm = program.description.key.algorithm;
                    report.program = program.description.key.program;
                    report.variant = program.description.key.variant;
                    for (const auto &param : program.description.parameters) {
                        const auto value = instance.params.find(param.name);
                        const bool supplied = value != instance.params.end();
                        report.parameters.push_back({param.name,
                            param.type.hlsl(),
                            param.editable,
                            supplied,
                            supplied ? value->second : param.default_value});
                    }
                    for (const auto &slot : data.texture_slots) {
                        auto &row = report.textures.emplace_back();
                        row.slot = slot.index;
                        row.image = slot.image;
                        row.resources = slot.resources;
                        if (slot.image) {
                            row.inputs = inspected.image_inputs[*slot.image];
                        }
                    }
                    report.constants = data.constants;
                    for (const auto &phase : program.phases) {
                        auto &stage = report.stages.emplace_back();
                        stage.name = phase.name;
                        for (const auto &entry : phase.entries) {
                            stage.entries.push_back(entry.name);
                        }
                        stage.source = phase.source;
                    }
                    if (!write_json(output, report, failure)) {
                        return report_failure(errors, failure);
                    }
                    return 0;
                }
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
                auto query = request.query;
                if (request.assembly_only) {
                    query.domain = "assembly";
                    const auto weapons = services.weapons.root_types(installation);
                    auto supported = services.characters.root_types(installation);
                    query.character_types = supported;
                    supported.insert(supported.end(), weapons.begin(), weapons.end());
                    if (query.type_ids.empty()) {
                        query.type_ids = supported;
                    }
                    if (supported.empty() || std::ranges::any_of(query.type_ids, [&](const auto &id) {
                        return !std::ranges::contains(supported, id);
                    })) {
                        return report_failure(errors, {"unsupported_asset", "No assembly reader for this type"});
                    }
                }
                if (diagnostics::Failure page_failure; !application::query_catalog(services.catalog,
                        installation,
                        {.query = query,
                            .page = request.catalog_page,
                            .generation = request.catalog_generation.value_or(0),
                            .latest_generation = request.assembly_only && !request.catalog_generation},
                        page,
                        page_failure,
                        stop)) {
                    return report_failure(errors, page_failure);
                }
                if (request.assembly_only) {
                    composition::BrowserPage records;
                    diagnostics::Failure failure;
                    if (!composition::read_browser_groups(
                            services.catalog, installation, page.entries, records, failure, stop)) {
                        return report_failure(errors, failure);
                    }
                    AssemblyPage result;
                    result.generation = page.status.generation;
                    result.matched = page.matched;
                    result.page_number = page.page_number;
                    result.page_size = page.page_size;
                    auto record = records.begin();
                    for (const auto &entry : page.entries) {
                        auto &row = result.entries.emplace_back();
                        row.asset_id = entry.ref.asset_id;
                        row.name = composition::browser_name(entry, "zh-CN");
                        row.sources.push_back(entry.ref.asset_id);
                        row.sources.insert(
                            row.sources.end(), entry.assembly_sources.begin(), entry.assembly_sources.end());
                        if (record == records.end() || record->root != entry.ref) {
                            row.status = "pending";
                            continue;
                        }
                        row.status = record->status;
                        row.evidence = record->evidence;
                        auto member = record;
                        for (std::size_t i = 0; i < row.sources.size(); ++i) {
                            for (const auto &character : member->characters) {
                                row.skins += character.skins.size();
                                for (const auto &skin : character.skins) {
                                    row.skin_sources.push_back(character.asset.asset_id);
                                    row.models += skin.components.size();
                                }
                            }
                            ++member;
                        }
                        for (const auto &weapon : record->weapons) {
                            row.variants += weapon.default_variants.size();
                            row.blueprints += weapon.blueprints.size();
                            if (weapon.default_appearance) {
                                row.models += weapon.default_appearance->parts.size();
                            }
                            for (const auto &a : weapon.default_variants) {
                                row.models += a.parts.size();
                            }
                            for (const auto &a : weapon.blueprints) {
                                row.models += a.parts.size();
                            }
                        }
                        for (const auto &a : record->appearances) {
                            row.unavailable += !a.error_code.empty();
                            row.slots += a.slots.size();
                            for (const auto &slot : a.slots) {
                                row.options += slot.options.size();
                            }
                        }
                        record = member;
                    }
                    if (!write_json(output, result, failure)) {
                        return report_failure(errors, failure);
                    }
                    return 0;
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
