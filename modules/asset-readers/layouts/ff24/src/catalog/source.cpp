#include <qcodex/cache/contracts.hpp>
#include <qcodex/sources/resource_service.hpp>
#include <qcodex/asset_readers/iw_fastfile/index_memory.hpp>
#include <qcodex/asset_readers/model/assembly.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include "../native/material_fields.hpp"
#include <qcodex/serialization/cbor.hpp>
#include <qcodex/localization/message.hpp>
#include <array>
#include <qcodex/asset_readers/ff24/source.hpp>
#include "source_input.hpp"
#include "names.hpp"
#include "name_labels.hpp"
#include "images.hpp"
#include "materials.hpp"
#include "models.hpp"
#include "animations.hpp"
#include "sound.hpp"
#include "configuration.hpp"
#include "records.hpp"
#include "audit.hpp"
#include "scenes.hpp"
#include "../composition/roster.hpp"
#include "native_export.hpp"
#include "../native/material_vertices.hpp"
#include "../native/material_programs.hpp"
#include "types.hpp"
#include "../formats/ff24.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <format>
namespace qcodex::asset_readers::ff24 {
    /// @brief 已选择程序的提供方输入投影视图；其余声明成员不由准备流程解释。
    struct ProgramProjection {
        std::string projection;
    };
    namespace {
        std::string lower(std::string value) {
            for (auto &c : value) {
                if (c >= 'A' && c <= 'Z') {
                    c += 32;
                }
            }
            return value;
        }
        bool candidate(const std::filesystem::path &path,
            asset::SourceCandidate &operation_output,
            diagnostics::Failure &operation_failure,
            std::optional<std::string> observation = {}) {
            std::string key;
            if (!io::encode_path(path, key, operation_failure)) {
                return false;
            }
            std::replace(key.begin(), key.end(), '\\', '/');
            std::string name;
            if (!io::encode_path(path.filename(), name, operation_failure)) {
                return false;
            }
            operation_output =
                asset::SourceCandidate{path, lower(std::move(key)), std::move(name), std::move(observation)};
            return true;
        }
        class SourceAdapter final : public asset::ISourceAdapter {
        public:
            SourceAdapter(std::filesystem::path cache,
                std::shared_ptr<cache::ICache> cpu,
                std::shared_ptr<const names::IDictionary> dictionary,
                std::shared_ptr<const material::IProgramInputsResolver> programs)
                : cpu_cache(std::move(cpu)), cdn(std::move(cache)), dictionary(std::move(dictionary)),
                  programs(std::move(programs)) {
                if (!cpu_cache || !this->dictionary || !this->programs) {
                    diagnostics::fatal("FF24 reader services are required");
                }
            }
            bool recognizes(const std::filesystem::path &path,
                bool &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) const override {
                bool legacy_value;
                if (!formats::format_adapter()->accepts(path, legacy_value, operation_failure, stop)) {
                    return false;
                }

                operation_output = std::move(legacy_value);
                return true;
            }
            asset::SourceAdapterDescription descriptor() const override {
                auto result = catalog_detail::description();
                result.material_type_ids = {"native:24:0000000b"};
                result.asset_source_formats = {"ff24-fastfile-iwffa100-v24"};
                result.display_name_domains = {"map", "assembly"};
                result.display_name_reader_revision = "ff24-display-names-4";
                return result;
            }
            bool display_names(const source::SourceContext &game,
                std::span<const asset::DisplayNameTarget> targets,
                asset::SourceDisplayNames &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                if (!references) {
                    operation_failure = {"references_required", "FF24 display names require a frozen catalog view"};
                    return false;
                }
                std::vector<asset::DisplayNameTarget> assembly, maps;
                for (const auto &target : targets) {
                    if (target.asset.type_id == "native:24:000000dd" || target.asset.type_id == "native:24:0000003d" ||
                        target.asset.type_id == "native:24:000000de") {
                        assembly.push_back(target);
                    } else {
                        maps.push_back(target);
                    }
                }
                asset::SourceDisplayNames result, assembly_names;
                if (!catalog_detail::scene_names(cpu_cache, game, maps, result, operation_failure, stop, *references) ||
                    !roster::display_names(
                        cpu_cache, game, assembly, assembly_names, operation_failure, stop, *references)) {
                    return false;
                }
                result.entries.insert(
                    result.entries.end(), assembly_names.entries.begin(), assembly_names.entries.end());
                result.sources.insert(
                    result.sources.end(), assembly_names.sources.begin(), assembly_names.sources.end());
                result.lookups.insert(
                    result.lookups.end(), assembly_names.lookups.begin(), assembly_names.lookups.end());
                operation_output = std::move(result);
                return true;
            }
            std::vector<asset::DomainDeclaration> domains() const override {
                using C = asset::DomainClass;
                constexpr auto contract = "modules/asset-readers/layouts/ff24/src/catalog/source.cpp";
                std::vector<asset::DomainDeclaration> result;
                const std::pair<const char *, unsigned> content[] = {{"model", 9},
                    {"material", 11},
                    {"image", 21},
                    {"map", 50},
                    {"animation", 7},
                    {"record", 66},
                    {"audio", 193}};
                for (const auto &[id, kind] : content) {
                    result.push_back({id,
                        {std::format("native:24:{:08x}", kind)},
                        {C::wired, C::wired, C::unsupported},
                        contract,
                        qcodex::localization::message(
                            "message.source.initial_offline_content_reading_unknown_load_dependencies_streams_and_material_semantics_retain_diagnostics")});
                    if (kind == 9) {
                        result.back().type_ids.push_back("native:24:00000008");
                    }
                }
                result.push_back({"assembly",
                    {"native:24:000000dd", "native:24:000000de", "native:24:0000003d"},
                    {C::raw_only, C::unsupported, C::raw_only},
                    contract,
                    qcodex::localization::message("ui.DataPreview.title")});
                asset::DomainDeclaration data{"data",
                    {},
                    {C::wired, C::wired, C::raw_only},
                    contract,
                    qcodex::localization::message("ui.DataPreview.title")};
                for (unsigned kind = 0; kind < catalog_detail::types.size(); ++kind) {
                    if (!catalog_detail::data_record_type(kind)) {
                        continue;
                    }
                    auto type = std::format("native:24:{:08x}", kind);
                    const bool owned = std::ranges::any_of(result, [&](const auto &domain) {
                        return std::ranges::find(domain.type_ids, type) != domain.type_ids.end();
                    });
                    if (!owned) {
                        data.type_ids.push_back(std::move(type));
                    }
                }
                result.push_back(std::move(data));
                asset::DomainDeclaration catalog{"catalog",
                    {},
                    {C::unsupported, C::wired, C::raw_only},
                    contract,
                    qcodex::localization::message(
                        "message.source.native_serialized_body_and_reference_index_extraction_no_content_conversion_preview_is_registered")};
                for (unsigned kind = 0; kind < catalog_detail::types.size(); ++kind) {
                    auto type = std::format("native:24:{:08x}", kind);
                    if (!std::ranges::any_of(result, [&](const auto &domain) {
                        return std::ranges::find(domain.type_ids, type) != domain.type_ids.end();
                    })) {
                        catalog.type_ids.push_back(std::move(type));
                    }
                }
                result.push_back(std::move(catalog));
                return result;
            }
            std::vector<asset::SourceTypeCount> declared_types() const override {
                std::vector<asset::SourceTypeCount> result;
                for (std::size_t n = 0; n < catalog_detail::types.size(); ++n) {
                    const auto name = std::string(catalog_detail::types[n].name);
                    result.push_back({std::format("native:24:{:08x}", n), std::format("0x{:08x}", n), name, name, 0});
                }
                return result;
            }
            bool discover(const source::SourceContext &installation,
                std::vector<asset::SourceCandidate> &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel) const override {
                if (!formats::validate_source_context(installation, operation_failure)) {
                    return false;
                }

                std::vector<asset::SourceCandidate> result;
                std::filesystem::file_status input_status;
                if (!io::query_status(installation.input, input_status, operation_failure)) {
                    return false;
                }
                if (std::filesystem::is_regular_file(input_status)) {
                    qcodex::asset::SourceCandidate selected;
                    if (!observe(installation, installation.input, selected, operation_failure, cancel)) {
                        return false;
                    }
                    operation_output = std::move(std::vector<asset::SourceCandidate>{std::move(selected)});
                    return true;
                }
                std::vector<std::filesystem::directory_entry> entries;
                if (!sources::files(installation, false, entries, operation_failure, cancel)) {
                    return false;
                }
                for (const auto &f : entries) {
                    if ((cancel).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    std::filesystem::file_status type;
                    if (!io::query_link_status(f.path(), type, operation_failure)) {
                        return false;
                    }
                    if (std::filesystem::is_regular_file(type) && !std::filesystem::is_symlink(type) &&
                        io::filename_equals(f.path().extension(), L".ff")) {
                        bool supported = false;
                        asset::SourceCandidate found;
                        if (!observe_file(installation, f.path(), found, supported, operation_failure, cancel)) {
                            return false;
                        }
                        if (supported) {
                            result.push_back(std::move(found));
                        }
                    }
                }
                std::ranges::sort(result, [](const auto &a, const auto &b) {
                    const auto x = lower(a.display_name), y = lower(b.display_name);
                    return x == y ? a.display_name < b.display_name : x < y;
                });
                operation_output = std::move(result);
                return true;
            }
            bool observe(const source::SourceContext &installation,
                const std::filesystem::path &path,
                asset::SourceCandidate &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel) const override {
                bool supported = false;
                if (!observe_file(installation, path, operation_output, supported, operation_failure, cancel)) {
                    return false;
                }
                if (!supported) {
                    operation_failure = {"unsupported_source", "Resource is not IW FastFile v24.1"};
                    return false;
                }
                return true;
            }
            /** @brief 同一 FF/FP lease 完成头部识别、物理观察和目录额度估算，避免发现后再次打开候选。 */
            bool observe_file(const source::SourceContext &installation,
                const std::filesystem::path &path,
                asset::SourceCandidate &operation_output,
                bool &supported,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel) const {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                std::filesystem::path checked_input_value;
                if (!catalog_detail::checked_path(installation, path, checked_input_value, operation_failure)) {
                    return false;
                }
                auto checked = std::move(checked_input_value);
                io::ReadOnlyFile file;
                if (!io::ReadOnlyFile::open(checked, file, operation_failure)) {
                    return false;
                }
                supported = false;
                if (file.opened_observation().size < 16) {
                    return file.verify(operation_failure);
                }
                std::array<std::uint8_t, 16> header;
                if (!file.read_into(0, std::as_writable_bytes(std::span(header)), operation_failure, cancel)) {
                    return false;
                }
                std::uint32_t version, revision;
                if (!native::u32(header, 8, version, operation_failure) ||
                    !native::u32(header, 12, revision, operation_failure)) {
                    return false;
                }
                supported = native::magic(header, "IWffa100") && version == 24 && revision == 1;
                if (!supported) {
                    return file.verify(operation_failure);
                }
                catalog_detail::SourceLease lease;
                if (!catalog_detail::SourceLease::open(checked,
                        lease,
                        operation_failure,
                        &installation,
                        cancel,
                        std::make_shared<io::ReadOnlyFile>(std::move(file)))) {
                    return false;
                }

                std::optional<std::string> key_input_value;
                if (!lease.observation_key(key_input_value, operation_failure)) {
                    return false;
                }
                auto key = std::move(key_input_value);
                asset::SourceCandidate result_input_value;
                if (!candidate(checked, result_input_value, operation_failure, std::move(key))) {
                    return false;
                }
                auto result = std::move(result_input_value);
                result.components = lease.components();
                if (!iw_fastfile::index_memory(
                        *lease.file, lease.patch.get(), result.index_memory_bytes, operation_failure, cancel) ||
                    !lease.verify(operation_failure)) {
                    return false;
                }
                operation_output = std::move(result);
                return true;
            }
            bool index(const source::SourceContext &i,
                const std::filesystem::path &p,
                asset::ISourceIndexSink &sink,
                asset::SourceIndex &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token c,
                const asset::SourceProgressSink &s) const override {
                return catalog_detail::index(cpu_cache, i, p, sink, operation_output, operation_failure, c, s);
            }
            bool inspect(const source::SourceContext &i,
                const std::filesystem::path &p,
                asset::SourceInspection &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token c,
                const asset::SourceProgressSink &s) const override {
                asset::SourceInspection legacy_value_input_value;
                if (!catalog_detail::inspect(cpu_cache, i, p, legacy_value_input_value, operation_failure, c, s)) {
                    return false;
                }
                auto legacy_value = std::move(legacy_value_input_value);
                operation_output = std::move(legacy_value);
                return true;
            }
            bool audit(const source::SourceContext &installation,
                const std::filesystem::path &path,
                const asset::ParseAuditOptions &options,
                asset::SourceParseAudit &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                return catalog_detail::parse_audit(
                    cpu_cache, installation, path, options, cdn, output, failure, stop, references);
            }
            bool file_names_needed(const asset::FileNameTarget &target) const override {
                return catalog_detail::file_names_needed(target);
            }
            bool file_names(const source::SourceContext &i,
                const asset::FileNameTarget &t,
                asset::SourceNames &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token c) const override {
                asset::SourceNames legacy_value_input_value;
                if (!catalog_detail::file_names(cpu_cache, i, t, legacy_value_input_value, operation_failure, c)) {
                    return false;
                }
                auto legacy_value = std::move(legacy_value_input_value);
                operation_output = std::move(legacy_value);
                return true;
            }
            bool localize(const source::SourceContext &game,
                const std::filesystem::path &path,
                asset::SourceLocalization &output,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel,
                const asset::SourceProgressSink &progress,
                const asset::LocalizationReadOptions &options) const override {
                return catalog_detail::localize(
                    cpu_cache, game, path, output, operation_failure, cancel, progress, options);
            }
            bool record_available(const asset::AssetRef &ref) const override {
                return catalog_detail::configuration_record_available(ref);
            }
            bool references_available(const asset::AssetRef &ref) const override {
                return catalog_detail::model_available(ref) || catalog_detail::material_references_available(ref) ||
                    catalog_detail::configuration_references_available(ref);
            }
            bool references(const source::SourceContext &context,
                const asset::AssetRef &ref,
                asset::SourceReceipt &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                if (catalog_detail::model_available(ref)) {
                    return catalog_detail::model_references(cpu_cache, context, ref, output, failure, stop, references);
                }
                if (catalog_detail::material_references_available(ref)) {
                    return catalog_detail::material_references(
                        cpu_cache, context, ref, output, failure, stop, references);
                }
                return catalog_detail::configuration_references(
                    cpu_cache, context, ref, output, failure, stop, references);
            }
            bool record(const source::SourceContext &context,
                const asset::AssetRef &ref,
                asset::SourceRecord &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const catalog::IReferences *references,
                bool include_body) const override {
                return catalog_detail::configuration_record(
                    cpu_cache, context, ref, output, failure, stop, references, include_body);
            }
            bool text(const source::SourceContext &,
                const asset::AssetRef &,
                asset::SourceText &,
                diagnostics::Failure &operation_failure,
                std::stop_token) const override {
                operation_failure = diagnostics::Failure{"unsupported_type",
                    localization::message("message.source.iw_ff24_has_no_content_reader",
                        {qcodex::localization::message("message.source.text_preview")})};
                return false;
            }
            bool image_available(const asset::AssetRef &ref) const override {
                return catalog_detail::image_available(ref);
            }
            bool image(const source::SourceContext &i,
                const asset::AssetRef &r,
                const asset::ImageReadOptions &o,
                asset::SourceImage &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token c,
                const catalog::IReferences *references) const override {
                asset::SourceImage result_input_value;
                if (!catalog_detail::image(
                        cpu_cache, i, r, o, cdn, result_input_value, operation_failure, c, references)) {
                    return false;
                }
                auto result = std::move(result_input_value);
                if (!catalog_detail::name_labels(result, *this->dictionary, operation_failure, c)) {
                    return false;
                }

                if (!result.lease->verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(result);
                return true;
            }
            bool model_available(const asset::AssetRef &ref) const override {
                return catalog_detail::model_available(ref);
            }
            bool open_model_materials(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                std::unique_ptr<asset::IModelMaterialsReader> &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                return catalog_detail::open_model_materials(
                    cpu_cache, installation, ref, output, failure, stop, references, cdn);
            }
            bool model(const source::SourceContext &i,
                const asset::AssetRef &ref,
                const asset::ModelReadOptions &options,
                asset::SourceModel &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                asset::SourceModel result_input_value;
                if (!catalog_detail::model(
                        cpu_cache, i, ref, options, result_input_value, operation_failure, stop, references, cdn)) {
                    return false;
                }
                auto result = std::move(result_input_value);
                if (!catalog_detail::name_labels(result, *this->dictionary, operation_failure, stop)) {
                    return false;
                }

                if (!result.lease->verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(result);
                return true;
            }
            bool animation_available(const asset::AssetRef &ref) const override {
                return catalog_detail::animation_available(ref);
            }
            bool animation(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                const asset::AnimationReadOptions &options,
                asset::SourceAnimation &output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                asset::SourceAnimation result;
                if (!catalog_detail::animation(
                        cpu_cache, installation, ref, options, cdn, result, operation_failure, stop, references) ||
                    !catalog_detail::name_labels(result, *dictionary, operation_failure, stop) ||
                    !result.lease->verify(operation_failure)) {
                    return false;
                }
                output = std::move(result);
                return true;
            }
            bool skeleton(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                asset::SourceSkeleton &output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                return catalog_detail::skeleton(
                    cpu_cache, installation, ref, output, operation_failure, stop, references);
            }
            bool audio_available(const asset::AssetRef &ref) const override {
                catalog_detail::Occurrence selected;
                diagnostics::Failure failure;
                return catalog_detail::occurrence(ref, selected, failure) && selected.kind == 193;
            }
            bool audio(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                asset::SourceAudio &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const catalog::IReferences * = nullptr,
                const asset::AudioReadOptions &options = {}) const override {
                if (options.locale || options.variation) {
                    failure = {"unsupported_audio_selection",
                        localization::message("message.media-previewer.audio_selection_not_supported")};
                    return false;
                }
                return catalog_detail::read_sound(cpu_cache, installation, ref, cdn, output, failure, stop);
            }
            bool scene_available(const asset::AssetRef &ref) const override {
                return catalog_detail::scene_available(ref);
            }
            bool scene(const source::SourceContext &context,
                const asset::AssetRef &ref,
                const asset::SceneReadOptions &options,
                asset::SourceScene &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                return scene_request(context, ref, options, output, failure, stop, references, {});
            }
            /** @brief 普通 World 预览独立选择资产参考几何和文件局部材质；严格 scene/export 不创建该策略。 */
            bool geometry_preview(const source::SourceContext &context,
                const asset::AssetRef &ref,
                const asset::GeometryPreviewOptions &options,
                asset::GeometryPreviewSource &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                if (ref.type_id == "native:24:00000008" && std::holds_alternative<asset::ModelReadOptions>(options)) {
                    asset::SourceModel decoded;
                    if (!model(context,
                            ref,
                            std::get<asset::ModelReadOptions>(options),
                            decoded,
                            failure,
                            stop,
                            references)) {
                        return false;
                    }
                    auto result = std::make_shared<asset::SourceGeometryPreview>();
                    static_cast<asset::SourceReceipt &>(*result) =
                        std::move(static_cast<asset::SourceReceipt &>(decoded));
                    result->asset = ref;
                    result->scene.logical_key = std::move(decoded.model.logical_key);
                    result->scene.source_units_per_meter = decoded.model.source_units_per_meter;
                    for (auto &mesh : decoded.model.meshes) {
                        if (stop.stop_requested()) {
                            failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        ::qcodex::asset_readers::model::append_surface_preview(
                            *result, mesh.surface_index, std::move(mesh));
                    }
                    if (!result->validate(failure)) {
                        return false;
                    }
                    output = std::shared_ptr<const asset::SourceGeometryPreview>(std::move(result));
                    return true;
                }
                const auto *scene_options = std::get_if<asset::SceneReadOptions>(&options);
                if (!scene_options) {
                    return asset::ISourceAdapter::geometry_preview(
                        context, ref, options, output, failure, stop, references);
                }
                asset::ProviderPayload reference;
                if (!catalog_detail::world_reference_material_request(reference, failure)) {
                    return false;
                }
                asset::SourceScene scene;
                if (!scene_request(context, ref, *scene_options, scene, failure, stop, references, reference)) {
                    return false;
                }
                output = std::make_shared<const asset::SourceScene>(std::move(scene));
                return true;
            }
            /** @brief 两个既有读取入口共用完整来源、名称和 lease 核验；参考请求只由预览入口显式传入。 */
            bool scene_request(const source::SourceContext &i,
                const asset::AssetRef &r,
                const asset::SceneReadOptions &o,
                asset::SourceScene &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token c,
                const catalog::IReferences *references,
                const std::optional<asset::ProviderPayload> &reference_material_request) const {
                if (o.vehicle_context) {
                    operation_failure = {
                        "scene_vehicle_context_unavailable", "This source has no vehicle context reader"};
                    return false;
                }
                if (o.vehicle_track_phases) {
                    operation_failure = {"scene_track_phase_unavailable", "This source has no track phase binding"};
                    return false;
                }
                if (!o.vehicle_track_motion.empty()) {
                    operation_failure = {"scene_track_motion_unavailable", "This source has no track motion graph"};
                    return false;
                }
                if (o.environment_member) {
                    operation_failure = {"scene_environment_unavailable",
                        "This source has no selectable world environment member table"};
                    return false;
                }
                if (o.mode_ordinal) {
                    operation_failure = {"unsupported_scene_mode",
                        localization::message("message.media-previewer.scene_mode_not_supported")};
                    return false;
                }
                asset::SourceScene result_input_value;
                if (!catalog_detail::scene(cpu_cache,
                        i,
                        r,
                        o,
                        result_input_value,
                        operation_failure,
                        c,
                        references,
                        cdn,
                        reference_material_request)) {
                    return false;
                }
                auto result = std::move(result_input_value);
                if (!catalog_detail::name_labels(result, *this->dictionary, operation_failure, c)) {
                    return false;
                }

                if (!result.lease->verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(result);
                return true;
            }
            bool material_available(const asset::AssetRef &ref) const override {
                return catalog_detail::material_available(ref);
            }
            bool native_asset(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                asset::SourceNative &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *) const override {
                asset::SourceNative legacy_value_input_value;
                if (!catalog_detail::native_export(
                        cpu_cache, installation, ref, legacy_value_input_value, operation_failure, stop)) {
                    return false;
                }
                auto legacy_value = std::move(legacy_value_input_value);
                operation_output = std::move(legacy_value);
                return true;
            }
            bool material(const source::SourceContext &i,
                const asset::AssetRef &ref,
                const asset::MaterialReadOptions &o,
                asset::SourceMaterial &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token c,
                const catalog::IReferences *references) const override {
                if (o.program_source) {
                    operation_failure = {
                        "unsupported_asset", "FF24 materials resolve their program from the native material"};
                    return false;
                }
                asset::SourceMaterial result_input_value;
                if (!catalog_detail::material(
                        cpu_cache, i, ref, o, cdn, result_input_value, operation_failure, c, references)) {
                    return false;
                }
                auto result = std::move(result_input_value);
                if (!catalog_detail::name_labels(result, *this->dictionary, operation_failure, c)) {
                    return false;
                }

                if (!result.lease->verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(result);
                return true;
            }
            bool material_image(const source::SourceContext &i,
                const asset::SourceReceipt &s,
                const asset::MaterialImage &image,
                std::uint32_t index,
                const asset::ImageReadOptions &o,
                asset::SourceMaterialImage &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token c,
                const catalog::IReferences *) const override {
                asset::SourceMaterialImage read_1_input_value;
                if (!catalog_detail::material_image(
                        i, s, image, index, o, cdn, read_1_input_value, operation_failure, c)) {
                    return false;
                }
                auto read_1 = std::move(read_1_input_value);
                operation_output = std::move(std::move(read_1));
                return true;
            }
            /** @brief 从完整原生快照重新核验程序和顶点材质输入，保留各 mesh 的参考请求策略。
             * @note 派生配置按原始 PS/VS、packet 和启用位重算；不依赖未标记 CBOR 同形 variant 的推断。
             */
            bool material_preview(const asset::SourceReceipt &,
                const asset::AppearanceData &appearance,
                std::uint32_t index,
                const material::InstanceDesc &authored,
                asset::MaterialPreviewPurpose,
                std::span<const asset::MeshData> meshes,
                const asset::SceneGeometry *scene,
                asset::MaterialPreview &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) const override {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (index >= appearance.materials.size()) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.source.preview_material_index_is_out_of_range")};
                    return false;
                }
                const auto &source = appearance.materials[index];
                if (!source.adaptation || source.adaptation->selected >= source.adaptation->candidates.size()) {
                    operation_failure = diagnostics::Failure{"required_input_missing",
                        qcodex::localization::message("message.source.preview_has_no_selected_source")};
                    return false;
                }
                const auto &selected = source.adaptation->candidates[source.adaptation->selected];
                if (selected.diagnostic) {
                    operation_failure = diagnostics::Failure{selected.diagnostic->code, selected.diagnostic->message};
                    return false;
                }
                if (!selected.instance || selected.source_preparation != asset::MaterialSourcePreparation::ready) {
                    operation_failure = diagnostics::Failure{"required_input_missing",
                        qcodex::localization::message("message.source.selected_preview_source_is_not_prepared")};
                    return false;
                }
                if (authored.algorithm != selected.instance->algorithm ||
                    authored.program != selected.instance->program) {
                    operation_failure = diagnostics::Failure{"material_config_invalid",
                        qcodex::localization::message("message.source.preview_changed_the_selected_mother_program")};
                    return false;
                }
                qcodex::material::ProgramInputSelection mapping_input_value;
                if (!this->programs->select_provider_inputs(
                        authored, mapping_input_value, operation_failure, "ff24.material-fields")) {
                    return false;
                }
                auto mapping = std::move(mapping_input_value);
                if (!mapping.inputs ||
                    mapping.inputs->identity.format != source::FormatIdentity{"native", "ff24.material-fields", "1"} ||
                    mapping.inputs->identity.adapter_revision != "material-inputs-1" ||
                    mapping.inputs->format != "ff24.material-inputs" || mapping.inputs->version != 1) {
                    operation_failure = diagnostics::Failure{"material_config_invalid",
                        qcodex::localization::message(
                            "message.source.selected_program_has_no_matching_packed_material_input_projection")};
                    return false;
                }
                ProgramProjection projection;
                constexpr glz::opts projection_options{
                    .format = glz::CBOR, .error_on_unknown_keys = false, .error_on_missing_keys = true};
                const auto projection_error = glz::read<projection_options>(projection, mapping.inputs->bytes);
                if (projection_error || projection_error.count != mapping.inputs->bytes.size()) {
                    operation_failure = {"material_config_invalid", "Invalid material program projection"};
                    return false;
                }
                const auto &program = projection.projection;
                if (program != authored.program) {
                    operation_failure = diagnostics::Failure{
                        "material_config_invalid", "Material program projection differs from selected program"};
                    return false;
                }
                // IW FF24's default prepare_instance retains authored values; native
                // primary colors still come from the selected source configuration.
                asset::MaterialPreview result{index, authored, {}};
                const auto &payload = source.payload;
                if (payload.provider_id != "native" || payload.format != "ff24.material-fields" ||
                    payload.version != 1) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.source.iw_ff24_preview_material_snapshot_is_invalid")};
                    return false;
                }
                native::MaterialSnapshot fields;
                if (!native::read_material_snapshot(payload, fields, operation_failure)) {
                    return false;
                }
                native::MaterialAdmission admission;
                if (!native::material_program_admission(fields, true, admission, operation_failure)) {
                    return false;
                }
                if (admission.state != "candidate" || admission.algorithm != authored.algorithm ||
                    admission.program != authored.program) {
                    operation_failure = {"material_config_invalid",
                        "Reprepared FF24 source no longer selects the authored material program"};
                    return false;
                }
                for (const auto &slot : appearance.model_slots) {
                    if (slot.material == index) {
                        for (std::uint32_t mesh_index = 0; mesh_index < meshes.size(); ++mesh_index) {
                            const auto &mesh = meshes[mesh_index];
                            if (mesh.material_slot != slot.slot) {
                                continue;
                            }
                            if ((stop).stop_requested()) {
                                operation_failure = diagnostics::cancellation_failure();
                                return false;
                            }

                            asset::MaterialVertexPreparation vertex;
                            vertex.mesh_index = mesh_index;
                            vertex.algorithm = authored.algorithm;
                            vertex.program = authored.program;
                            vertex.rule_id = authored.matched ? authored.matched->rule_id : "";
                            vertex.selected = true;
                            material::VertexMaterialInputs inputs_value;
                            diagnostics::Failure inputs_failure;
                            bool inputs = native::material_vertices(admission,
                                mesh,
                                inputs_value,
                                inputs_failure,
                                fields.world_reference ? &*fields.world_reference : nullptr);
                            if (inputs && authored.program == "world_d591_reference") {
                                asset::MaterialInstancePreparations instances;
                                inputs = native::worldd591_material_instances(
                                    fields, mesh, scene, mesh_index, instances, inputs_failure);
                                if (inputs) {
                                    vertex.instance_channels = 2;
                                    vertex.instances = std::make_shared<const asset::MaterialInstancePreparations>(
                                        std::move(instances));
                                }
                            }
                            if (inputs) {
                                vertex.inputs = material::retain_vertex_inputs(std::move(inputs_value));
                            } else {
                                const auto &issue = inputs_failure;
                                if (issue.kind == diagnostics::FailureKind::cancelled ||
                                    issue.code == "source_changed") {
                                    operation_failure = issue;
                                    return false;
                                }
                                vertex.diagnostic = asset::DataDiagnostic{issue.code, issue.message};
                            }
                            result.vertices.push_back(std::move(vertex));
                        }
                    }
                }
                operation_output = std::move(result);
                return true;
            }

        private:
            std::shared_ptr<cache::ICache> cpu_cache;
            native::CdnStore cdn;
            std::shared_ptr<const names::IDictionary> dictionary;
            std::shared_ptr<const material::IProgramInputsResolver> programs;
        };
    } // namespace
    std::unique_ptr<asset::ISourceAdapter> create_source_adapter(std::filesystem::path cache,
        std::shared_ptr<cache::ICache> cpu_cache,
        std::shared_ptr<const names::IDictionary> dictionary,
        std::shared_ptr<const material::IProgramInputsResolver> programs) {
        return std::make_unique<SourceAdapter>(
            std::move(cache), std::move(cpu_cache), std::move(dictionary), std::move(programs));
    }
} // namespace qcodex::asset_readers::ff24
