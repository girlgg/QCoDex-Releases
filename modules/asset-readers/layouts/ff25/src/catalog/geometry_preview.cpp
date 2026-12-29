#include <qcodex/measurement/scope.hpp>
#include "geometry_preview.hpp"
#include "map_names.hpp"
#include "model_physics.hpp"
#include "occurrence.hpp"
#include "record.hpp"
#include "../native/models.hpp"
#include "../native/model_record.hpp"
#include "../native/material_layout.hpp"
#include "../native/world.hpp"
#include "../native/world_geometry.hpp"
#include "../native/world_source.hpp"
#include "../native/world_height.hpp"
#include "../native/name_labels.hpp"
#include "../native/cdn.hpp"
#include "../native/image_resource.hpp"
#include "../native/instance_pose.hpp"
#include "../native/read_progress.hpp"
#include "../native/fastfile/zone/tables.hpp"
#include "../name_exchange_rules.hpp"
#include <qcodex/asset_readers/iw_fastfile/baked_lighting.hpp>
#include <qcodex/asset_readers/iw_fastfile/probe_field.hpp>
#include <qcodex/asset_readers/iw_fastfile/vision.hpp>
#include <qcodex/asset_readers/model/encoding.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/image/pixels.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <format>
#include <limits>
#include <map>
#include <set>
#include <tuple>

namespace qcodex::asset_readers::ff25::catalog_detail {
    namespace ff = native::fastfile;
    void describe_geometry_origin(
        asset::GeometryOrigin &result, const source::SourceContext &installation, const ff::LoadedZone &zone) {
        const auto revision = zone.session->wire_body().source_changelist;
        if (revision) {
            result.effective_changelist = revision;
        }
        const auto parent = io::path_key(zone.source.path.parent_path());
        const auto root = io::path_key(installation.asset_root);
        if (parent.is_absolute() && (parent == root || parent.parent_path() == root)) {
            for (const auto *folder : {L"cod25", L"cod26", L"sp26"}) {
                if (io::filename_equals(parent.filename(), folder)) {
                    result.installation_candidate = std::filesystem::path(folder).string();
                    break;
                }
            }
        }
    }

    namespace {
        class WorldCompanionLease final : public asset::ISourceLease {
        public:
            WorldCompanionLease(std::shared_ptr<const asset::ISourceLease> world,
                std::vector<std::shared_ptr<const asset::ISourceLease>> companions)
                : world(std::move(world)), companions(std::move(companions)) {}
            bool verify(diagnostics::Failure &failure) const override {
                return world->verify(failure) && std::ranges::all_of(companions, [&](const auto &lease) {
                    return lease->verify(failure);
                });
            }

        private:
            std::shared_ptr<const asset::ISourceLease> world;
            std::vector<std::shared_ptr<const asset::ISourceLease>> companions;
        };

        /** @brief 从冻结目录发生项读取原记录，并复核其来源与类型键。 */
        bool open_map_environment_record(ff::PackageRequest &request,
            const asset::AssetRef &ref,
            std::uint64_t key,
            std::uint32_t type,
            std::shared_ptr<const ff::PackageGraph> &output,
            ff::zone::View &body,
            diagnostics::Failure &failure) {
            QCODEX_MEASURE_SCOPE(Ff25::OpenMapEnvironmentRecord);
            QCODEX_MEASURE_QUEUE(Ff25::MapEnvironmentRecordType, type);
            Occurrence occurrence_value;
            if (!occurrence(ref, occurrence_value, failure)) {
                return false;
            }
            std::shared_ptr<const ff::PackageGraph> graph;
            const ff::zone::Scope scope{.mode = ff::zone::Scope::Mode::available,
                .type_hash = type,
                .ordinal = static_cast<std::size_t>(occurrence_value.ordinal),
                .isolate_failures = true,
                .observe_fields = true};
            const bool opened = type == 0xb35135fa
                ? request.open_image_records(ref, scope.ordinal, occurrence_value.region, graph, failure)
                : request.open(ref.source_path, scope, true, graph, failure, {}, occurrence_value.region);
            if (!opened) {
                return false;
            }
            const auto &source = graph->zones().front();
            if (source.source.input_sha256 != ref.source_revision) {
                failure = {"source_changed", "FF25 companion input changed after the catalog was frozen"};
                return false;
            }
            const ff::zone::Record *record;
            if (!source.session->record(scope.ordinal, record, failure)) {
                return false;
            }
            if (record->type_hash != type) {
                failure = {"source_changed", "FF25 companion type differs from its frozen reference"};
                return false;
            }
            if (record->diagnostic) {
                // 在已核验的物理修订与发生项上，孤立读取失败会清除未发布的头和名称。
                failure = {record->diagnostic->code, record->diagnostic->message};
                return false;
            }
            if (record->name_key != key || !record->header) {
                failure = {"source_changed", "FF25 companion header differs from its frozen reference"};
                return false;
            }
            body = *record->header;
            output = std::move(graph);
            return true;
        }
        /** @brief 在冻结 World 的主文件内，独立读取同键、指定类型的伴随资产。 */
        bool open_world_companion(ff::PackageRequest &request,
            const catalog::IReferences &references,
            const asset::AssetRef &world,
            std::uint64_t key,
            std::uint32_t type,
            std::shared_ptr<const ff::PackageGraph> &output,
            ff::zone::View &body,
            asset::AssetRef &companion,
            diagnostics::Failure &failure) {
            catalog::CatalogQuery query;
            query.type_ids = {std::format("native:25:{:08x}", type)};
            query.source_id = world.source_id;
            query.name_key = catalog::NameKeyFilter{"asset", std::format("{:016x}", key & ff::zone::name_mask), 63};
            query.limit = 2;
            catalog::CatalogPage page;
            if (!references.query(page, failure, query)) {
                return false;
            }
            if (page.entries.empty()) {
                return true;
            }
            if (page.entries.size() != 1 || page.next_cursor) {
                failure = {"unsupported_layout", "FF25 World companion is ambiguous in the frozen source"};
                return false;
            }
            const auto &ref = page.entries.front().ref;
            if (ref.source_generation != world.source_generation || ref.source_revision != world.source_revision ||
                io::path_key(ref.source_path) != io::path_key(world.source_path)) {
                failure = {"source_changed", "FF25 companion source differs from the frozen World"};
                return false;
            }
            if (!open_map_environment_record(request, ref, key, type, output, body, failure)) {
                return false;
            }
            companion = ref;
            return true;
        }
        /// @brief 标记地表图层与实际放置的投影贴花所选用的原图像槽。定义表及索引已由来源读取器核验。
        std::vector<bool> used_terrain_images(
            const asset::SceneTerrainTextureBindings &terrain, std::size_t image_count, std::stop_token stop) {
            std::vector<bool> used_definitions(terrain.projected_decals.size());
            if (terrain.projected_decal_regions) {
                for (const auto &region : *terrain.projected_decal_regions) {
                    for (const auto &group : region.groups) {
                        for (const auto &placement : group.placements) {
                            if (stop.stop_requested()) {
                                return {};
                            }
                            used_definitions[placement.definition] = true;
                        }
                    }
                }
            }
            std::vector<bool> used_images(image_count);
            for (const auto &layer : terrain.layers) {
                for (const auto &slot : layer) {
                    if (slot) {
                        used_images[*slot] = true;
                    }
                }
            }
            for (std::size_t i = 0; i < used_definitions.size(); ++i) {
                if (!used_definitions[i]) {
                    continue;
                }
                for (const auto &slot : terrain.projected_decals[i]) {
                    if (slot) {
                        used_images[*slot] = true;
                    }
                }
            }
            return used_images;
        }

        /// @brief 分布图独立使用原生 mip 0，不跟随地形绘制、视点或地图纹理预算。
        bool prepare_world_colors(const ff::PackageGraph &graph,
            ff::zone::View root,
            const catalog::IReferences &references,
            const native::StreamReader &extract,
            native::MaterialReader &reader,
            std::optional<asset::AssetRef> &source,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            native::WorldColorDistribution distribution;
            if (!native::read_world_color_distribution(graph, root, distribution, failure)) {
                return false;
            }
            std::optional<asset::MaterialImage> grid;
            if (distribution.image) {
                native::ImageInput input;
                asset::ImageReadOptions options;
                options.mip = 0;
                auto &image = grid.emplace();
                if (!typed_record_ref(
                        graph, *distribution.image, ff::zone::image_kind, 0xb35135fa, references, source, failure) ||
                    !native::image_input(graph, *distribution.image, input, failure, stop) ||
                    !native::read_image(input, options, extract, image.description, failure, stop)) {
                    return false;
                }
                const auto &data = image.description;
                if (!source || data.diagnostic || data.dimension != asset::ImageDimension::d2 ||
                    data.array_layers != 1 || data.width != distribution.dimension ||
                    data.height != distribution.dimension || data.selected_mip != 0 || data.native_payload().empty()) {
                    failure = {"invalid_image", "Expected a frozen square color distribution at mip zero"};
                    return false;
                }
                image.source_asset_id = source->asset_id;
            }
            reader.set_world_colors(distribution.value, distribution.mapping, std::move(grid));
            return true;
        }

        /// @brief 将地形图层与实际放置的投影贴花所用纹理冻结到场景。
        bool prepare_world_terrain_texture_bindings(const ff::PackageGraph &graph,
            ff::zone::View root,
            const asset::AssetRef &source,
            const catalog::IReferences &references,
            const asset::SceneReadOptions &options,
            const native::StreamReader &extract,
            asset::SceneTerrainTextureBindings &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            native::WorldTerrainTextureBindings native_bindings;
            if (!native::read_world_terrain_texture_bindings(graph, root, native_bindings, failure, stop)) {
                return false;
            }
            asset::SceneTerrainTextureBindings scene;
            scene.source = source;
            scene.enabled = native_bindings.enabled;
            scene.layers = std::move(native_bindings.layers);
            scene.procedural_decals = std::move(native_bindings.procedural_decals);
            scene.projected_decals = std::move(native_bindings.projected_decals);
            if (scene.enabled && !native::read_world_terrain_decal_regions(
                    graph, root, scene.projected_decals.size(), scene.projected_decal_regions.emplace(), failure, stop)) {
                return false;
            }
            scene.images.resize(native_bindings.referenced_images.size());
            std::vector<bool> used_images;
            if (options.images && scene.enabled) {
                used_images = used_terrain_images(scene, scene.images.size(), stop);
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (std::ranges::any_of(used_images, std::identity{})) {
                    scene.surface_textures.resize(scene.images.size());
                }
            }
            asset::ImageReadOptions image_options;
            image_options.native_max_edge = options.image_options.native_max_edge;
            if (options.select_model_lods && !scene.surface_textures.empty()) {
                // FF 地表数组按同格式的最大边长平铺。最坏 BC7 每像素一字节，按使用槽预留一次上传总量。
                // 不改变 AVT 页、VHM 高度、分布图或普通模型的目标 mip。
                const auto slots = static_cast<std::uint64_t>(std::ranges::count(used_images, true));
                const auto &policy = graph.memory_budget()->policy();
                const auto limit = policy.gpu ? (std::min)(policy.gpu, policy.in_flight) : policy.in_flight;
                std::uint32_t edge = 16384;
                while (edge > 4 && slots * edge * edge > limit) {
                    edge /= 2;
                }
                image_options.native_max_edge = (std::min)(image_options.native_max_edge.value_or(edge), edge);
                QCODEX_MEASURE_COUNT(Ff25::TerrainArrayTextureSlots, slots);
                QCODEX_MEASURE_COUNT(Ff25::TerrainArrayMaximumEdge, *image_options.native_max_edge);
            }
            std::map<std::string, std::shared_ptr<const asset::ImageData>> loaded;
            for (std::size_t i = 0; i < native_bindings.referenced_images.size(); ++i) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (!native_bindings.referenced_images[i]) {
                    continue;
                }
                std::optional<ff::zone::View> image;
                if (!graph.asset_field(*native_bindings.image_table, i * 8, ff::zone::image_kind, image, failure)) {
                    return false;
                }
                if (image && !typed_record_ref(graph,
                        *image,
                        ff::zone::image_kind,
                        0xb35135fa,
                        references,
                        scene.images[i],
                        failure)) {
                    return false;
                }
                if (scene.surface_textures.empty() || !used_images[i] || !scene.images[i]) {
                    continue;
                }
                const auto &ref = *scene.images[i];
                const auto cached = loaded.find(ref.asset_id);
                if (cached != loaded.end()) {
                    scene.surface_textures[i] = cached->second;
                    continue;
                }
                native::ImageInput input;
                auto texture = std::make_shared<asset::ImageData>();
                diagnostics::Failure texture_failure;
                if (!native::image_input(graph, *image, input, texture_failure, stop) ||
                    !native::read_image(input, image_options, extract, *texture, texture_failure, stop)) {
                    if (!asset::isolatable_content_error(texture_failure.code) &&
                        texture_failure.code != "unsupported_image_format" && texture_failure.code != "invalid_stream") {
                        failure = std::move(texture_failure);
                        return false;
                    }
                    texture->diagnostic = asset::DataDiagnostic{texture_failure.code, texture_failure.message};
                } else if (!texture->diagnostic &&
                    (texture->dimension != asset::ImageDimension::d2 || texture->array_layers != 1 ||
                        !texture->selected_mip || texture->native_payload().empty())) {
                    texture->diagnostic = asset::DataDiagnostic{
                        "invalid_image", "FF25 terrain surface requires a native two-dimensional texture mip"};
                }
                scene.surface_textures[i] = texture;
                loaded.emplace(ref.asset_id, std::move(texture));
            }
            if (!scene.valid()) {
                failure = {"dependency_unresolved", "FF25 terrain composition image has no frozen occurrence"};
                return false;
            }
            output = std::move(scene);
            return true;
        }
        /** @brief 在地图安装分区内打开指定原键；可以进一步限定原文件名。 */
        bool open_region_environment_record(ff::PackageRequest &request,
            const catalog::IReferences &references,
            const asset::AssetRef &world,
            std::uint64_t key,
            std::uint32_t type,
            std::wstring_view filename,
            std::shared_ptr<const ff::PackageGraph> &output,
            ff::zone::View &body,
            asset::AssetRef &source,
            diagnostics::Failure &failure) {
            catalog::CatalogQuery query;
            query.type_ids = {std::format("native:25:{:08x}", type)};
            query.name_key = catalog::NameKeyFilter{"asset", std::format("{:016x}", key & ff::zone::name_mask), 63};
            query.limit = 16;
            catalog::CatalogPage page;
            if (!references.query(page, failure, query)) {
                return false;
            }
            const auto region = io::path_key(world.source_path.parent_path());
            const auto match = [&](const catalog::CatalogEntry &row) {
                return io::path_key(row.ref.source_path.parent_path()) == region &&
                    (filename.empty() || io::filename_equals(row.ref.source_path.filename(), filename));
            };
            const auto record = std::ranges::find_if(page.entries, match);
            if (page.next_cursor || std::ranges::count_if(page.entries, match) > 1) {
                failure = {"ambiguous_dependency", "FF25 map environment source is ambiguous in this region"};
                return false;
            }
            if (record == page.entries.end()) {
                return true;
            }
            if (!open_map_environment_record(request, record->ref, key, type, output, body, failure)) {
                return false;
            }
            source = record->ref;
            return true;
        }

        /** @brief 在地图安装分区内打开实际 code_post_gfx 的指定原记录。 */
        bool open_map_codepost_record(ff::PackageRequest &request,
            const catalog::IReferences &references,
            const asset::AssetRef &world,
            std::uint64_t key,
            std::uint32_t type,
            std::shared_ptr<const ff::PackageGraph> &output,
            ff::zone::View &body,
            asset::AssetRef &source,
            diagnostics::Failure &failure) {
            if (!open_region_environment_record(
                    request, references, world, key, type, L"code_post_gfx.ff", output, body, source, failure)) {
                return false;
            }
            if (!output) {
                failure = {"missing_dependency", "FF25 map has no original code_post_gfx record in this region"};
                return false;
            }
            return true;
        }

        /** @brief 以同分区的原 code_post_gfx 图像记录解析冻结来源。 */
        bool open_map_codepost_image(ff::PackageRequest &request,
            const catalog::IReferences &references,
            const asset::AssetRef &world,
            std::uint64_t key,
            std::shared_ptr<const ff::PackageGraph> &output,
            ff::zone::View &body,
            asset::AssetRef &source,
            diagnostics::Failure &failure) {
            return open_map_codepost_record(request, references, world, key, 0xb35135fa, output, body, source, failure);
        }

        /** @brief 本次雾读取的三个源观察。图的可验证文件来源在发布前并入场景 lease。 */
        struct WorldAtmosphericFog {
            asset::SceneAtmosphericFog value;
            std::shared_ptr<const ff::PackageGraph> vision, spline, fallback_image;
            std::optional<ff::zone::View> curve;
            std::string_view vision_text;
        };

        /** @brief 在调用方保留原生图期间借用经校验的 visionset 正文。 */
        bool read_map_vision_text(const ff::PackageGraph &graph,
            ff::zone::View header,
            std::string_view &output,
            diagnostics::Failure &failure) {
            const auto *profile = graph.model_layouts(header, failure);
            if (!profile) {
                return false;
            }
            const auto *layout = profile->features.root_for_extent(305, header.size);
            if (!layout) {
                failure = {"unsupported_layout", "FF25 visionset differs from the verified native text record"};
                return false;
            }
            const auto &bytes = *layout->child("bytes");
            ff::ByteSpan fields;
            std::uint32_t size;
            std::optional<ff::zone::View> payload;
            if (!graph.bytes(header, fields, failure) || !ff::u32(fields, layout->wire.at("length"), size, failure) ||
                !graph.resolve(header, bytes.offset, payload, failure)) {
                return false;
            }
            // MP 0x78423c3 与 SP 0x77200c7 的原始 visionset 读入区为 0x19000 B。
            if (size >= layout->constants.at("maximum_scene_text_bytes") || !payload ||
                payload->size != std::size_t(size) + bytes.count_bias) {
                failure = {"unsupported_layout", "FF25 visionset differs from the verified native text record"};
                return false;
            }
            ff::ByteSpan text;
            if (!graph.bytes(*payload, text, failure)) {
                return false;
            }
            if (text.back() != 0 || std::ranges::find(text.first(size), 0) != text.first(size).end()) {
                failure = {"invalid_content", "FF25 visionset text contains an unexpected terminator"};
                return false;
            }
            output = {reinterpret_cast<const char *>(text.data()), size};
            return true;
        }

        /** @brief 绑定和验证选中的原雾曲线或该格式的原全零曲线。 */
        bool prepare_world_atmospheric_fog(ff::PackageRequest &request,
            const catalog::IReferences &references,
            const asset::AssetRef &world,
            const native::StreamReader &extract,
            WorldAtmosphericFog &choice,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            constexpr std::uint32_t image_type = 0xb35135fa;
            auto &fog = choice.value;
            auto image_graph = choice.spline;
            ff::zone::View image;
            if (choice.curve) {
                std::optional<asset::AssetRef> owned_image;
                image = *choice.curve;
                if (!typed_record_ref(*image_graph, image, 14, image_type, references, owned_image, failure)) {
                    return false;
                }
                fog.image_ref = std::move(*owned_image);
            } else {
                // MP 0x83d0564 / SP 0x824eaa4 将相同 typed14 资产发布为 null 曲线回退。
                constexpr std::uint64_t zero_curve = 0x1819509e5331ee98;
                if (!open_map_codepost_image(
                        request, references, world, zero_curve, choice.fallback_image, image, fog.image_ref, failure)) {
                    return false;
                }
                image_graph = choice.fallback_image;
            }
            asset::ImageReadOptions options;
            options.mip = 0;
            options.native_mips = false;
            native::ImageInput input;
            if (!native::image_input(*image_graph, image, input, failure, stop) ||
                !native::read_image(input, options, extract, fog.curve, failure, stop)) {
                return false;
            }
            if (fog.curve.diagnostic) {
                failure = {fog.curve.diagnostic->code, fog.curve.diagnostic->message};
                return false;
            }
            fog.rayleigh_phase_scale = 0x1.fe05b4p-5f;
            const auto length = std::hypot(fog.direction[0], fog.direction[1], fog.direction[2]);
            if (std::isfinite(length) && length > 0) {
                for (auto &component : fog.direction) {
                    component /= length;
                }
            }
            if (!fog.valid()) {
                failure = {
                    "unsupported_layout", "FF25 atmospheric fog has an unsupported static curve or scattering values"};
                return false;
            }
            return true;
        }

        /** @brief 读取默认雾和同包中有明确原 Vision/Fogspline 绑定的其他状态。 */
        bool read_world_atmospheric_fog(ff::PackageRequest &request,
            const catalog::IReferences &references,
            const asset::AssetRef &world,
            std::uint64_t map_key,
            const native::StreamReader &extract,
            std::optional<WorldAtmosphericFog> &output,
            std::vector<WorldAtmosphericFog> &alternatives,
            std::vector<asset::DataDiagnostic> &issues,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            constexpr std::uint32_t vision_type = 0x7306447f, spline_type = 0x455a28be;
            std::optional<std::string> map_name;
            if (!verified_map_name(world.source_path, map_key, map_name, failure)) {
                return false;
            }
            if (!map_name) {
                return true;
            }
            const auto default_key = name_exchange::asset_hash(std::format("vision/{}.vision", *map_name));
            const auto open_vision =
                [&](std::uint64_t key, WorldAtmosphericFog &candidate, bool &selected, diagnostics::Failure &detail) {
                ff::zone::View header;
                return open_world_companion(request,
                           references,
                           world,
                           key,
                           vision_type,
                           candidate.vision,
                           header,
                           candidate.value.configuration,
                           detail) &&
                    (!candidate.vision ||
                        (read_map_vision_text(*candidate.vision, header, candidate.vision_text, detail) &&
                            iw_fastfile::read_vision_atmospheric_parameters(
                                candidate.vision_text, selected, candidate.value, detail, stop)));
            };
            const auto open_spline =
                [&](std::uint64_t key, WorldAtmosphericFog &candidate, diagnostics::Failure &detail) {
                ff::zone::View header;
                if (!open_world_companion(request,
                        references,
                        world,
                        key,
                        spline_type,
                        candidate.spline,
                        header,
                        candidate.value.source,
                        detail)) {
                    return false;
                }
                if (!candidate.spline) {
                    detail = {
                        "missing_dependency", "FF25 visionset requests a fogspline without a frozen map occurrence"};
                    return false;
                }
                ff::ByteSpan bytes;
                auto &fog = candidate.value;
                const auto &layout = *candidate.spline->model_layouts().features.roots.at(45).fallback;
                const auto &image_slot = *layout.child("image");
                if (!candidate.spline->bytes(header, bytes, detail)) {
                    return false;
                }
                if (bytes.size() != layout.wire.size) {
                    detail = {"unsupported_layout", "FF25 fogspline differs from its verified source layout"};
                    return false;
                }
                fog.start_distance = ff::zone::decode<float>(bytes.subspan(layout.wire.at("start_distance"), 4));
                fog.half_distance =
                    ff::zone::decode<float>(bytes.subspan(layout.wire.at("weighted_divisor_parameter"), 4));
                fog.range = ff::zone::decode<float>(bytes.subspan(layout.wire.at("range"), 4));
                return candidate.spline->asset_field(
                    header, image_slot.offset, image_slot.kind, candidate.curve, detail);
            };
            const auto report_state_problem = [&](std::string_view identity, diagnostics::Failure &detail) {
                if (!asset::isolatable_content_error(detail.code) && !detail.code.starts_with("dependency_index_") &&
                    detail.code != "unsupported_image_format") {
                    failure = std::move(detail);
                    return false;
                }
                issues.push_back(
                    {detail.code, localization::Text(std::format("FF25 fog state {}: ", identity)) + detail.message});
                return true;
            };

            std::vector<WorldAtmosphericFog> choices;
            WorldAtmosphericFog choice;
            std::optional<std::size_t> reference;
            bool selected = false;
            diagnostics::Failure default_detail;
            const bool default_read = open_vision(default_key, choice, selected, default_detail);
            const auto default_identity = std::format("{:016x}", default_key & ff::zone::name_mask);
            if (!default_read && !report_state_problem(default_identity, default_detail)) {
                return false;
            }
            const bool has_default = !default_read || bool(choice.vision);
            if (default_read && selected) {
                if (open_spline(default_key, choice, default_detail)) {
                    reference = 0;
                    choices.push_back(std::move(choice));
                } else if (!report_state_problem(default_identity, default_detail)) {
                    return false;
                }
            }
            {
                // 先释放目录页，再读取可能涉及其他资源图的曲线图像。
                catalog::CatalogQuery query;
                query.type_ids = {"native:25:455a28be"};
                query.source_id = world.source_id;
                query.limit = 500;
                catalog::CatalogPage page;
                if (!references.query(page, failure, query)) {
                    return false;
                }
                if (page.next_cursor) {
                    failure = {"unsupported_layout", "FF25 map static fog selection exceeds the catalog page"};
                    return false;
                }
                std::size_t with_curve = 0, without_curve = 0;
                bool incomplete = false;
                for (const auto &row : page.entries) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (!row.normalized_name_key || row.normalized_name_key->domain != "asset" ||
                        row.normalized_name_key->bit_width != 63) {
                        failure = {"invalid_content", "FF25 fogspline has no original catalog key"};
                        return false;
                    }
                    const auto &name = row.normalized_name_key->key;
                    std::uint64_t key;
                    const auto [end, error] = std::from_chars(name.data(), name.data() + name.size(), key, 16);
                    if (error != std::errc{} || end != name.data() + name.size()) {
                        failure = {"invalid_content", "FF25 fogspline has an invalid original catalog key"};
                        return false;
                    }
                    if (has_default && key == default_key) {
                        continue;
                    }
                    WorldAtmosphericFog candidate;
                    bool enabled = false;
                    diagnostics::Failure detail;
                    if (!open_vision(key, candidate, enabled, detail) ||
                        (enabled && !open_spline(key, candidate, detail))) {
                        if (!report_state_problem(name, detail)) {
                            return false;
                        }
                        incomplete = true;
                        continue;
                    }
                    if (!enabled) {
                        continue;
                    }
                    if (candidate.curve) {
                        ++with_curve;
                    } else {
                        ++without_curve;
                    }
                    if (!has_default && (candidate.curve || !with_curve)) {
                        reference = choices.size();
                    }
                    choices.push_back(std::move(candidate));
                }
                if (!has_default && (incomplete || with_curve > 1 || (!with_curve && without_curve > 1))) {
                    issues.push_back({"map_fog_default_unresolved",
                        localization::Text(
                            "FF25 atmospheric fog requires an explicit state because its map default is unresolved")});
                    reference.reset();
                }
            }
            for (std::size_t index = 0; index < choices.size(); ++index) {
                auto &candidate = choices[index];
                diagnostics::Failure detail;
                if (!prepare_world_atmospheric_fog(request, references, world, extract, candidate, detail, stop)) {
                    if (!report_state_problem(candidate.value.configuration.asset_id, detail)) {
                        return false;
                    }
                    continue;
                }
                if (reference == index) {
                    output = std::move(candidate);
                } else {
                    alternatives.push_back(std::move(candidate));
                }
            }
            return true;
        }

        /** @brief 打开经原地图键核验的同包基础 Vision，正文借用返回的原生图。 */
        bool read_named_world_vision(ff::PackageRequest &request,
            const catalog::IReferences &references,
            const asset::AssetRef &world,
            std::uint64_t map_key,
            std::shared_ptr<const ff::PackageGraph> &graph,
            asset::AssetRef &configuration,
            std::string_view &text,
            diagnostics::Failure &failure) {
            std::optional<std::string> map_name;
            if (!verified_map_name(world.source_path, map_key, map_name, failure)) {
                return false;
            }
            if (!map_name) {
                return true;
            }
            const auto key = name_exchange::asset_hash(std::format("vision/{}.vision", *map_name));
            ff::zone::View header;
            if (!open_world_companion(
                    request, references, world, key, 0x7306447f, graph, header, configuration, failure)) {
                return false;
            }
            return !graph || read_map_vision_text(*graph, header, text, failure);
        }

        /** @brief 查询普通地图 Vision，缺少地图发生项时读取本分区的原默认 Vision。 */
        bool read_world_ordinary_vision(ff::PackageRequest &request,
            const catalog::IReferences &references,
            const asset::AssetRef &world,
            std::uint64_t map_key,
            std::shared_ptr<const ff::PackageGraph> &graph,
            asset::AssetRef &configuration,
            std::string_view &text,
            diagnostics::Failure &failure) {
            std::optional<std::string> map_name;
            if (!verified_map_name(world.source_path, map_key, map_name, failure)) {
                return false;
            }
            if (!map_name) {
                return true;
            }
            constexpr std::uint32_t vision_type = 0x7306447f;
            const auto key = name_exchange::asset_hash(std::format("vision/{}.vision", *map_name));
            ff::zone::View header;
            if (!open_world_companion(
                    request, references, world, key, vision_type, graph, header, configuration, failure) ||
                (!graph &&
                    !open_region_environment_record(
                        request, references, world, key, vision_type, {}, graph, header, configuration, failure))) {
                return false;
            }
            // MP 07835548–7c / SP 07713578–ac 在地图路径无原 visionset 时选择 default。
            // 两侧的默认记录均由所在安装分区的 code_post_gfx 提供。
            constexpr std::uint64_t default_vision = 0x627321e77b75cdc2;
            return (graph ||
                       open_map_codepost_record(request,
                           references,
                           world,
                           default_vision,
                           vision_type,
                           graph,
                           header,
                           configuration,
                           failure)) &&
                read_map_vision_text(*graph, header, text, failure);
        }

        /** @brief 从已选 vision 读取原生 32³ PQ 调色及其资源图。 */
        bool read_world_color_grade(ff::PackageRequest &request,
            const ff::PackageGraph &world_graph,
            const catalog::IReferences &references,
            const asset::AssetRef &world,
            std::uint64_t map_key,
            const std::optional<WorldAtmosphericFog> &fog,
            const native::StreamReader &extract,
            std::shared_ptr<const ff::PackageGraph> &graph,
            std::optional<asset::SceneColorGrade> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            asset::SceneColorGrade grade;
            std::string_view text;
            if (fog) {
                graph = fog->vision;
                grade.configuration = fog->value.configuration;
                text = fog->vision_text;
            } else {
                if (!read_named_world_vision(
                        request, references, world, map_key, graph, grade.configuration, text, failure)) {
                    return false;
                }
                if (!graph) {
                    return true;
                }
            }
            std::string name;
            if (!iw_fastfile::read_vision_color_grade_name(text, name, failure, stop)) {
                return false;
            }
            if (name.empty()) {
                return true;
            }
            std::optional<ff::zone::View> record, image;
            // vision 只提供名称。地图注册范围包含同包中晚于 vision 登记的 LUT。
            if (!world_graph.assets_by_name(44, name_exchange::asset_hash(name), record, failure)) {
                return false;
            }
            if (!record) {
                failure = {"missing_dependency", "FF25 visionset gradingclut has no verified occurrence"};
                return false;
            }
            ff::ByteSpan fields;
            const auto *profile = world_graph.model_layouts(*record, failure);
            if (!profile) {
                return false;
            }
            const auto *layout = profile->features.root_for_extent(44, record->size);
            if (!layout) {
                failure = {"unsupported_layout", "FF25 gradingclut does not declare the 32-cube PQ reference"};
                return false;
            }
            const auto &packing = layout->constants;
            const auto &image_slot = *layout->child("image");
            std::uint32_t width;
            if (!world_graph.bytes(*record, fields, failure) ||
                !ff::u32(fields, layout->wire.at("resolution"), width, failure)) {
                return false;
            }
            // 两侧 cs_universal_clut_generate 的格式 1 分支共用 PQ、1024 归一化及 32 体素中心。
            if (fields.size() != layout->wire.size ||
                fields[layout->wire.at("color_encoding")] != packing.at("pq_encoding") ||
                width != packing.at("pq_resolution")) {
                failure = {"unsupported_layout", "FF25 gradingclut does not declare the 32-cube PQ reference"};
                return false;
            }
            if (!world_graph.asset_field(*record, image_slot.offset, image_slot.kind, image, failure)) {
                return false;
            }
            if (!image) {
                failure = {"missing_dependency", "FF25 gradingclut has no bound original texture"};
                return false;
            }
            std::optional<asset::AssetRef> grade_ref, image_ref;
            if (!typed_record_ref(world_graph, *record, 44, 0xfa9bed81, references, grade_ref, failure) ||
                !typed_record_ref(world_graph, *image, image_slot.kind, 0xb35135fa, references, image_ref, failure)) {
                return false;
            }
            grade.source = std::move(*grade_ref);
            grade.image_ref = std::move(*image_ref);
            asset::ImageReadOptions options;
            options.mip = 0;
            options.native_mips = false;
            native::ImageInput input;
            auto &pixels = grade.image;
            if (!native::image_input(world_graph, *image, input, failure, stop) ||
                !native::read_image(input, options, extract, pixels, failure, stop)) {
                return false;
            }
            if (pixels.diagnostic) {
                failure = {pixels.diagnostic->code, pixels.diagnostic->message};
                return false;
            }
            if (pixels.dimension != asset::ImageDimension::d3 || pixels.dxgi_format != packing.at("pq_dxgi") ||
                pixels.srgb || pixels.width != width || pixels.height != width || pixels.depth != width ||
                pixels.array_layers != 1 ||
                pixels.native_payload().size() != std::size_t(width) * width * width * packing.at("pq_voxel_bytes")) {
                failure = {"unsupported_layout", "FF25 gradingclut image differs from the native 32-cube input"};
                return false;
            }
            output = std::move(grade);
            return true;
        }

        /** @brief 从同一 World 来源图绑定环境帧中的原半精度回退探针。 */
        bool read_world_fallback_probes(const ff::PackageGraph &graph,
            ff::zone::View header,
            const asset::AssetRef &world_source,
            const native::StreamReader &extract,
            std::optional<asset::SceneFallbackProbes> &output,
            std::vector<asset::DataDiagnostic> &input_diagnostics,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::optional<ff::zone::View> world, frame;
            if (!native::resolve_world_body(graph, header, world, failure)) {
                return false;
            }
            if (!world) {
                return true;
            }
            const auto *layout = native::world_body_layout(graph, *world, failure);
            if (!layout || !graph.resolve(*world, layout->child("environment")->offset, frame, failure)) {
                return false;
            }
            if (frame) {
                asset::SceneFallbackProbes probes;
                if (!native::read_world_fallback_probes(
                        graph, *world, *frame, world_source, extract, probes, input_diagnostics, failure, stop)) {
                    return false;
                }
                output = std::move(probes);
            }
            return true;
        }

        /** @brief 冻结 World 天空间接光的直属或状态流输入。 */
        struct WorldSkyBlendVision {
            asset::Vec2 parameters{0.0f, .001f};
            bool consistent_mask_parameters = true;
            std::vector<std::pair<asset::AssetRef, std::shared_ptr<const ff::PackageGraph>>> sources;
        };
        bool read_world_sky_blend_vision(ff::PackageRequest &request,
            const catalog::IReferences &references,
            const asset::AssetRef &world,
            WorldSkyBlendVision &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            // MP 07843401/0784342b、SP 07721100/0772112a。原 DVar 默认 -2，采用 Vision 原字段。
            constexpr std::array<std::uint64_t, 2> keys{0x734cfeb1694c5e82ull, 0xd99fbe53bcd84469ull};
            WorldSkyBlendVision result;
            catalog::CatalogQuery query;
            query.source_id = world.source_id;
            query.type_ids = {"native:25:7306447f"};
            query.limit = 500;
            catalog::CatalogPage page;
            if (!references.query(page, failure, query)) {
                return false;
            }
            if (page.next_cursor) {
                failure = {"unsupported_layout", "FF25 sky Vision candidates exceed the supported source scope"};
                return false;
            }
            for (const auto &entry : page.entries) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto &ref = entry.ref;
                if (ref.source_generation != world.source_generation || ref.source_revision != world.source_revision) {
                    failure = {"source_changed", "FF25 sky Vision inputs differ from the frozen World source"};
                    return false;
                }
                if (!entry.normalized_name_key || entry.normalized_name_key->domain != "asset" ||
                    entry.normalized_name_key->bit_width != 63) {
                    failure = {"invalid_content", "FF25 sky Vision candidate has no original asset key"};
                    return false;
                }
                const auto &name = entry.normalized_name_key->key;
                std::uint64_t key;
                const auto [end, error] = std::from_chars(name.data(), name.data() + name.size(), key, 16);
                if (error != std::errc{} || end != name.data() + name.size()) {
                    failure = {"invalid_content", "FF25 sky Vision candidate has an invalid original asset key"};
                    return false;
                }
                std::shared_ptr<const ff::PackageGraph> graph;
                ff::zone::View header;
                std::string_view text;
                if (!open_map_environment_record(request, ref, key, 0x7306447f, graph, header, failure) ||
                    !read_map_vision_text(*graph, header, text, failure)) {
                    return false;
                }
                std::array<float, 2> values{0.0f, .001f};
                std::array<bool, 2> seen{};
                for (const auto part : text | std::views::split('\n')) {
                    std::string_view line(part.begin(), part.end());
                    const auto start = line.find_first_not_of(" \t\r");
                    if (start == std::string_view::npos) {
                        continue;
                    }
                    line.remove_prefix(start);
                    const auto word = line.substr(0, line.find_first_of(" \t"));
                    const auto field_key = iw_fastfile::vision_field_key(word);
                    if (!field_key) {
                        continue;
                    }
                    const auto found = std::ranges::find(keys, *field_key);
                    if (found == keys.end()) {
                        continue;
                    }
                    const auto lane = static_cast<std::size_t>(found - keys.begin());
                    const auto quote = line.find('"', word.size());
                    const auto close = quote == line.npos ? line.npos : line.find('"', quote + 1);
                    float value{};
                    if (close == line.npos) {
                        failure = {"invalid_content", "FF25 sky Vision field has no quoted value"};
                        return false;
                    }
                    const auto [last, code] = std::from_chars(line.data() + quote + 1, line.data() + close, value);
                    const bool invalid_mask = value < (lane ? .001f : 0.0f) || value > 1.0f;
                    if (code != std::errc{} || last != line.data() + close || !std::isfinite(value) || invalid_mask ||
                        (seen[lane] && values[lane] != value)) {
                        failure = {
                            "unsupported_layout", "FF25 sky Vision field differs from its native numeric domain"};
                        return false;
                    }
                    seen[lane] = true;
                    values[lane] = value;
                }
                const asset::Vec2 parameters{values[0], values[1]};
                if (result.sources.empty()) {
                    result.parameters = parameters;
                }
                result.consistent_mask_parameters &= parameters == result.parameters;
                result.sources.emplace_back(ref, std::move(graph));
            }
            output = std::move(result);
            return true;
        }

        /** @brief 从已选择的碰撞图材质和可选序列冻结一套天空图集。 */
        bool read_sky_atlas(const ff::PackageGraph &graph,
            ff::zone::View collision,
            ff::zone::View material,
            std::optional<ff::zone::View> sky,
            const native::MaterialReader::SkyInputs &program,
            const std::optional<WorldSkyBlendVision> &blend_vision,
            const catalog::IReferences &references,
            const asset::ImageReadOptions &options,
            const native::StreamReader &extract,
            asset::SourceGeometryPreview &preview,
            asset::SceneSky &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using ff::zone::View;
            std::uint32_t count = 1;
            std::optional<View> colors, image = program.image;
            const native::FeatureField *color_table = nullptr;
            const native::FeatureField *motion_table = nullptr;
            const native::FeatureField *sample_table = nullptr;
            if (sky) {
                const ff::LoadedZone *owner;
                if (!graph.origin(*sky, owner, failure)) {
                    return false;
                }
                const auto *profile = graph.model_layouts(*sky, failure);
                if (!profile) {
                    return false;
                }
                const auto *layout =
                    profile->features.root_for_extent(161, sky->size, owner->session->configured_record_variant(*sky));
                if (!layout) {
                    failure = {"unsupported_layout", "FF25 sky sequence source layout is unavailable"};
                    return false;
                }
                color_table = layout->child("image_table_0");
                motion_table = layout->child("image_table_1");
                sample_table = layout->child("sample_records");
                const auto &color_image = *color_table->element->child("image");
                ff::ByteSpan timeline;
                if (!graph.bytes(*sky, timeline, failure) ||
                    !ff::u32(timeline, layout->wire.at("sample_count"), count, failure) ||
                    !graph.resolve(*sky, color_table->offset, colors, failure)) {
                    return false;
                }
                if (!count || !colors || colors->size / color_table->stride != count ||
                    colors->size % color_table->stride) {
                    failure = {"invalid_content", "FF25 sky sequence has no verified color image table"};
                    return false;
                }
                if (!graph.asset_field(*colors, color_image.offset, color_image.kind, image, failure)) {
                    return false;
                }
            }
            if (!image) {
                failure = {"missing_dependency", "FF25 sky has no bound color image"};
                return false;
            }
            asset::SceneSky result;
            std::optional<asset::AssetRef> collision_ref, material_ref, sky_ref, image_ref;
            if (!typed_record_ref(graph, collision, 28, 0x523e0214, references, collision_ref, failure) ||
                !typed_record_ref(graph, material, 10, 0xd2e4d060, references, material_ref, failure) ||
                (sky && !typed_record_ref(graph, *sky, 161, 0xf4a4eb62, references, sky_ref, failure)) ||
                !typed_record_ref(graph, *image, 14, 0xb35135fa, references, image_ref, failure)) {
                return false;
            }
            result.map_metadata = std::move(*collision_ref);
            result.material = std::move(*material_ref);
            if (sky_ref) {
                result.timeline = std::move(*sky_ref);
            }
            result.image_ref = std::move(*image_ref);
            result.radiance_scale = program.radiance;
            result.projection = program.projection;
            auto image_options = options;
            image_options.metadata_only = false;
            image_options.rgba = false;
            image_options.native_mips = false;
            image_options.mip.reset();
            const auto read_image = [&](View value,
                                        const asset::ImageReadOptions &selection,
                                        std::uint32_t format,
                                        asset::ImageData &output,
                                        diagnostics::Failure &image_failure) -> bool {
                native::ImageInput input;
                if (!native::image_input(graph, value, input, image_failure, stop) ||
                    !native::read_image(input, selection, extract, output, image_failure, stop)) {
                    return false;
                }
                if (output.diagnostic) {
                    image_failure = {output.diagnostic->code, output.diagnostic->message};
                    return false;
                }
                const bool packed = program.projection == asset::SceneSkyProjection::packed_hemispheres;
                const bool dimensions_match =
                    packed ? output.width % 2 == 0 && output.width / 2 == output.height : output.width == output.height;
                if (output.dxgi_format != format || output.dimension != asset::ImageDimension::d2 || output.srgb ||
                    !dimensions_match || output.native_payload().empty()) {
                    image_failure = {
                        "unsupported_layout", "FF25 sky shader input differs from the verified atlas layout"};
                    return false;
                }
                return true;
            };
            if (!read_image(*image, image_options, 95, result.image, failure)) {
                return false;
            }
            if (program.blend_mask) {
                if (!program.blend_color || !blend_vision || sky) {
                    failure = {"missing_dependency", "FF25 masked sky lacks its second color or Vision state"};
                    return false;
                }
                if (!blend_vision->consistent_mask_parameters) {
                    failure = {"unsupported_layout", "FF25 sky Vision sources require native state selection"};
                    return false;
                }
                asset::SceneSkyMaskBlend blend;
                std::optional<asset::AssetRef> color_ref, mask_ref;
                auto color_options = image_options;
                color_options.mip = result.image.selected_mip;
                native::ImageInput mask_input;
                if (!typed_record_ref(graph, *program.blend_color, 14, 0xb35135fa, references, color_ref, failure) ||
                    !typed_record_ref(graph, *program.blend_mask, 14, 0xb35135fa, references, mask_ref, failure) ||
                    !read_image(*program.blend_color, color_options, 95, blend.color, failure) ||
                    !native::image_input(graph, *program.blend_mask, mask_input, failure, stop) ||
                    !native::read_image(mask_input, image_options, extract, blend.mask, failure, stop)) {
                    return false;
                }
                if (!color_ref || !mask_ref || blend.mask.dimension != asset::ImageDimension::d2 ||
                    (blend.mask.dxgi_format != 28 && blend.mask.dxgi_format != 29) ||
                    blend.mask.native_payload().empty()) {
                    failure = {"unsupported_layout", "FF25 masked sky inputs differ from the verified image layout"};
                    return false;
                }
                blend.color_ref = std::move(*color_ref);
                blend.mask_ref = std::move(*mask_ref);
                blend.position_width = blend_vision->parameters;
                result.mask_blend = std::move(blend);
                if (!result.valid()) {
                    failure = {"invalid_content", "FF25 masked sky atlas has inconsistent original inputs"};
                    return false;
                }
            }
            if (program.distortion) {
                // 常规参考使用材质原辐亮度。MP 086f0181 与 SP 08569779 所用的 Vision +0x614
                // 进入独立整数消费者，覆盖辐亮度的原入口由 cb3[331].zw 单独控制。
                asset::SceneSkyDistortion distortion;
                std::optional<asset::AssetRef> vectors_ref, blend_ref;
                const auto &inputs = *program.distortion;
                if (!typed_record_ref(graph, inputs.vectors, 14, 0xb35135fa, references, vectors_ref, failure) ||
                    !typed_record_ref(graph, inputs.blend, 14, 0xb35135fa, references, blend_ref, failure) ||
                    !read_image(inputs.vectors, image_options, 84, distortion.vectors, failure) ||
                    !read_image(inputs.blend, image_options, 95, distortion.blend, failure)) {
                    return false;
                }
                distortion.vectors_ref = std::move(*vectors_ref);
                distortion.blend_ref = std::move(*blend_ref);
                distortion.sampling = inputs.sampling;
                result.distortion = std::move(distortion);
                if (!result.valid()) {
                    failure = {"invalid_content", "FF25 distorted sky atlas has inconsistent original inputs"};
                    return false;
                }
            }
            if (program.sequence_inputs_verified && count > 1) {
                std::vector<asset::SceneSkyInterval> intervals;
                diagnostics::Failure sequence_failure;
                const auto read_sequence = [&]() -> bool {
                    std::optional<View> motion, parameters;
                    ff::ByteSpan coefficients;
                    const auto &color_image = *color_table->element->child("image");
                    const auto &motion_image_slot = *motion_table->element->child("image");
                    const auto &sample_layout = sample_table->element->wire;
                    if (!graph.resolve(*sky, motion_table->offset, motion, sequence_failure) ||
                        !graph.resolve(*sky, sample_table->offset, parameters, sequence_failure)) {
                        return false;
                    }
                    if (!motion || motion->size != std::size_t(count) * motion_table->stride || !parameters ||
                        parameters->size != std::size_t(count) * sample_table->stride) {
                        sequence_failure = {
                            "unsupported_layout", "FF25 sky sequence is missing its motion or coefficient table"};
                        return false;
                    }
                    if (!graph.bytes(*parameters, coefficients, sequence_failure)) {
                        return false;
                    }
                    auto color_options = image_options;
                    color_options.mip = result.image.selected_mip;
                    auto motion_options = image_options;
                    motion_options.mip.reset();
                    motion_options.native_max_edge.reset();
                    intervals.reserve(count - 1);
                    for (std::size_t n = 0; n + 1 < count; ++n) {
                        if (stop.stop_requested()) {
                            sequence_failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        std::optional<View> next_image, motion_image;
                        if (!graph.asset_field(*colors,
                                (n + 1) * color_table->stride + color_image.offset,
                                color_image.kind,
                                next_image,
                                sequence_failure) ||
                            !graph.asset_field(*motion,
                                n * motion_table->stride + motion_image_slot.offset,
                                motion_image_slot.kind,
                                motion_image,
                                sequence_failure)) {
                            return false;
                        }
                        if (!next_image || !motion_image) {
                            sequence_failure = {
                                "missing_dependency", "FF25 sky interval has an unbound color or motion image"};
                            return false;
                        }
                        std::optional<asset::AssetRef> next_ref, motion_ref;
                        asset::SceneSkyInterval interval;
                        if (!typed_record_ref(
                                graph, *next_image, 14, 0xb35135fa, references, next_ref, sequence_failure) ||
                            !typed_record_ref(
                                graph, *motion_image, 14, 0xb35135fa, references, motion_ref, sequence_failure) ||
                            !read_image(*next_image, color_options, 95, interval.next_color, sequence_failure) ||
                            !read_image(*motion_image, motion_options, 83, interval.motion, sequence_failure)) {
                            return false;
                        }
                        if (interval.next_color.width != result.image.width ||
                            interval.next_color.height != result.image.height ||
                            interval.next_color.selected_mip != result.image.selected_mip ||
                            (!intervals.empty() &&
                                (interval.motion.width != intervals.front().motion.width ||
                                    interval.motion.height != intervals.front().motion.height ||
                                    interval.motion.selected_mip != intervals.front().motion.selected_mip))) {
                            sequence_failure = {"unsupported_layout", "FF25 sky sequence image sizes differ"};
                            return false;
                        }
                        interval.next_ref = std::move(*next_ref);
                        interval.motion_ref = std::move(*motion_ref);
                        for (std::size_t lane = 0; lane < native::sky_sample_lanes.size(); ++lane) {
                            const auto offset =
                                n * sample_table->stride + sample_layout.at(native::sky_sample_lanes[lane]);
                            interval.displacement[lane] = std::bit_cast<float>(
                                ff::zone::decode<std::uint32_t>(coefficients.subspan(offset, sizeof(std::uint32_t))));
                            if (!std::isfinite(interval.displacement[lane])) {
                                sequence_failure = {
                                    "invalid_content", "FF25 sky contains a nonfinite flow coefficient"};
                                return false;
                            }
                        }
                        intervals.push_back(std::move(interval));
                    }
                    return true;
                };
                if (read_sequence()) {
                    result.intervals = std::move(intervals);
                } else if (!asset::isolatable_content_error(sequence_failure.code)) {
                    failure = std::move(sequence_failure);
                    return false;
                } else {
                    preview.scene.diagnostics.push_back(
                        {sequence_failure.code, localization::Text("FF25 sky sequence: ") + sequence_failure.message});
                }
            }
            const auto add_dependency = [&](const asset::AssetRef &reference) {
                if (std::ranges::find(preview.dependencies, reference) == preview.dependencies.end()) {
                    preview.dependencies.push_back(reference);
                }
            };
            for (const auto *reference : {&result.map_metadata, &result.material, &result.image_ref}) {
                add_dependency(*reference);
            }
            if (sky) {
                add_dependency(result.timeline);
            }
            for (const auto &interval : result.intervals) {
                add_dependency(interval.next_ref);
                add_dependency(interval.motion_ref);
            }
            if (result.mask_blend) {
                add_dependency(result.mask_blend->color_ref);
                add_dependency(result.mask_blend->mask_ref);
            }
            if (result.distortion) {
                add_dependency(result.distortion->vectors_ref);
                add_dependency(result.distortion->blend_ref);
            }
            if (result.mask_blend || result.distortion) {
                for (const auto &source : blend_vision->sources) {
                    add_dependency(source.first);
                }
            }
            output = std::move(result);
            return true;
        }

        /** @brief 读取一个已启用环境区的凸体组。原始空平面组代表整个空间。 */
        bool read_sky_region_groups(const ff::PackageGraph &graph,
            ff::zone::View row,
            const native::FeatureRecord &layout,
            std::uint16_t count,
            asset::SceneSkyRegion &region,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using ff::zone::View;
            const auto &group_field = *layout.child("groups");
            const auto &planes_field = *group_field.element->child("planes");
            const auto &plane_layout = planes_field.element->wire;
            std::optional<View> groups;
            if (!graph.resolve(row, group_field.offset, groups, failure)) {
                return false;
            }
            if (!groups || groups->size != std::size_t(count) * group_field.stride) {
                failure = {"invalid_content", "FF25 sky region convex group array differs from its count"};
                return false;
            }
            for (std::size_t i = 0; i < count; ++i) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                View group;
                ff::ByteSpan fields;
                if (!graph.subview(*groups, i * group_field.stride, group_field.stride, group, failure) ||
                    !graph.bytes(group, fields, failure)) {
                    return false;
                }
                const auto plane_count = ff::zone::decode<std::uint32_t>(
                    fields.subspan(planes_field.count_offset, planes_field.count_width));
                auto &planes = region.groups.emplace_back();
                if (!plane_count) {
                    continue;
                }
                std::optional<View> table;
                if (!graph.resolve(group, planes_field.offset, table, failure)) {
                    return false;
                }
                if (!table || table->size != std::size_t(plane_count) * planes_field.stride) {
                    failure = {"invalid_content", "FF25 sky region plane array differs from its original extent"};
                    return false;
                }
                ff::ByteSpan coefficients;
                if (!graph.bytes(*table, coefficients, failure)) {
                    return false;
                }
                planes.reserve(plane_count);
                for (std::size_t n = 0; n < plane_count; ++n) {
                    std::array<float, 4> plane;
                    constexpr std::array<std::string_view, 4> components = {"x", "y", "z", "w"};
                    for (std::size_t axis = 0; axis < plane.size(); ++axis) {
                        const auto offset = n * planes_field.stride + plane_layout.at(components[axis]);
                        plane[axis] = ff::zone::decode<float>(coefficients.subspan(offset, sizeof(float)));
                    }
                    if (!std::ranges::all_of(plane, [](float value) {
                        return std::isfinite(value);
                    })) {
                        failure = {"invalid_content", "FF25 sky region has nonfinite plane coefficients"};
                        return false;
                    }
                    planes.push_back(plane);
                }
            }
            return true;
        }

        /** @brief 区分可局部报告的原天空源缺口及必须中止整个来源的失败。 */
        bool sky_source_unavailable(const diagnostics::Failure &failure) {
            return asset::isolatable_content_error(failure.code) || failure.code == "ambiguous_dependency" ||
                failure.code.starts_with("dependency_index_");
        }

        /** @brief 绑定原环境行的普通天空程序，保留可独立处理的其他材质槽诊断。 */
        bool select_sky_material(const ff::PackageGraph &graph,
            ff::zone::View row,
            const native::FeatureRecord &layout,
            bool animated,
            native::MaterialReader &materials,
            std::optional<ff::zone::View> &material,
            std::optional<native::MaterialReader::SkyInputs> &program,
            std::optional<diagnostics::Failure> &material_issue,
            diagnostics::Failure &failure) {
            using ff::zone::View;
            bool declared = animated;
            for (const auto name : {"material_0", "material_1"}) {
                const auto &slot = *layout.child(name);
                std::optional<View> candidate;
                diagnostics::Failure binding_failure;
                std::optional<native::MaterialReader::SkyInputs> candidate_program;
                if (!graph.asset_field(row, slot.offset, slot.kind, candidate, binding_failure) ||
                    (candidate && !materials.sky_inputs(*candidate, animated, candidate_program, binding_failure))) {
                    if (!sky_source_unavailable(binding_failure)) {
                        failure = std::move(binding_failure);
                        return false;
                    }
                    if (!material_issue) {
                        material_issue = std::move(binding_failure);
                    }
                    continue;
                }
                declared |= candidate.has_value();
                if (!candidate_program) {
                    continue;
                }
                if (material && material != candidate) {
                    failure = {"unsupported_layout", "FF25 environment row has two ordinary sky programs"};
                    return false;
                }
                material = candidate;
                program = std::move(candidate_program);
            }
            if (!material) {
                if (material_issue) {
                    failure = std::move(*material_issue);
                    return false;
                }
                if (declared) {
                    failure = {"unsupported_material", "FF25 environment row has no recognized sky atlas program"};
                    return false;
                }
            }
            return true;
        }

        /** @brief 冻结默认与区域天空。普通环境中的重叠按原包围盒体积优先。 */
        bool read_world_sky(ff::PackageRequest &request,
            const ff::PackageGraph &graph,
            ff::zone::View collision,
            const asset::AssetRef &world,
            native::MaterialReader &materials,
            const catalog::IReferences &references,
            const asset::ImageReadOptions &options,
            const native::StreamReader &extract,
            asset::SourceGeometryPreview &preview,
            std::optional<WorldSkyBlendVision> &blend_vision,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using ff::zone::View;
            ff::ByteSpan header;
            if (!graph.bytes(collision, header, failure)) {
                return false;
            }
            const auto *layout = native::collision_map_layout(graph, collision, failure);
            if (!layout) {
                return false;
            }
            const auto &environment_table = *layout->child("collision_objects");
            const auto &environment = *environment_table.element;
            const auto &timeline_field = *environment.child("time_lapse_sky");
            const auto regular = ff::zone::decode<std::uint16_t>(
                header.subspan(layout->wire.at("environment_count"), sizeof(std::uint16_t)));
            const auto alternate = header[layout->wire.at("alternate_environment_count")];
            const auto count = std::size_t(regular) + alternate;
            std::optional<View> rows;
            if (!graph.resolve(collision, environment_table.offset, rows, failure)) {
                return false;
            }
            if (!count && !rows) {
                return true;
            }
            const auto row_size = environment_table.stride;
            if (!rows || rows->size != count * row_size) {
                failure = {"invalid_content", "FF25 collision map object count differs from its bound array"};
                return false;
            }
            auto &scene = preview.scene;
            auto &overrides = scene.environment_overrides;
            const auto replay = overrides ? overrides->sky_atlases.size() : 0;
            if (alternate > replay) {
                scene.diagnostics.push_back({"sky_alternate_state_unbound",
                    std::format("FF25 collision declares {} state-selected sky rows without replay binding",
                        alternate - replay)});
            }
            struct RegionCandidate {
                float volume = 0;
                asset::SceneSkyRegion region;
            };
            std::vector<RegionCandidate> candidates;
            std::map<std::pair<View, std::optional<View>>, std::optional<std::uint32_t>> prepared;
            for (std::uint32_t index = 0; index < regular + replay; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                View row;
                ff::ByteSpan fields;
                if (!graph.subview(*rows, std::size_t(index) * row_size, row_size, row, failure) ||
                    !graph.bytes(row, fields, failure)) {
                    return false;
                }
                const auto group_count = ff::zone::decode<std::uint16_t>(
                    fields.subspan(environment.wire.at("group_count"), sizeof(std::uint16_t)));
                RegionCandidate candidate;
                candidate.region.row = index;
                const bool alternate_row = index >= regular;
                if (index && !alternate_row) {
                    if (!group_count) {
                        continue;
                    }
                    // MP 087f5f90–5fd8 和 SP 08668cb0–8cf8 默认选取最小匹配包围盒，等值保留原顺序。
                    const auto f32 = [&](std::string_view name) {
                        return ff::zone::decode<float>(fields.subspan(environment.wire.at(name), sizeof(float)));
                    };
                    candidate.volume = (f32("maximum_x") - f32("minimum_x")) * (f32("maximum_y") - f32("minimum_y")) *
                        (f32("maximum_z") - f32("minimum_z"));
                    if (!std::isfinite(candidate.volume)) {
                        scene.diagnostics.push_back({"unsupported_layout",
                            std::format("FF25 sky region {} has a nonfinite overlap volume", index)});
                        continue;
                    }
                    diagnostics::Failure region_failure;
                    if (!read_sky_region_groups(
                            graph, row, environment, group_count, candidate.region, region_failure, stop)) {
                        if (!sky_source_unavailable(region_failure)) {
                            failure = std::move(region_failure);
                            return false;
                        }
                        scene.diagnostics.push_back({region_failure.code,
                            localization::Text(std::format("FF25 sky region {}: ", index)) + region_failure.message});
                        continue;
                    }
                }
                diagnostics::Failure row_failure;
                std::optional<View> timeline, material;
                std::optional<native::MaterialReader::SkyInputs> program;
                std::optional<diagnostics::Failure> material_issue;
                if (graph.asset_field(row, timeline_field.offset, timeline_field.kind, timeline, row_failure) &&
                    select_sky_material(graph,
                        row,
                        environment,
                        timeline.has_value(),
                        materials,
                        material,
                        program,
                        material_issue,
                        row_failure) &&
                    material) {
                    auto [entry, inserted] = prepared.try_emplace({*material, timeline}, std::nullopt);
                    if (inserted) {
                        asset::SceneSky atlas;
                        if (program->blend_mask && !blend_vision) {
                            WorldSkyBlendVision input;
                            if (read_world_sky_blend_vision(request, references, world, input, row_failure, stop)) {
                                blend_vision = std::move(input);
                            }
                        }
                        if (row_failure.code.empty() &&
                            read_sky_atlas(graph,
                                collision,
                                *material,
                                timeline,
                                *program,
                                blend_vision,
                                references,
                                options,
                                extract,
                                preview,
                                atlas,
                                row_failure,
                                stop)) {
                            if (!index) {
                                scene.sky = std::move(atlas);
                                entry->second = 0;
                            } else {
                                scene.sky_alternatives.push_back(std::move(atlas));
                                entry->second = static_cast<std::uint32_t>(scene.sky_alternatives.size());
                            }
                        }
                    }
                    candidate.region.atlas = entry->second;
                    if (inserted && material_issue && entry->second) {
                        scene.diagnostics.push_back({material_issue->code,
                            localization::Text(
                                "Another declared FF25 sky object material slot could not be resolved: ") +
                                material_issue->message});
                    }
                }
                if (!row_failure.code.empty()) {
                    if (!sky_source_unavailable(row_failure)) {
                        failure = std::move(row_failure);
                        return false;
                    }
                    if (!index) {
                        scene.sky_issue = asset::DataDiagnostic{row_failure.code, row_failure.message};
                    } else {
                        scene.diagnostics.push_back({row_failure.code,
                            localization::Text(std::format("FF25 sky region {}: ", index)) + row_failure.message});
                    }
                }
                if (alternate_row) {
                    overrides->sky_atlases[index - regular] = candidate.region.atlas;
                } else if (index) {
                    candidates.push_back(std::move(candidate));
                }
            }
            // 即使没有图集，普通环境行仍参与原始方向光选择。
            std::ranges::stable_sort(candidates, {}, &RegionCandidate::volume);
            for (auto &candidate : candidates) {
                scene.sky_regions.push_back(std::move(candidate.region));
            }
            return true;
        }

        bool read_world_sky_svd(const ff::PackageGraph &graph,
            ff::zone::View header,
            const asset::AssetRef &world_source,
            const catalog::IReferences &references,
            const native::StreamReader &extract,
            std::optional<asset::SceneSkySvd> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::optional<ff::zone::View> world, frame;
            if (!native::resolve_world_body(graph, header, world, failure)) {
                return false;
            }
            if (!world) {
                return true;
            }
            const auto *layout = native::world_body_layout(graph, *world, failure);
            if (!layout) {
                return false;
            }
            const auto &environment = *layout->child("environment");
            if (!graph.resolve(*world, environment.offset, frame, failure)) {
                return false;
            }
            if (!frame) {
                return true;
            }
            const auto *frame_layout = native::world_environment_layout(graph, *frame, failure);
            if (!frame_layout) {
                return false;
            }
            ff::ByteSpan fields;
            if (!graph.bytes(*frame, fields, failure)) {
                return false;
            }
            const auto &sky_field = *frame_layout->child("images_and_buffers");
            const auto &sky_layout = *sky_field.element;
            const auto start = sky_field.offset;
            const auto sky = fields.subspan(start, sky_layout.wire.size);
            const auto vector = []<std::size_t N>(ff::ByteSpan bytes, const auto &record, std::string_view name) {
                const auto offset = record.at(name);
                std::array<float, N> components;
                for (std::size_t index = 0; index < N; ++index) {
                    components[index] =
                        ff::zone::decode<float>(bytes.subspan(offset + index * sizeof(float), sizeof(float)));
                }
                return components;
            };
            const auto vec2 = [&](std::string_view name) {
                return vector.template operator()<2>(sky, sky_layout.wire, name);
            };
            const auto vec4 = [&](std::string_view name) {
                return vector.template operator()<4>(sky, sky_layout.wire, name);
            };
            const auto token = [&](std::string_view name) {
                return ff::zone::decode<std::uint64_t>(sky.subspan(sky_layout.wire.at(name), sizeof(std::uint64_t)));
            };
            const auto minimum_xy = vec2("sky_minimum_xy");
            const auto maximum_xy = vec2("sky_maximum_xy");
            if (!(maximum_xy[0] > minimum_xy[0]) || !token("image_000") || !token("image_008")) {
                return true;
            }
            const auto &buffers = *sky_layout.child("buffers");
            const auto &state_layout = buffers.element->wire;
            const auto count =
                ff::zone::decode<std::uint32_t>(sky.subspan(buffers.count_offset, sizeof(std::uint32_t)));
            if (!count || (count == 1 && (!token("image_010") || !token("image_018")))) {
                return true;
            }
            std::optional<ff::zone::View> rows;
            if (!graph.resolve(*frame, start + buffers.offset, rows, failure)) {
                return false;
            }
            const auto stride = buffers.stride;
            if (!rows || rows->size != std::uint64_t(count) * stride) {
                failure = {"invalid_content", "FF25 sky SVD has an incomplete state table"};
                return false;
            }
            ff::ByteSpan table;
            if (!graph.bytes(*rows, table, failure)) {
                return false;
            }
            const auto boundary_weight = vec4("sky_boundary_weight_0");
            const bool reproject_boundary = boundary_weight[3] > 0.f;
            const auto read_reconstruction = [&](ff::ByteSpan row, auto &state) {
                const auto row_vec4 = [&](std::string_view name) {
                    return vector.template operator()<4>(row, state_layout, name);
                };
                const auto bias = row_vec4("sky_coefficient_bias");
                const auto scale = row_vec4("sky_coefficient_scale");
                state.coefficient_bias = {bias[0], bias[1], bias[2]};
                state.coefficient_scale = {scale[0], scale[1], scale[2]};
                state.basis_bias = {row_vec4("sky_basis_bias_0"), row_vec4("sky_basis_bias_1")};
                // MP 086e309a、086e32cc 与 SP 0855c8e7、0855cb14 按原门控选择直接行或重算。
                if (boundary_weight[3] <= 0.f) {
                    state.boundary_coefficients =
                        std::array{row_vec4("sky_boundary_coefficients_0"), row_vec4("sky_boundary_coefficients_1")};
                }
            };
            asset::SceneSkySvd result;
            if (reproject_boundary) {
                // MP 086e32de–086e3435 / SP 0855cb26–0855cc7d 读取三个 RGB 投影权重。
                auto &weights = result.boundary_projection.emplace();
                constexpr std::string_view names[] = {
                    "sky_boundary_weight_0", "sky_boundary_weight_1", "sky_boundary_weight_2"};
                for (std::size_t i = 0; i < weights.size(); ++i) {
                    const auto weight = vec4(names[i]);
                    weights[i] = {weight[0], weight[1], weight[2]};
                }
            }
            result.minimum_xy = minimum_xy;
            result.maximum_xy = maximum_xy;
            const auto cell_scale = vec2("sky_cell_scale");
            // MP 086e2471–086e24ab / SP 0855bcd4–0855bd0e 恢复默认材质法线取样偏移。
            result.normal_offset = (2.f / 3.f) *
                std::max((result.maximum_xy[0] - result.minimum_xy[0]) / cell_scale[0],
                    (result.maximum_xy[1] - result.minimum_xy[1]) / cell_scale[1]);
            result.column_height_ranges = vec4("sky_column_height_ranges");
            // MP 086e2d42–086e2d9f / SP 0855c596–0855c5f3 的三套取样变换与颜色基。
            result.basis_uv = vec4("sky_basis_uv");
            result.height_uv = vec4("sky_height_uv");
            result.depth_uv = vec2("sky_depth_uv");
            constexpr std::string_view colors[] = {"sky_light_color_0", "sky_light_color_1", "sky_light_color_2"};
            for (std::size_t i = 0; i < result.lighting_colors.size(); ++i) {
                const auto color = vec4(colors[i]);
                result.lighting_colors[i] = {color[0], color[1], color[2]};
            }
            asset::ImageReadOptions options;
            options.mip = 0;
            options.native_mips = false;
            const auto read_texture = [&](std::string_view name, asset::SceneImageSource &texture) {
                const auto &image_field = *sky_layout.child(name);
                std::optional<ff::zone::View> image;
                std::optional<asset::AssetRef> source;
                if (!graph.asset_field(*frame, start + image_field.offset, image_field.kind, image, failure)) {
                    return false;
                }
                if (!image) {
                    failure = {"missing_dependency", "FF25 sky SVD image field has no bound source"};
                    return false;
                }
                if (!typed_record_ref(graph, *image, ff::zone::image_kind, 0xb35135fa, references, source, failure)) {
                    return false;
                }
                if (!source) {
                    failure = {"dependency_unresolved", "FF25 sky SVD image has no unique frozen occurrence"};
                    return false;
                }
                native::ImageInput input;
                if (!native::image_input(graph, *image, input, failure, stop) ||
                    !native::read_image(input, options, extract, texture.image, failure, stop)) {
                    return false;
                }
                if (texture.image.diagnostic) {
                    failure = {texture.image.diagnostic->code, texture.image.diagnostic->message};
                    return false;
                }
                texture.source = std::move(*source);
                return true;
            };
            if (!read_texture("image_000", result.detail_mask) || !read_texture("image_008", result.height_map)) {
                return false;
            }
            if (count == 1) {
                if (!(ff::zone::decode<std::uint64_t>(table.subspan(state_layout.at("selection_mask"), 8)) & 1)) {
                    failure = {"unsupported_layout", "FF25 sky SVD row does not select original state zero"};
                    return false;
                }
                if (!read_texture("image_010", result.coefficients) || !read_texture("image_018", result.basis)) {
                    return false;
                }
                read_reconstruction(table, result);
            } else {
                result.variants.reserve(count);
                for (std::size_t index = 0; index < count; ++index) {
                    const auto offset = index * stride;
                    ff::zone::View row;
                    asset::SceneSkySvdVariant variant;
                    if (!graph.subview(*rows, offset, stride, row, failure) ||
                        !native::read_world_sky_svd_variant(graph, row, world_source, extract, variant, failure, stop)) {
                        return false;
                    }
                    read_reconstruction(table.subspan(offset, stride), variant);
                    result.variants.push_back(std::move(variant));
                }
            }
            // MP 086f462b–086f46b3 / SP 0856db22–0856dbaa 的原块分支与图像槽。
            const auto blocks_gate =
                ff::zone::decode<float>(sky.subspan(sky_layout.wire.at("sky_blocks_gate"), sizeof(float)));
            if (blocks_gate > 0.f) {
                auto &blocks = result.blocks.emplace();
                blocks.cell_scale = cell_scale;
                blocks.indirection_scale = vec2("sky_indirection_scale");
                blocks.atlas_inv_extent = vec2("sky_atlas_inv_extent");
                // MP 086e2dd1–086e2e13 / SP 0855c625–0855c667 的原第二槽距离参数。
                blocks.secondary_distance = vec2("sky_secondary_distance");
                if (!read_texture("image_180", blocks.indirection) || !read_texture("image_188", blocks.atlas)) {
                    return false;
                }
            }
            if (!result.valid()) {
                failure = {"unsupported_layout", "FF25 sky SVD inputs differ from the verified original layout"};
                return false;
            }
            output = std::move(result);
            return true;
        }

        /** @brief 冻结原 World 与碰撞图共同允许的显式环境状态。 */
        bool read_world_environment_overrides(const ff::PackageGraph &world_graph,
            ff::zone::View world_header,
            const ff::PackageGraph &collision_graph,
            ff::zone::View collision,
            std::optional<asset::SceneEnvironmentOverrides> &output,
            diagnostics::Failure &failure) {
            ff::ByteSpan collision_fields;
            if (!collision_graph.bytes(collision, collision_fields, failure)) {
                return false;
            }
            const auto *collision_profile = collision_graph.model_layouts(collision, failure);
            if (!collision_profile) {
                return false;
            }
            const auto *collision_layout = collision_profile->features.root_for_extent(28, collision.size);
            if (!collision_layout || !collision_fields[collision_layout->wire.at("alternate_environment_count")]) {
                return true;
            }
            std::optional<ff::zone::View> world, frame;
            if (!native::resolve_world_body(world_graph, world_header, world, failure)) {
                return false;
            }
            if (!world) {
                failure = {"unsupported_layout", "FF25 alternate environment has an unverified World layout"};
                return false;
            }
            const auto *layout = native::world_body_layout(world_graph, *world, failure);
            if (!layout) {
                return false;
            }
            if (!layout->constants.at("expanded")) {
                failure = {"unsupported_layout", "FF25 alternate environment has an unverified World layout"};
                return false;
            }
            const auto &environment = *layout->child("environment");
            if (!world_graph.resolve(*world, environment.offset, frame, failure)) {
                return false;
            }
            if (!frame) {
                failure = {"missing_dependency", "FF25 alternate environment frame is unbound"};
                return false;
            }
            const auto *frame_layout = native::world_environment_layout(world_graph, *frame, failure);
            if (!frame_layout) {
                return false;
            }
            ff::ByteSpan fields;
            if (!world_graph.bytes(*frame, fields, failure)) {
                return false;
            }
            // MP 087f60df–087f6100、SP 08668dff–08668e20 先用 World 的碰撞备用行上限。
            // +0x228 属于回退探针状态行，+0x224 属于光照状态上限。
            const auto world_limit_offset = frame_layout->wire.at("collision_limit");
            const auto world_limit = ff::zone::decode<std::int32_t>(fields.subspan(world_limit_offset, 4));
            const auto collision_limit = int(collision_fields[collision_layout->wire.at("alternate_selector_limit")]);
            // MP 08270b85 / SP 080f0337 原覆盖值默认为 -1，上界 3。值需同时小于两份源计数。
            const auto selected_count = std::min({3, std::max(1, world_limit) - 1, collision_limit - 1});
            const auto ordinary_rows = native::collision_environment_count(*collision_layout, collision_fields);
            if (selected_count <= 0 || !ordinary_rows) {
                return true;
            }
            if (selected_count > collision_fields[collision_layout->wire.at("alternate_environment_count")]) {
                failure = {"invalid_content", "FF25 alternate environment selects an undeclared row"};
                return false;
            }
            output.emplace(asset::SceneEnvironmentOverrides{
                ordinary_rows, std::vector<std::optional<std::uint32_t>>(static_cast<std::size_t>(selected_count))});
            return true;
        }

        /** @brief 从两个 ComMap 表共同确定一行静态主光。 */
        std::optional<asset::SceneDirectionalLight> world_directional_light(const native::ComMapLightTables &tables,
            std::size_t index,
            std::uint16_t id,
            const asset::AssetRef &source) {
            const auto &layout = tables.row_layout->wire;
            const auto &authored = *tables.authored_layout;
            const auto read_value = [&](ff::ByteSpan table) {
                const auto stride = layout.size;
                const auto row = table.subspan(index * stride, stride);
                asset::SceneDirectionalLight light;
                if (row[authored.wire.at("type")] != 1 ||
                    ff::zone::decode<std::uint16_t>(row.subspan(authored.wire.at("profile"), sizeof(std::uint16_t))) !=
                        authored.constants.at("null_profile")) {
                    return light;
                }
                // MP 086de66e / SP 08557f18 消费原方向；各自的帧打包读取 RGB 和强度。
                const auto f32 = [&](std::string_view field) {
                    return ff::zone::decode<float>(row.subspan(layout.at(field), sizeof(float)));
                };
                light.source = source;
                light.record_ids.push_back(id);
                light.direction = {f32("direction_x"), f32("direction_y"), f32("direction_z")};
                light.linear_rgb = {f32("color_r"), f32("color_g"), f32("color_b")};
                light.intensity = f32("intensity");
                return light;
            };
            auto first = read_value(tables.primary);
            const auto second = read_value(tables.secondary);
            if (!first.valid() || !second.valid() || first.direction != second.direction ||
                first.linear_rgb != second.linear_rgb || first.intensity != second.intensity) {
                return std::nullopt;
            }
            return first;
        }

        /** @brief 按普通碰撞环境行冻结主图命名空间中的方向光选择。 */
        bool read_world_directional_lighting(const ff::PackageGraph &world_graph,
            ff::zone::View world_header,
            const ff::PackageGraph &collision_graph,
            ff::zone::View collision,
            const asset::AssetRef &collision_source,
            const native::ComMapLightTables &tables,
            const asset::AssetRef &light_source,
            asset::SceneGeometry &scene,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::optional<ff::zone::View> world;
            ff::ByteSpan world_fields, collision_fields;
            if (!native::resolve_world_body(world_graph, world_header, world, failure) ||
                (world && !world_graph.bytes(*world, world_fields, failure)) ||
                !collision_graph.bytes(collision, collision_fields, failure)) {
                return false;
            }
            const auto *world_layout = world ? native::world_body_layout(world_graph, *world, failure) : nullptr;
            if (world && !world_layout) {
                return false;
            }
            const auto *collision_layout = native::collision_map_layout(collision_graph, collision, failure);
            if (!world_layout || !world_layout->wire.fields.contains("directional_record_count") || !collision_layout) {
                failure = {"unsupported_layout", "FF25 directional light namespace has an unverified source layout"};
                return false;
            }
            const auto regular = native::collision_environment_count(*collision_layout, collision_fields);
            if (!regular) {
                return true;
            }
            const ff::LoadedZone *light_owner;
            if (!collision_graph.origin(collision, light_owner, failure)) {
                return false;
            }
            const bool campaign = io::filename_equals(light_owner->source.path.parent_path().filename(), L"sp26");
            // MP 089a48bd 和 SP 0881603d 从 1 起建立方向光范围。两侧原选择器使用主区 0，
            // 再经过成对正向/反向表，按同一区原局部 ID 查找伴随 ComMap 中的 u16 ID 表。
            const auto directional_count = ff::zone::decode<std::uint32_t>(
                world_fields.subspan(world_layout->wire.at("directional_record_count"), sizeof(std::uint32_t)));
            std::optional<ff::zone::View> rows;
            ff::ByteSpan fields;
            const auto &environment_table = *collision_layout->child("collision_objects");
            const auto &row_layout = environment_table.element->wire;
            const auto alternate = collision_fields[collision_layout->wire.at("alternate_environment_count")];
            if (!collision_graph.resolve(collision, environment_table.offset, rows, failure) ||
                (rows && !collision_graph.bytes(*rows, fields, failure))) {
                return false;
            }
            const auto stride = environment_table.stride;
            if (fields.size() != (std::size_t(regular) + alternate) * stride) {
                failure = {"invalid_content", "FF25 directional light selection rows differ from their native count"};
                return false;
            }
            std::map<std::uint16_t, std::size_t> record_index;
            for (std::size_t i = 0; i < tables.ids.size() / tables.id_layout->wire.size; ++i) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                record_index.try_emplace(tables.id(i), i);
            }
            asset::SceneDirectionalLighting result;
            result.collision = collision_source;
            const auto replay = scene.environment_overrides ? scene.environment_overrides->sky_atlases.size() : 0;
            for (std::size_t i = 0; i < regular + replay; ++i) {
                auto &row = result.rows.emplace_back();
                const auto environment = fields.subspan(i * stride, stride);
                row.selector = ff::zone::decode<std::uint16_t>(
                    environment.subspan(row_layout.at("light_selector"), sizeof(std::uint16_t)));
                // MP 086de6ca / SP 08557f6b 发布原角直径。帧生产器再换算为弧度半径。
                const auto diameter =
                    ff::zone::decode<float>(environment.subspan(row_layout.at("sun_angle_degrees"), sizeof(float)));
                if (std::isfinite(diameter)) {
                    row.sun_angular_diameter_degrees = diameter;
                } else {
                    scene.diagnostics.push_back({"invalid_content",
                        std::format("FF25 environment row {}: solar angular diameter is not finite", i)});
                }
                if (!row.selector) {
                    continue;
                }
                const auto found = record_index.find(row.selector);
                if (row.selector <= directional_count && found != record_index.end()) {
                    row.light = world_directional_light(tables, found->second, row.selector, light_source);
                    if (row.light && campaign && !tables.current_mp) {
                        const auto water_sun_scale = [&](ff::ByteSpan table) {
                            const auto &source = *tables.row_layout;
                            const auto &layout = source.wire;
                            const auto bytes = table.subspan(found->second * layout.size, layout.size);
                            // SP 0855b85b、0855b8a0 与 PS %7330–7335。模式 2 使用单位倍率。
                            const auto flags = ff::zone::decode<std::uint32_t>(
                                bytes.subspan(layout.at("flags"), sizeof(std::uint32_t)));
                            const auto mode = (flags >> source.constants.at("water_sun_mode_shift")) &
                                source.constants.at("water_sun_mode_mask");
                            return mode == source.constants.at("water_sun_unit_mode")
                                ? 1.0f
                                : ff::zone::decode<float>(bytes.subspan(layout.at("water_sun_scale"), sizeof(float)));
                        };
                        const auto primary = water_sun_scale(tables.primary);
                        if (std::isfinite(primary) && primary == water_sun_scale(tables.secondary)) {
                            row.water_sun_smoothness_scale = primary;
                        }
                    }
                }
                if (!row.light) {
                    scene.diagnostics.push_back({"world_directional_light_selection_unbound",
                        std::format("FF25 environment row {}: directional light {} has no qualified static record",
                            i,
                            row.selector)});
                }
            }
            if (alternate > replay) {
                scene.diagnostics.push_back({"world_directional_light_alternate_state_unbound",
                    std::format(
                        "FF25 collision declares {} state-selected directional light rows without replay binding",
                        alternate - replay)});
            }
            scene.directional_lighting = std::move(result);
            return true;
        }

        /** @brief 读取两份原始记录一致且没有额外 profile 的静态聚光灯。 */
        void read_world_local_lighting(
            const native::ComMapLightTables &tables, const asset::AssetRef &source, asset::SceneGeometry &scene) {
            asset::SceneLocalLighting lighting;
            lighting.source = source;
            const auto &layout = tables.row_layout->wire;
            const auto &authored = *tables.authored_layout;
            const auto type_slot = authored.wire.at("type");
            const auto is_local = [&](ff::ByteSpan row) {
                const auto type = row[type_slot];
                return type == 2 || type == 3;
            };
            const auto author_enable_slot = authored.wire.at("author_enable");
            const auto global_fade_slot = authored.wire.at("global_fade");
            const auto is_active_local = [&](ff::ByteSpan row) {
                // MP 80b8785–80b8797 / SP 7f38415–7f38427 将原启用字节写入灯行 bits 16–23。
                // 两代原包的 +0xf6..0x107 / +0xf2..0x103 选择字段逐字匹配，启用字节随主体前移。
                return is_local(row) && (row[author_enable_slot] & authored.constants.at("author_enable_mask")) != 0;
            };
            const auto stride = layout.size;
            std::size_t authored_local_count = 0;
            std::size_t global_fade_count = 0;
            std::size_t invalid_segment_count = 0;
            std::size_t unbound_light_parameters_count = 0;
            for (std::size_t index = 0; index < tables.primary.size() / stride; ++index) {
                const auto row = tables.primary.subspan(index * stride, stride);
                const auto peer = tables.secondary.subspan(index * stride, stride);
                if (!is_active_local(row) && !is_active_local(peer)) {
                    continue;
                }
                ++authored_local_count;
                if (row[type_slot] != 2 || row[authored.wire.at("shape")] != 0 || !std::ranges::equal(row, peer) ||
                    ff::zone::decode<std::uint16_t>(row.subspan(authored.wire.at("profile"), sizeof(std::uint16_t))) !=
                        authored.constants.at("null_profile") ||
                    std::ranges::any_of(row.first(tables.row_layout->constants.at("prefix_slots_bytes")),
                        [](auto v) {
                    return v != 0;
                }) ||
                    std::ranges::any_of(
                        row.subspan(tables.row_layout->child("collision_planes")->offset, sizeof(std::uint64_t)),
                        [](auto v) {
                    return v != 0;
                })) {
                    continue;
                }
                const auto f32 = [&](std::string_view field) {
                    return ff::zone::decode<float>(row.subspan(layout.at(field), sizeof(float)));
                };
                const float outer = f32("outer_cosine"), inner = f32("inner_cosine");
                if (!std::isfinite(outer) || outer <= -1 || outer >= 1 || !std::isfinite(inner) || inner < outer ||
                    inner > 1) {
                    continue;
                }
                // MP 80b810d–80b816f / SP 7f37d9d–7f37dff 提交半径、原始方向及线段半轴。
                // MP 80b8661–80b86c6 / SP 7f382f1–7f38356 计算这一档锥角和半径衰减。
                asset::SceneSpotLight light;
                light.record_id = tables.id(index);
                light.position = {f32("position_x"), f32("position_y"), f32("position_z")};
                light.direction = {f32("direction_x"), f32("direction_y"), f32("direction_z")};
                light.segment = {f32("segment_x"), f32("segment_y"), f32("segment_z")};
                light.linear_rgb = {f32("color_r"), f32("color_g"), f32("color_b")};
                light.intensity = f32("intensity");
                light.radius = f32("radius");
                light.fade_fraction = f32("fade_fraction");
                light.cone_axis_offset = f32("segment_width") * outer / std::sqrt(1.0f - outer * outer);
                light.cone_scale = 1.0f / std::max(0.0001f, inner - outer);
                light.cone_bias = -outer * light.cone_scale;
                // MP 80b7ad0–80b7b07、80b8174–80b81a7 / SP 7f37760–7f37797、7f37e04–7f37e37。
                const float width = std::max(f32("segment_width"), 1.0f);
                const float shape = f32("segment_shape");
                if (!std::isfinite(width) || !std::isfinite(shape) || std::abs(shape) >= 1.0f) {
                    ++invalid_segment_count;
                    continue;
                }
                const float normalization = std::clamp(1.0f - shape, 3.8077175190665e-7f, 1.0f);
                const float near_offset = (width * shape) / std::sqrt(1.0f - shape * shape);
                light.finite_segment = {width, near_offset, 1.0f / (normalization * normalization)};
                if (row[global_fade_slot] == 0) {
                    // MP 80b7ba8–80b7c8c / SP 7f37838–7f3791c 生成两段相机距离平滑权重。
                    // 当前 MP 081bad62、081badda–081bae08、081c1e30 使用同一距离函数和 +0xf9 分支。
                    const float far_start = f32("far_start");
                    const float far_length = f32("far_length");
                    const float far_end = far_start + far_length;
                    asset::SceneLocalLightCameraWindow window;
                    window.reverse_fade_out = far_start < 0;
                    if (!std::isfinite(far_start) || !std::isfinite(far_end)) {
                        continue;
                    }
                    if (far_start < 0 || far_length < 0) {
                        window.fade_in_start = -0.01f;
                        window.fade_out_start = std::min(far_start, far_end);
                        window.fade_out_end = std::max(far_start, far_end) + 0.01f;
                    } else {
                        const float near_start = f32("near_start");
                        const float near_end = near_start + f32("near_length");
                        if (!std::isfinite(near_start) || !std::isfinite(near_end)) {
                            continue;
                        }
                        window.fade_in_start = std::min(near_start, far_start) - 0.01f;
                        window.fade_in_end = std::min(near_end, far_start);
                        window.fade_out_start = far_start;
                        window.fade_out_end = far_end + 0.01f;
                    }
                    light.camera_window = window;
                }
                // 当前 MP 081c1c93–081c1ca5 检查半径和排除位，081bace4–081bad04 核对两个选择字节。
                const auto flags =
                    ff::zone::decode<std::uint32_t>(row.subspan(layout.at("flags"), sizeof(std::uint32_t)));
                if (tables.current_mp &&
                    (light.radius < 1.01f || (flags & authored.constants.at("runtime_exclude_mask")) != 0 ||
                        ((flags & authored.constants.at("runtime_local_gate_mask")) != 0 &&
                            (!row[authored.wire.at("local_gate_0")] || !row[authored.wire.at("local_gate_1")])))) {
                    continue;
                }
                // 两份原表的零号记录决定布局。无额外覆盖时，旧布局按 UNORM8 上传，新布局保留浮点。
                // 0826498e–08264afe / 07f62a31–07f62b4b。模式 2 在两种消费路径均强制为 1。
                const auto &constants = tables.row_layout->constants;
                const auto mode = (flags >> constants.at("water_sun_mode_shift")) & constants.at("water_sun_mode_mask");
                auto &emitter = *light.finite_segment;
                emitter.quantized_gloss = !tables.current_mp;
                const auto raw_gloss = mode == constants.at("water_sun_unit_mode")
                    ? 1.0f
                    : f32(tables.current_mp ? "field_e0" : "water_sun_scale");
                emitter.gloss_scale = std::clamp(raw_gloss, 0.0f, 1.0f);
                if (emitter.quantized_gloss) {
                    emitter.gloss_scale = std::round(emitter.gloss_scale * 255.0f) / 255.0f;
                }
                if (light.valid()) {
                    global_fade_count += row[global_fade_slot] != 0;
                    // MP 80b8756–80b8780 / SP 7f383e6–7f38410 写 GPU 灯行 +0x5c/+0x60。
                    // 两侧 World 3rgb 和 ca18 的 4、5、6 色通道均不读取这两项。
                    unbound_light_parameters_count += f32("field_e8") != 0 || f32("field_ec") != 0;
                    lighting.spot_lights.push_back(light);
                }
            }
            if (unbound_light_parameters_count) {
                scene.diagnostics.push_back({"local_light_additional_parameters_unbound",
                    std::format("FF25 static direct lighting is prepared. Additional source light parameters at "
                                "+0xe8 and +0xec have no preview binding ({} records)",
                        unbound_light_parameters_count)});
            }
            if (global_fade_count) {
                scene.diagnostics.push_back({"local_light_global_fade_unavailable",
                    std::format("FF25 local lights require the original global distance state ({} records)",
                        global_fade_count)});
            }
            if (invalid_segment_count) {
                scene.diagnostics.push_back({"local_light_finite_segment_unavailable",
                    std::format("FF25 local lights have invalid source widths or near-distance shapes ({} records)",
                        invalid_segment_count)});
            }
            if (lighting.spot_lights.size() < authored_local_count) {
                scene.diagnostics.push_back({"local_lights_partial",
                    std::format("FF25 static analytic spots cover {} of {} authored local lights",
                        lighting.spot_lights.size(),
                        authored_local_count)});
            }
            if (!lighting.spot_lights.empty()) {
                scene.local_lighting = std::move(lighting);
            }
        }

        /// @brief 从原 MapEnts 选择表解析 WaterVis 记录并获取发生项所属布局。
        bool read_water_visibility(const ff::PackageGraph &graph,
            std::optional<ff::zone::View> configurations,
            const native::FeatureField &table,
            std::int32_t selector,
            std::optional<ff::zone::View> &configuration,
            const native::FeatureRecord *&visibility,
            diagnostics::Failure &failure) {
            if (!configurations || selector < 0 ||
                std::uint64_t(selector) * table.stride + table.stride > configurations->size) {
                failure = {"missing_dependency", "FF25 water surface has no selected WaterVis configuration"};
                return false;
            }
            const auto &field = *table.element->child("config");
            const auto offset = std::size_t(selector) * table.stride + field.offset;
            if (!graph.asset_field(*configurations, offset, field.kind, configuration, failure)) {
                return false;
            }
            if (!configuration) {
                failure = {"unsupported_layout", "FF25 selected WaterVis has no verified image slots"};
                return false;
            }
            const auto *layouts = graph.model_layouts(*configuration, failure);
            if (!layouts) {
                return false;
            }
            visibility = layouts->features.root_for_extent(153, configuration->size);
            if (!visibility) {
                failure = {"unsupported_layout", "FF25 selected WaterVis has no verified image slots"};
                return false;
            }
            return true;
        }

        /** @brief WaterVis 原跨包图像及发布前需要复核的源图。 */
        struct WaterVisibilityImageSource {
            std::shared_ptr<const ff::PackageGraph> graph;
            ff::zone::View image;
            asset::AssetRef source;
        };

        /** @brief 在同一安装分区内按 WaterVis 原键解析代码包图像。 */
        struct WaterVisibilityImageSources {
            ff::PackageRequest &request;
            const asset::AssetRef &world;
            const catalog::IReferences &references;
            std::map<std::uint64_t, WaterVisibilityImageSource> &external;

            bool codepost_image(std::uint64_t key,
                const WaterVisibilityImageSource *&output,
                diagnostics::Failure &failure) {
                if (const auto found = external.find(key); found != external.end()) {
                    output = &found->second;
                    return true;
                }
                WaterVisibilityImageSource binding;
                if (!open_map_codepost_image(request,
                        references,
                        world,
                        key,
                        binding.graph,
                        binding.image,
                        binding.source,
                        failure)) {
                    return false;
                }
                output = &external.emplace(key, std::move(binding)).first->second;
                return true;
            }

            bool image_from_codepost(const ff::PackageGraph &graph,
                ff::zone::View configuration,
                std::size_t slot,
                const WaterVisibilityImageSource *&output,
                diagnostics::Failure &failure) {
                ff::ByteSpan fields;
                if (!graph.bytes(configuration, fields, failure)) {
                    return false;
                }
                const auto token = ff::zone::decode<std::uint64_t>(fields.subspan(slot, 8));
                const auto key = token & ff::zone::name_mask;
                if (!(token & ~ff::zone::name_mask) || !key || key == ff::zone::name_mask ||
                    key == 0x3fffffffffffffffull) {
                    return false;
                }
                // 安装中的外部图像键可来自本分区 code_post_gfx。
                diagnostics::Failure source_failure;
                if (!codepost_image(key, output, source_failure)) {
                    if (source_failure.code != "missing_dependency") {
                        failure = std::move(source_failure);
                    }
                    return false;
                }
                return true;
            }
        };

        /** @brief 从已选 WaterVis 冻结原图像与图像头中的通道参数。 */
        bool read_water_visibility_image(const ff::PackageGraph &graph,
            ff::zone::View configuration,
            std::string_view slot,
            const catalog::IReferences &references,
            const native::StreamReader &extract,
            std::vector<asset::SceneWaterImage> &textures,
            std::uint32_t &texture,
            std::uint32_t &packed,
            diagnostics::Failure &failure,
            std::stop_token stop,
            WaterVisibilityImageSources *external_sources = nullptr,
            const WaterVisibilityImageSource *code_image = nullptr) {
            std::optional<ff::zone::View> image;
            std::optional<asset::AssetRef> source;
            const auto *image_graph = &graph;
            const auto *layouts = graph.model_layouts(configuration, failure);
            if (!layouts) {
                return false;
            }
            const auto *layout = layouts->features.root_for_extent(153, configuration.size);
            if (!layout) {
                failure = {"unsupported_layout", "FF25 selected WaterVis has no verified image slots"};
                return false;
            }
            const auto &image_field = *layout->child(slot);
            const auto image_slot = image_field.offset;
            const WaterVisibilityImageSource *external = code_image;
            if (!external && !graph.asset_field(configuration, image_slot, image_field.kind, image, failure)) {
                if (!external_sources || failure.code != "dependency_unresolved" ||
                    !external_sources->image_from_codepost(graph, configuration, image_slot, external, failure)) {
                    return false;
                }
                failure = {};
            }
            if (external) {
                image = external->image;
                source = external->source;
                image_graph = external->graph.get();
            }
            if (!image) {
                failure = {"missing_dependency", "FF25 selected WaterVis has no bound image for this slot"};
                return false;
            }
            native::ImageInput input;
            if ((!source && !typed_record_ref(graph, *image, 14, 0xb35135fa, references, source, failure)) ||
                !native::image_input(*image_graph, *image, input, failure, stop)) {
                return false;
            }
            if (!source || input.header.size() != input.layout().root_size) {
                failure = {"unsupported_layout", "FF25 WaterVis image lacks a frozen native descriptor"};
                return false;
            }
            const auto *image_layouts = image_graph->model_layouts(*image, failure);
            if (!image_layouts) {
                return false;
            }
            const bool moving_normal = slot == "moving_normal_map";
            const bool projected_foam = slot == "projected_foam_mask";
            const bool local_foam = slot == "local_foam_detail" || slot == "local_foam_direction";
            const bool thin_film = slot == "thin_film_mask";
            const auto existing = std::ranges::find(textures, *source, &asset::SceneWaterImage::source);
            const auto index = static_cast<std::uint32_t>(existing - textures.begin());
            if (existing == textures.end()) {
                asset::ImageReadOptions options;
                if (!moving_normal && !local_foam && !thin_film) {
                    options.mip = 0;
                }
                options.native_mips = moving_normal || projected_foam || local_foam || thin_film;
                asset::SceneWaterImage binding{std::move(*source), {}};
                if (!native::read_image(input, options, extract, binding.image, failure, stop)) {
                    return false;
                }
                const auto &pixels = binding.image;
                if (pixels.dimension != asset::ImageDimension::d2 || (options.mip && pixels.selected_mip != options.mip) ||
                    pixels.native_payload().empty() ||
                    (moving_normal && !asset::SceneWater::valid_moving_normal(binding)) ||
                    (projected_foam && !asset::SceneWater::valid_projected_foam_mask(binding)) ||
                    ((local_foam || thin_film) && !asset::SceneWater::valid_local_foam_image(binding))) {
                    failure = {"unsupported_layout", "FF25 WaterVis image has an unexpected extent or format"};
                    return false;
                }
                textures.push_back(std::move(binding));
            }
            texture = index;
            const auto channels = image_layouts->image.root.at("water_surface_channels");
            packed = ff::zone::decode<std::uint32_t>(ff::ByteSpan(input.header).subspan(channels, 4));
            return true;
        }

        /** @brief 按原 WaterVis 表索引读取水面材质的色图和实际 alpha 系数。 */
        bool read_water_surface_color(const ff::PackageGraph &graph,
            std::optional<ff::zone::View> configuration,
            const catalog::IReferences &references,
            const native::StreamReader &extract,
            asset::SceneWaterSurfaceResponse &response,
            asset::SceneWaterOptics &optics,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (!configuration) {
                failure = {"missing_dependency", "FF25 water surface has no selected WaterVis configuration"};
                return false;
            }
            if (!typed_record_ref(
                    graph, *configuration, 153, 0xaecd1016, references, response.color_configuration, failure)) {
                return false;
            }
            if (!response.color_configuration) {
                failure = {"missing_dependency", "FF25 textured water profile has no frozen WaterVis identity"};
                return false;
            }
            std::uint32_t texture, packed;
            if (!read_water_visibility_image(graph,
                    *configuration,
                    "surface_color",
                    references,
                    extract,
                    optics.surface_colors,
                    texture,
                    packed,
                    failure,
                    stop)) {
                return false;
            }
            // MP 08a09b1e–08a09b64 与 SP 0887b35e–0887b3a4 提交 +900 句柄及 +892 的原图元数据。
            response.texture_reflectance = {float(packed & 255u) / 255.0f, float((packed >> 8) & 255u) / 255.0f};
            response.color_texture = texture;
            return true;
        }

        /** @brief 从 World 所属碰撞图的 MapEnts 读取原始水光学表，索引与原着色器 t54.1 一致。 */
        bool read_water_optical_profiles(const ff::PackageGraph &graph,
            ff::zone::View collision,
            const catalog::IReferences &references,
            const native::StreamReader &extract,
            WaterVisibilityImageSources &profile_sources,
            asset::SceneGeometry &scene,
            std::optional<asset::SceneWaterOptics> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::optional<ff::zone::View> entities;
            const auto *collision_layout = native::collision_map_layout(graph, collision, failure);
            if (!collision_layout) {
                return false;
            }
            const auto &entity_field = *collision_layout->child("map_entities");
            if (!graph.asset_field(collision, entity_field.offset, entity_field.kind, entities, failure)) {
                return false;
            }
            if (!entities) {
                return true;
            }
            std::uint32_t entity_build;
            const auto *entity_profile = graph.model_layouts(*entities, failure, &entity_build);
            if (!entity_profile) {
                return false;
            }
            const auto *entity_layout = entity_profile->features.root_for_source(37, entities->size, entity_build);
            if (!entity_layout) {
                return true;
            }
            const auto &profiles = *entity_layout->child("water_profiles");
            const auto &visibility = *entity_layout->child("water_visibility");
            const auto &selector_table = *entity_layout->child("water_selectors");
            ff::ByteSpan header;
            if (!graph.bytes(*entities, header, failure)) {
                return false;
            }
            const auto count =
                ff::zone::decode<std::uint32_t>(header.subspan(profiles.count_offset, profiles.count_width));
            if (!count) {
                return true;
            }
            std::optional<ff::zone::View> rows;
            if (!graph.resolve(*entities, profiles.offset, rows, failure)) {
                return false;
            }
            const auto *native_profile = profiles.element;
            if (rows && rows->size != std::uint64_t(count) * profiles.stride && profiles.wire_element) {
                native_profile = profiles.wire_element->record;
            }
            if (!rows || rows->size != std::uint64_t(count) * native_profile->wire.size) {
                failure = {"invalid_content", "FF25 MapEnts water profile table differs from its native extent"};
                return false;
            }
            const auto &wire = native_profile->wire;
            const bool full_surface =
                native_profile->constants.at("current_profile") || !entity_layout->constants.at("current_map");
            const auto enabled = [&](std::uint32_t flags, std::string_view mask) {
                return (flags & native_profile->constants.find(mask)->second) != 0;
            };
            std::optional<asset::AssetRef> source;
            if (!typed_record_ref(graph, *entities, 37, 0x0b58661c, references, source, failure)) {
                return false;
            }
            if (!source) {
                failure = {"dependency_unresolved", "FF25 MapEnts water optical profiles could not be frozen"};
                return false;
            }
            ff::ByteSpan bytes;
            if (!graph.bytes(*rows, bytes, failure)) {
                return false;
            }
            asset::SceneWaterOptics result;
            result.source = std::move(*source);
            result.profiles.reserve(count);
            std::optional<ff::zone::View> configurations, selectors;
            ff::ByteSpan selector_bytes;
            diagnostics::Failure selection_failure;
            const bool visibility_selection_available =
                graph.resolve(*entities, visibility.offset, configurations, selection_failure) &&
                graph.resolve(*entities, selector_table.offset, selectors, selection_failure) &&
                (!selectors || graph.bytes(*selectors, selector_bytes, selection_failure));
            if (!visibility_selection_available) {
                if (!asset::isolatable_content_error(selection_failure.code) &&
                    !selection_failure.code.starts_with("dependency_index_")) {
                    failure = std::move(selection_failure);
                    return false;
                }
                scene.diagnostics.push_back({selection_failure.code,
                    localization::Text("FF25 water surface profile selection: ") + selection_failure.message});
            }
            for (std::uint32_t i = 0; i < count; ++i) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto row = bytes.subspan(std::size_t(i) * wire.size, wire.size);
                const auto f32 = [](ff::ByteSpan source, const auto &layout, std::string_view name) {
                    return ff::zone::decode<float>(source.subspan(layout.at(name), sizeof(float)));
                };
                const auto channel = [&](std::string_view name) {
                    return f32(row, wire, name);
                };
                // t54.1 的 +56 是相函数参数，+60/+72 是两组消光输入。
                asset::SceneWaterOpticalProfile profile;
                profile.phase = channel("scattering_phase");
                profile.scattering = {channel("scatter_red"), channel("scatter_green"), channel("scatter_blue")};
                profile.absorption = {
                    channel("absorption_red"), channel("absorption_green"), channel("absorption_blue")};
                if (full_surface) {
                    // MP %458–460、%559–560 与 SP %384–386、%469–470 读取薄膜遮罩转换与原 XY 倍率。
                    asset::SceneWaterThinFilm film;
                    film.scale_bias = {channel("film_scale"), channel("film_bias")};
                    film.world_frequency = channel("film_world_frequency");
                    if (film.valid()) {
                        profile.thin_film = std::move(film);
                    } else {
                        scene.diagnostics.push_back({"invalid_content",
                            std::format("FF25 water profile {} has non-finite thin-film coefficients", i)});
                    }
                }
                // 当前 MP %733–734、%852–853 与 SP %638–639、%757–758 读取四个原数组坐标。
                // MP %801–806、%968–975 与 SP %706–711、%873–880 逐层响应纹理 alpha。
                if (full_surface) {
                    std::array<float, 4> layers;
                    std::array<asset::Vec2, 4> alpha_scale_bias;
                    for (std::size_t band = 0; band < layers.size(); ++band) {
                        const auto &table = *native_profile->child("surface_layers");
                        const auto element = row.subspan(table.offset + band * table.stride, table.stride);
                        const auto &fields = table.element->wire;
                        layers[band] = f32(element, fields, "selector");
                        alpha_scale_bias[band] = {
                            f32(element, fields, "alpha_scale"), f32(element, fields, "alpha_bias")};
                    }
                    if (std::ranges::all_of(layers, [](float layer) {
                            return std::isfinite(layer);
                        })) {
                        profile.base_surface_layers = layers;
                        if (std::ranges::all_of(alpha_scale_bias, [](const asset::Vec2 &alpha) {
                                return std::isfinite(alpha[0]) && std::isfinite(alpha[1]);
                            })) {
                            profile.base_surface_alpha_scale_bias = alpha_scale_bias;
                        }
                    }
                }
                // 两侧原生片段独立从 t54.1 的 +36 读 RGBA，并从 +0 的 bit 5 选择原色图。
                const auto surface_flags =
                    ff::zone::decode<std::uint32_t>(row.subspan(wire.at("surface_flags"), sizeof(std::uint32_t)));
                asset::SceneWaterSurfaceResponse surface_response{
                    {channel("surface_red"), channel("surface_green"), channel("surface_blue")},
                    channel("surface_alpha"),
                    enabled(surface_flags, "surface_texture_mask")};
                // MP %464–465/%473–477，SP 在同一原布局读取基态平滑度和视深系数。
                const asset::SceneWaterSmoothness smoothness{channel("base_smoothness"),
                    {channel("smoothness_depth_0"),
                        channel("smoothness_depth_1"),
                        channel("smoothness_depth_2"),
                        channel("smoothness_depth_3")}};
                if (smoothness.valid()) {
                    surface_response.smoothness = smoothness;
                }
                // 两侧原片段从 +620 取常量泡沫 RGBA。932 B MP 行在 +644 取色图纵坐标，928 B SP 行在 +640。
                if (full_surface) {
                    asset::SceneWaterFoamResponse foam{
                        {channel("foam_red"), channel("foam_green"), channel("foam_blue")},
                        channel("foam_alpha"),
                        std::nullopt};
                    if (surface_response.textured) {
                        foam.texture_row = channel("foam_color_row");
                    }
                    // 当前 MP %1753、%1829 和 SP %1522、%1598 使用 bit 4 与原地图 XY 倍率。
                    asset::SceneWaterProjectedFoam projected;
                    if (enabled(surface_flags, "projected_foam_mask")) {
                        projected.world_frequency = channel("foam_projected_world_frequency");
                    }
                    if (projected.valid()) {
                        foam.projected = projected;
                    }
                    // 两侧近水面计算程序从 +596 读取仿射系数，并在加权前饱和该响应。
                    const asset::SceneWaterVertexFoam vertex_foam{
                        {channel("foam_vertex_scale"), channel("foam_vertex_bias")},
                        enabled(surface_flags, "vertex_foam_mask"),
                        true,
                        asset::Vec2{channel("foam_vertex_detail_scale"), channel("foam_vertex_detail_bias")},
                        channel("foam_vertex_width")};
                    if (vertex_foam.valid()) {
                        foam.vertex = vertex_foam;
                    }
                    // MP %498–503、%1444–1459、%1468–1528 和 SP %410–415、%1215–1228、%1237–1297。
                    asset::SceneWaterLocalFoam local;
                    local.animation_enabled = enabled(surface_flags, "foam_motion_mask");
                    local.detail_coverage_enabled = enabled(surface_flags, "foam_detail_mask");
                    local.depth_coverage_scale_bias = {channel("foam_depth_scale"), channel("foam_depth_bias")};
                    local.texture_coverage_scale_bias = {channel("foam_texture_scale"), channel("foam_texture_bias")};
                    if (enabled(surface_flags, "foam_coverage_mask")) {
                        local.coverage_remap_width = channel("foam_coverage_remap_width");
                    }
                    if (*local.detail_coverage_enabled) {
                        // MP %516–521、%557–558 与 SP %426–431、%467–468 使用同一组参数。
                        asset::SceneWaterLocalFoamDetail detail;
                        detail.uv_scale = {channel("foam_uv_x"), channel("foam_uv_y")};
                        detail.edge_width_power = {channel("foam_edge_width"), channel("foam_edge_power")};
                        detail.coverage_scale = channel("foam_detail_coverage");
                        if (detail.valid()) {
                            local.detail = std::move(detail);
                        }
                    }
                    if (local.animation_enabled) {
                        asset::SceneWaterLocalFoamMotion motion;
                        motion.mask_direction_frequency = {
                            channel("foam_mask_frequency"), channel("foam_direction_frequency")};
                        motion.coordinate_offset_scale = channel("foam_coordinate_offset_scale");
                        motion.direction_strength = channel("foam_direction_strength");
                        motion.tile_flow_mix = channel("foam_tile_flow_mix");
                        motion.phase_speed = channel("foam_phase_speed");
                        motion.phase_period = channel("foam_phase_period");
                        motion.phase_frequency = channel("foam_phase_frequency");
                        motion.phase_variation_frequency = channel("foam_phase_variation_frequency");
                        motion.mask_scale_bias = {channel("foam_mask_scale"), channel("foam_mask_bias")};
                        motion.drive_scale_bias = {channel("foam_drive_scale"), channel("foam_drive_bias")};
                        if (motion.valid()) {
                            local.motion = std::move(motion);
                        }
                    }
                    if (local.valid()) {
                        foam.local = std::move(local);
                    }
                    if (foam.valid()) {
                        surface_response.foam = std::move(foam);
                    }
                }
                const auto selector_offset =
                    std::size_t(i) * selector_table.stride + selector_table.element->wire.at("selector");
                const auto selector = visibility_selection_available &&
                        selector_bytes.size() == std::uint64_t(count) * selector_table.stride
                    ? ff::zone::decode<std::int32_t>(selector_bytes.subspan(selector_offset, sizeof(std::int32_t)))
                    : -1;
                std::optional<ff::zone::View> configuration;
                const native::FeatureRecord *visibility_layout = nullptr;
                const auto report_input_failure = [&](std::string_view input, diagnostics::Failure &problem) {
                    if (!asset::isolatable_content_error(problem.code) &&
                        !problem.code.starts_with("dependency_index_") && problem.code != "unsupported_image_format") {
                        failure = std::move(problem);
                        return false;
                    }
                    scene.diagnostics.push_back({problem.code,
                        localization::Text(std::format("FF25 water profile {} {}: ", i, input)) + problem.message});
                    return true;
                };
                if (selector != -1) {
                    diagnostics::Failure configuration_failure;
                    if (!read_water_visibility(graph,
                            configurations,
                            visibility,
                            selector,
                            configuration,
                            visibility_layout,
                            configuration_failure)) {
                        if (!report_input_failure("WaterVis selection", configuration_failure)) {
                            return false;
                        }
                        configuration.reset();
                    }
                }
                if (configuration) {
                    const auto &visibility = visibility_layout->wire;
                    ff::ByteSpan fields;
                    if (!graph.bytes(*configuration, fields, failure)) {
                        return false;
                    }
                    if (profile.thin_film && profile.thin_film->enabled()) {
                        auto &film = *profile.thin_film;
                        diagnostics::Failure film_failure;
                        if (!typed_record_ref(graph,
                                *configuration,
                                153,
                                0xaecd1016,
                                references,
                                film.configuration,
                                film_failure)) {
                            if (!report_input_failure("thin-film configuration", film_failure)) {
                                return false;
                            }
                        } else if (film.configuration) {
                            // 原 MP 08a09c32 与 SP 0887b472 发布 WaterVis +0x1d8 的遮罩。
                            constexpr std::uint64_t white_key = 0x3c29eeff15212c37ull;
                            const auto slot = visibility.at("thin_film_mask");
                            film.code_image_selected = ff::zone::decode<std::uint64_t>(fields.subspan(slot, 8)) == 0;
                            const WaterVisibilityImageSource *code_image = nullptr;
                            std::uint32_t texture, packed;
                            if ((!film.code_image_selected ||
                                    profile_sources.codepost_image(white_key, code_image, film_failure)) &&
                                read_water_visibility_image(graph,
                                    *configuration,
                                    "thin_film_mask",
                                    references,
                                    extract,
                                    result.thin_film_masks,
                                    texture,
                                    packed,
                                    film_failure,
                                    stop,
                                    &profile_sources,
                                    code_image)) {
                                if (!film.code_image_selected || result.thin_film_masks[texture].constant_red() == 255) {
                                    film.texture = texture;
                                } else {
                                    film_failure = {"invalid_content", "FF25 thin-film code image is not white"};
                                }
                            }
                            if (!film.texture && !report_input_failure("thin-film mask", film_failure)) {
                                return false;
                            }
                        }
                    }
                    if (surface_response.foam && surface_response.foam->projected &&
                        surface_response.foam->projected->world_frequency) {
                        auto &projected = *surface_response.foam->projected;
                        diagnostics::Failure projected_failure;
                        if (!typed_record_ref(graph,
                                *configuration,
                                153,
                                0xaecd1016,
                                references,
                                projected.configuration,
                                projected_failure)) {
                            if (!report_input_failure("projected foam configuration", projected_failure)) {
                                return false;
                            }
                        } else if (projected.configuration) {
                            // 原 MP 08a09aff 和 SP 0887b33f 从 WaterVis +0x1b0 读取调制槽。
                            const auto slot = visibility.at("projected_foam_mask");
                            projected.image_declared = ff::zone::decode<std::uint64_t>(fields.subspan(slot, 8)) != 0;
                            std::uint32_t texture, packed;
                            if (projected.image_declared &&
                                read_water_visibility_image(graph,
                                    *configuration,
                                    "projected_foam_mask",
                                    references,
                                    extract,
                                    result.projected_foam_masks,
                                    texture,
                                    packed,
                                    projected_failure,
                                    stop,
                                    &profile_sources)) {
                                projected.texture = texture;
                            } else if (projected.image_declared &&
                                !report_input_failure("projected foam image", projected_failure)) {
                                return false;
                            }
                        }
                    }
                    if (surface_response.foam && surface_response.foam->local &&
                        (surface_response.foam->local->motion || surface_response.foam->local->detail)) {
                        auto &local = *surface_response.foam->local;
                        std::optional<asset::AssetRef> local_configuration;
                        diagnostics::Failure local_failure;
                        if (!typed_record_ref(graph,
                                *configuration,
                                153,
                                0xaecd1016,
                                references,
                                local_configuration,
                                local_failure)) {
                            if (!report_input_failure("local foam configuration", local_failure)) {
                                return false;
                            }
                        } else if (local_configuration) {
                            const auto bind_local_image = [&](std::string_view slot,
                                                              std::vector<asset::SceneWaterImage> &images,
                                                              asset::SceneWaterLocalFoamImage &binding,
                                                              std::uint64_t empty_slot_key,
                                                              std::uint32_t &packed,
                                                              std::string_view role) {
                                const auto image_slot = visibility.at(slot);
                                binding.declared = ff::zone::decode<std::uint64_t>(fields.subspan(image_slot, 8)) != 0;
                                binding.code_image_selected = !binding.declared;
                                const WaterVisibilityImageSource *code_image = nullptr;
                                if (binding.code_image_selected &&
                                    !profile_sources.codepost_image(empty_slot_key, code_image, local_failure)) {
                                    return report_input_failure(role, local_failure);
                                }
                                std::uint32_t texture;
                                if (!read_water_visibility_image(graph,
                                        *configuration,
                                        slot,
                                        references,
                                        extract,
                                        images,
                                        texture,
                                        packed,
                                        local_failure,
                                        stop,
                                        &profile_sources,
                                        code_image)) {
                                    return report_input_failure(role, local_failure);
                                }
                                binding.texture = texture;
                                return true;
                            };
                            if (local.motion) {
                                // MP %576、%619 与 SP %486、%524 取与浅水调制共用的主遮罩。
                                constexpr std::uint64_t black_key = 0x4a882744bc523875ull;
                                auto &motion = *local.motion;
                                motion.configuration = local_configuration;
                                std::uint32_t packed;
                                if (!bind_local_image("projected_foam_mask",
                                        result.projected_foam_masks,
                                        motion.animated_mask,
                                        black_key,
                                        packed,
                                        "local foam mask") ||
                                    !bind_local_image("local_foam_direction",
                                        result.local_foam_images,
                                        motion.direction,
                                        black_key,
                                        packed,
                                        "local foam direction")) {
                                    return false;
                                }
                            }
                            if (local.detail) {
                                // MP 0877a627 与 SP 0887b3a7 取细节槽，空槽绑定代码图并清零剖面解码系数。
                                constexpr std::uint64_t identity_packed_key = 0x5c2d1c3e952cb190ull;
                                auto &detail = *local.detail;
                                detail.configuration = local_configuration;
                                std::uint32_t packed;
                                if (!bind_local_image("local_foam_detail",
                                        result.local_foam_images,
                                        detail.image,
                                        identity_packed_key,
                                        packed,
                                        "local foam detail")) {
                                    return false;
                                }
                                if (detail.image.texture) {
                                    const auto channels = detail.image.code_image_selected ? 0u : packed;
                                    constexpr float inverse_byte = 1.0f / 255.0f;
                                    detail.red_scale_bias_slope = {float(channels & 255u) * inverse_byte,
                                        float((channels >> 8) & 255u) * inverse_byte,
                                        float((channels >> 16) & 255u) * inverse_byte};
                                }
                            }
                        }
                    }
                    // MP 0877a539 和 SP 0887b2ac 用同一对 WaterVis 门控字节发布法线句柄。
                    if (fields[visibility.at("moving_normal_gate_d8")] != 0 ||
                        fields[visibility.at("moving_normal_gate_e5")] == 1) {
                        diagnostics::Failure normal_failure;
                        std::optional<asset::AssetRef> configuration_ref;
                        if (!typed_record_ref(graph,
                                *configuration,
                                153,
                                0xaecd1016,
                                references,
                                configuration_ref,
                                normal_failure)) {
                            if (!report_input_failure("moving normal configuration", normal_failure)) {
                                return false;
                            }
                        } else if (configuration_ref) {
                            // MP %478–491、%1154–1191 与 SP %396–409 对应同一套已核验系数。
                            asset::SceneWaterMovingNormal normal{std::move(*configuration_ref),
                                {},
                                channel("normal_world_frequency"),
                                {channel("normal_uv_x"), channel("normal_uv_y")},
                                {channel("normal_velocity_scale"), channel("normal_velocity_bias")},
                                channel("normal_speed_multiplier"),
                                channel("normal_cell_frequency"),
                                channel("normal_cell_uv_scale"),
                                channel("normal_flow_mip_floor")};
                            const auto image_slot = visibility.at("moving_normal_map");
                            normal.image_declared = ff::zone::decode<std::uint64_t>(fields.subspan(image_slot, 8)) != 0;
                            if (normal.valid()) {
                                std::uint32_t texture, packed;
                                if (normal.image_declared &&
                                    read_water_visibility_image(graph,
                                        *configuration,
                                        "moving_normal_map",
                                        references,
                                        extract,
                                        result.moving_normals,
                                        texture,
                                        packed,
                                        normal_failure,
                                        stop,
                                        &profile_sources)) {
                                    normal.texture = texture;
                                    normal.slope_scale = float((packed >> 16) & 255u) / 255.0f;
                                } else if (normal.image_declared &&
                                    !report_input_failure("moving normal image", normal_failure)) {
                                    return false;
                                }
                                profile.moving_normal = std::move(normal);
                            } else {
                                scene.diagnostics.push_back({"invalid_content",
                                    std::format("FF25 water profile {} has invalid moving normal coefficients", i)});
                            }
                        }
                    }
                }
                if (surface_response.valid()) {
                    if (surface_response.textured && visibility_selection_available) {
                        diagnostics::Failure color_failure;
                        if (!read_water_surface_color(graph,
                                configuration,
                                references,
                                extract,
                                surface_response,
                                result,
                                color_failure,
                                stop) &&
                            !report_input_failure("color image", color_failure)) {
                            return false;
                        }
                    }
                    profile.surface_response = std::move(surface_response);
                }
                // MP 与 SP 原 cs_water_tile_process_verts 独立从 +100 读取 28 B 波分量。
                const auto wave_count =
                    ff::zone::decode<std::uint32_t>(row.subspan(wire.at("wave_count"), sizeof(std::uint32_t)));
                const auto &wave_field = *native_profile->child("waves");
                if (wave_count <= *wave_field.fixed_count) {
                    std::vector<asset::SceneWaterWave> waves;
                    waves.reserve(wave_count);
                    for (std::uint32_t wave_index = 0; wave_index < wave_count; ++wave_index) {
                        const auto wave =
                            row.subspan(wave_field.offset + wave_index * wave_field.stride, wave_field.stride);
                        const auto &fields = wave_field.element->wire;
                        waves.push_back({f32(wave, fields, "wave_number"),
                            f32(wave, fields, "amplitude"),
                            f32(wave, fields, "angular_speed"),
                            f32(wave, fields, "horizontal_strength"),
                            {f32(wave, fields, "direction_x"), f32(wave, fields, "direction_y")},
                            f32(wave, fields, "phase")});
                    }
                    if (std::ranges::all_of(waves, &asset::SceneWaterWave::valid)) {
                        float amplitude = 0.0f;
                        for (const auto &wave : waves) {
                            amplitude += wave.amplitude;
                        }
                        // 原 MP %757–775 和 SP %692–710 用总幅度切换 cb5[20] 的两条衰减曲线。
                        // MP 08a114ba、08a114ef 和 SP 08882822、08882857 写入普通视图的系数。
                        if (!waves.empty() && std::isfinite(amplitude)) {
                            const float end = amplitude > 30.0f ? 65536.0f : 5800.0f;
                            const asset::SceneWaterWaveResponse response{{end * 0.9f, end},
                                channel("wave_response"),
                                enabled(surface_flags, "vertex_foam_mask")};
                            if (response.valid()) {
                                profile.wave_response = response;
                            }
                        }
                        profile.waves = std::move(waves);
                    }
                }
                result.profiles.push_back(std::move(profile));
            }
            output = std::move(result);
            return true;
        }

        /** @brief 水系统使用的安装分区代码图像及发布前需复核的物理来源。 */
        struct WorldWaterCodeImage {
            std::shared_ptr<const ff::PackageGraph> graph;
            asset::AssetRef source;
            std::optional<std::uint32_t> index;
        };
        /** @brief 水体的独立代码图与配置跨包引用，发布时复核物理来源。 */
        struct WorldWaterImageSources {
            std::array<WorldWaterCodeImage, 10> code_images;
            std::map<std::uint64_t, WaterVisibilityImageSource> profile_images;
        };

        /** @brief 读取已核验水块及其显式纹理或原生代码图像绑定。 */
        bool read_world_water(ff::PackageRequest &request,
            const ff::PackageGraph &graph,
            ff::zone::View header,
            const asset::AssetRef &world_source,
            const catalog::IReferences &references,
            const native::StreamReader &extract,
            const ff::PackageGraph *collision_graph,
            ff::zone::View collision,
            asset::SourceGeometryPreview &preview,
            WorldWaterImageSources &image_sources,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using ff::zone::View;
            std::optional<View> world, water;
            if (!native::resolve_world_body(graph, header, world, failure)) {
                return false;
            }
            if (!world) {
                return true;
            }
            native::WorldSourceLayout layout;
            if (!native::world_source_layout(graph, *world, layout, failure) ||
                !graph.asset_field(*world, layout.water_system->offset, layout.water_system->kind, water, failure)) {
                return false;
            }
            if (!water) {
                return true;
            }
            const auto *water_layouts = graph.model_layouts(*water, failure);
            if (!water_layouts) {
                return false;
            }
            const auto *grid_field = water_layouts->features.water_scene_grid(water->size);
            if (!grid_field) {
                failure = {"unsupported_layout", "FF25 watersystem grid differs from the verified MP and SP layouts"};
                return false;
            }
            ff::ByteSpan fields;
            if (!graph.bytes(*water, fields, failure)) {
                return false;
            }
            const auto &grid_layout = *grid_field->element;
            const auto &grid_wire = grid_layout.wire;
            const auto grid = fields.subspan(grid_field->offset, grid_wire.size);
            const auto &provider_table = *grid_layout.child("providers");
            const auto &tile_table = *grid_layout.child("grid_tile_records");
            const auto &shader_table = *grid_layout.child("grid_tile_shader_records");
            const auto &cell_table = *grid_layout.child("grid_record_indices");
            const auto &shore_table = *grid_layout.child("shore_segments");
            const auto &shared_table = *grid_layout.child("shared_images");
            const auto &tile_layout = *tile_table.element;
            const auto &shader_layout = *shader_table.element;
            const auto *shader_prefix = shader_layout.child("common");
            const auto &shader_common = shader_prefix ? *shader_prefix->element : shader_layout;
            const auto &shader_wire = shader_common.wire;
            const auto &tile_wire = tile_layout.wire;
            const auto &provider_images = *provider_table.element->child("images");
            const auto missing_selector = static_cast<std::uint16_t>(tile_layout.constants.at("default_selector"));
            const auto shared_selector_mask =
                static_cast<std::uint16_t>(tile_layout.constants.at("shared_selector_mask"));
            const auto image_index_mask = static_cast<std::uint16_t>(tile_layout.constants.at("image_index_mask"));
            const auto black_optical_selector =
                static_cast<std::uint16_t>(tile_layout.constants.at("black_optical_selector"));
            const auto &image_row = *shared_table.element;
            const auto &image_slot = *image_row.child("image");
            const auto u32 = [](ff::ByteSpan row, std::size_t at) {
                return ff::zone::decode<std::uint32_t>(row.subspan(at, 4));
            };
            const auto u16 = [](ff::ByteSpan row, std::size_t at) {
                return ff::zone::decode<std::uint16_t>(row.subspan(at, 2));
            };
            const auto f32 = [](ff::ByteSpan row, std::size_t at) {
                return ff::zone::decode<float>(row.subspan(at, 4));
            };
            const auto count = u32(grid, tile_table.count_offset);
            if (!count) {
                return true;
            }
            const auto provider_count = u32(grid, provider_table.count_offset);
            const auto grid_width = u32(grid, grid_wire.at("grid_width")),
                       grid_height = u32(grid, grid_wire.at("grid_height"));
            const auto gpu_stride = shader_table.stride;
            std::optional<View> providers, shared_images;
            ff::ByteSpan tiles, gpu, grid_table;
            const auto table = [&](const native::FeatureField &field, std::size_t entries, ff::ByteSpan &output) {
                std::optional<View> view;
                if (!graph.resolve(*water, grid_field->offset + field.offset, view, failure)) {
                    return false;
                }
                if (!view || view->size != entries * field.stride) {
                    failure = {"invalid_content", "FF25 watersystem array differs from its original count"};
                    return false;
                }
                return graph.bytes(*view, output, failure);
            };
            if (!grid_width || !grid_height || std::uint64_t(grid_width) * grid_height > UINT32_MAX) {
                failure = {"invalid_content", "FF25 watersystem has invalid grid dimensions"};
                return false;
            }
            const auto cells = std::size_t(grid_width) * grid_height;
            if (!graph.resolve(*water, grid_field->offset + provider_table.offset, providers, failure) ||
                !graph.resolve(*water, grid_field->offset + shared_table.offset, shared_images, failure) ||
                !table(tile_table, count, tiles) || !table(shader_table, count, gpu) ||
                !table(cell_table, cells + cell_table.count_bias, grid_table)) {
                return false;
            }
            if (!providers || providers->size != std::size_t(provider_count) * provider_table.stride) {
                failure = {"invalid_content", "FF25 watersystem provider table differs from its count"};
                return false;
            }

            asset::SceneWater result;
            // MP 0x8a0dcfd / SP 0x887f168 从同一个源尺寸构造高度图的四像素边界。
            // 结果发布到 prepare-vertices MP b3[487].zw / SP b3[486].zw。
            result.tile_size = f32(grid, grid_wire.at("tile_size"));
            // MP 08a0f04f、SP 08880471：按原 WaterSystem 流速值乘默认系数 1.0。
            const auto flow_velocity = f32(grid, grid_wire.at("flow_velocity"));
            if (std::isfinite(flow_velocity)) {
                result.flow_velocity_scale = flow_velocity;
            }
            const auto texture_size = u32(grid, grid_wire.at("texture_size"));
            if (!std::isfinite(result.tile_size) || result.tile_size <= 0 || texture_size <= 8) {
                failure = {"invalid_content", "FF25 watersystem has invalid native tile or texture dimensions"};
                return false;
            }
            result.texture_extent = texture_size;
            if (result.flow_velocity_scale) {
                // MP 08a11507/08a11c92, SP 0888286f/08882ff0：普通视图默认从 200 的 0.75 处淡出。
                // 依赖另一张流向图的 MP 水块由本格式单独标明，普通路径不代替它。
                result.moving_normal_distance = asset::Vec2{150.0f, 200.0f};
            }
            const float border = 4.0f / float(texture_size);
            const float texel = 1.0f / float(texture_size - 8);
            result.height_uv = {1.0f - 2.0f * border, (0.5f * texel - border * texel) + border};
            const auto shore_segment_count = u32(grid, shore_table.count_offset);
            if (shore_segment_count != 0) {
                // MP 08a19102 / SP 0888a421 绑定 t13，原序列化分别使用 +168 和 +160。
                ff::ByteSpan shore_segments;
                if (!table(shore_table, shore_segment_count, shore_segments)) {
                    if (!asset::isolatable_content_error(failure.code)) {
                        return false;
                    }
                    preview.scene.diagnostics.push_back({std::move(failure.code),
                        localization::Text("FF25 water shoreline: ") + failure.message});
                    failure = {};
                } else {
                    asset::SceneWaterWaveShore shore;
                    // MP 08a23b68 / SP 08894e28 注册起距和宽度各 256，普通视图据此写 cb5[22].xy。
                    shore.fade_distance = {256.0f, 512.0f};
                    shore.segments.reserve(shore_segment_count);
                    const auto &shore_wire = shore_table.element->wire;
                    for (std::size_t at = 0; at < shore_segments.size(); at += shore_table.stride) {
                        const auto row = shore_segments.subspan(at, shore_table.stride);
                        const std::array segment{f32(row, shore_wire.at("x_a")),
                            f32(row, shore_wire.at("y_a")),
                            f32(row, shore_wire.at("x_b")),
                            f32(row, shore_wire.at("y_b"))};
                        if (!std::ranges::all_of(segment, [](float coordinate) {
                                return std::isfinite(coordinate);
                            })) {
                            preview.scene.diagnostics.push_back({"invalid_content",
                                "FF25 water shoreline contains a non-finite segment endpoint"});
                            break;
                        }
                        shore.segments.push_back(segment);
                    }
                    if (shore.segments.size() == shore_segment_count) {
                        result.wave_shore = std::move(shore);
                    }
                }
            }
            std::optional<asset::AssetRef> water_ref;
            if (!typed_record_ref(graph, *water, 142, 0x3a37dc51, references, water_ref, failure)) {
                return false;
            }
            result.source = std::move(*water_ref);
            std::optional<View> optical_pool;
            std::optional<asset::SceneWaterOptics> optics;
            WorldWaterImageSources bindings;
            if (collision_graph && texture_size > 32) {
                if (!graph.resolve(*water,
                        grid_field->offset + grid_layout.child("optical_images")->offset,
                        optical_pool,
                        failure)) {
                    return false;
                }
                diagnostics::Failure optical_failure;
                WaterVisibilityImageSources profile_sources{request, world_source, references, bindings.profile_images};
                if (!read_water_optical_profiles(*collision_graph,
                        collision,
                        references,
                        extract,
                        profile_sources,
                        preview.scene,
                        optics,
                        optical_failure,
                        stop)) {
                    if (!asset::isolatable_content_error(optical_failure.code) &&
                        !optical_failure.code.starts_with("dependency_index_")) {
                        failure = std::move(optical_failure);
                        return false;
                    }
                    preview.scene.diagnostics.push_back({optical_failure.code,
                        localization::Text("FF25 map water optical profiles: ") + optical_failure.message});
                }
                if (optics) {
                    const auto offset = 16.0f / float(texture_size);
                    const auto texel = 1.0f / float(texture_size - 32);
                    // MP 08a0dc98–08a0dcf3，SP 对应写入：光学分层用 16 个边界 texel。
                    optics->mask_uv = {1.0f - 2.0f * offset, (0.5f - offset) * texel + offset};
                }
            }
            std::map<std::string, std::uint32_t> mask_indices, height_indices, optical_indices, flow_indices,
                depth_indices;
            std::optional<diagnostics::Failure> first_flow_problem;
            std::size_t missing_flow = 0, alternate_flow = 0, invalid_shore_ranges = 0;
            std::vector<bool> rows(count);
            asset::ImageReadOptions image_options;
            image_options.mip = 0;
            image_options.native_mips = false;
            auto &defaults = bindings.code_images;
            const auto read_code_image = [&](WorldWaterCodeImage &binding,
                                             bool white,
                                             std::vector<asset::SceneWaterImage> &output,
                                             std::uint32_t &image_index) {
                if (!binding.index) {
                    // MP 083d04c5–04f3 / 083d062d–065b；SP 0824ea05–ea33 / 0824eb6d–eb9b。
                    const auto key = white ? 0x0ffbb5bb6d91ec75ull : 0x23ca62203afc4067ull;
                    View image;
                    native::ImageInput input;
                    asset::SceneWaterImage pixels;
                    if (!open_map_codepost_image(
                            request, references, world_source, key, binding.graph, image, binding.source, failure) ||
                        !native::image_input(*binding.graph, image, input, failure, stop) ||
                        !native::read_image(input, image_options, extract, pixels.image, failure, stop)) {
                        return false;
                    }
                    if (pixels.constant_red() != (white ? 255 : 0)) {
                        failure = {
                            "invalid_content", "FF25 water code image differs from its original constant layout"};
                        return false;
                    }
                    pixels.source = binding.source;
                    binding.index = static_cast<std::uint32_t>(output.size());
                    output.push_back(std::move(pixels));
                }
                image_index = *binding.index;
                return true;
            };
            for (std::size_t cell = 0; cell < cells; ++cell) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto index = u32(grid_table, cell * cell_table.stride + cell_table.element->wire.at("index"));
                if (index == grid_layout.constants.at("empty_cell")) {
                    continue;
                }
                if (index >= count || rows[index]) {
                    failure = {"invalid_content", "FF25 watersystem grid contains an invalid or repeated water row"};
                    return false;
                }
                rows[index] = true;
                const auto tile = tiles.subspan(std::size_t(index) * tile_table.stride, tile_table.stride);
                const auto shader_row = gpu.subspan(std::size_t(index) * gpu_stride, gpu_stride);
                const auto shader =
                    shader_prefix ? shader_row.subspan(shader_prefix->offset, shader_wire.size) : shader_row;
                const auto x = f32(shader, shader_wire.at("origin_x")), y = f32(shader, shader_wire.at("origin_y"));
                if (x != f32(grid, grid_wire.at("origin_x")) + float(cell % grid_width) * result.tile_size ||
                    y != f32(grid, grid_wire.at("origin_y")) + float(cell / grid_width) * result.tile_size) {
                    failure = {"unsupported_layout", "FF25 water tile coordinates differ from the original grid"};
                    return false;
                }
                // Tile48 的独立索引由 MP 08a0922b–08a092c1 / SP 0887aa7b–0887ab0d 写成采样句柄。
                // FFFF 选原代码图，符号位选共享表，其余的最低十二位选 provider 图像。
                const auto mask_selector = u16(tile, tile_wire.at("mask_selector")),
                           height_selector = u16(tile, tile_wire.at("height_selector"));
                const auto height_scale = f32(shader, shader_wire.at("height_scale")),
                           height_bias = f32(shader, shader_wire.at("height_bias"));
                const auto provider_index = u16(tile, tile_wire.at("provider"));
                if (provider_index >= provider_count || !std::isfinite(height_scale) || !std::isfinite(height_bias)) {
                    failure = {"invalid_content", "FF25 water tile has an invalid provider or height range"};
                    return false;
                }
                std::optional<View> images;
                if (!graph.resolve(*providers,
                        std::size_t(provider_index) * provider_table.stride + provider_images.offset,
                        images,
                        failure)) {
                    return false;
                }
                const auto read_tile_image = [&](std::optional<View> pool,
                                                 std::uint16_t selector,
                                                 float layer,
                                                 std::uint32_t mip,
                                                 std::optional<std::uint32_t> format,
                                                 std::vector<asset::SceneWaterImage> &output,
                                                 std::map<std::string, std::uint32_t> &indices,
                                                 std::uint32_t &image_index) {
                    std::optional<View> image;
                    const auto slot = std::size_t(selector) * image_row.wire.size + image_slot.offset;
                    if (pool && slot < pool->size && !graph.asset_field(*pool, slot, image_slot.kind, image, failure)) {
                        return false;
                    }
                    if (!image) {
                        failure = {"missing_dependency", "FF25 water texture selector has no bound image"};
                        return false;
                    }
                    std::optional<asset::AssetRef> image_ref;
                    if (!typed_record_ref(graph, *image, image_slot.kind, 0xb35135fa, references, image_ref, failure)) {
                        return false;
                    }
                    auto entry = indices.find(image_ref->asset_id);
                    if (entry == indices.end()) {
                        native::ImageInput input;
                        asset::ImageData pixels;
                        auto selected_image_options = image_options;
                        selected_image_options.mip = mip;
                        selected_image_options.native_mips = !format || format == 83;
                        if (!native::image_input(graph, *image, input, failure, stop) ||
                            !native::read_image(input, selected_image_options, extract, pixels, failure, stop)) {
                            if (failure.code == "unsupported_image_format") {
                                failure.message = localization::Text(std::format("FF25 water image {}: ",
                                                      image_ref->native_key.value_or(image_ref->asset_id))) +
                                    failure.message;
                            }
                            return false;
                        }
                        const bool valid_image = format
                            ? pixels.dxgi_format == *format && !pixels.srgb && pixels.selected_mip == mip &&
                                (pixels.dimension == asset::ImageDimension::d2 ||
                                    pixels.dimension == asset::ImageDimension::d2_array) &&
                                (format != 83 || pixels.dimension == asset::ImageDimension::d2_array) &&
                                !pixels.native_payload().empty()
                            : asset::SceneWater::valid_depth_image(pixels);
                        if (!valid_image) {
                            failure = {"unsupported_layout", "FF25 water texture differs from its native input layout"};
                            return false;
                        }
                        entry = indices.emplace(image_ref->asset_id, static_cast<std::uint32_t>(output.size())).first;
                        output.push_back({std::move(*image_ref), std::move(pixels)});
                    }
                    if (!std::isfinite(layer) || layer < 0 || layer != std::floor(layer) ||
                        layer >= output[entry->second].image.array_layers) {
                        failure = {"invalid_content", "FF25 water tile references a missing image layer"};
                        return false;
                    }
                    image_index = entry->second;
                    return true;
                };
                asset::SceneWaterTile water_tile;
                water_tile.origin = {x, y, height_bias};
                // 两侧 cs_water_tile_process_verts 从 t4 水块行 +176/+180 取 t13 区间。
                const auto shore_count = u32(shader, shader_wire.at("shore_count"));
                if (shore_count != 0 && result.wave_shore) {
                    const auto shore_first = u32(shader, shader_wire.at("shore_first"));
                    if (std::uint64_t(shore_first) + shore_count <= shore_segment_count) {
                        water_tile.wave_shore = asset::SceneWaterShoreRange{shore_first, shore_count};
                    } else {
                        ++invalid_shore_ranges;
                    }
                }
                const auto tile_pool = [&](std::uint16_t selector) {
                    return (selector & shared_selector_mask) != 0 ? shared_images : images;
                };
                if (mask_selector == missing_selector) {
                    if (!read_code_image(defaults[0], true, result.masks, water_tile.mask)) {
                        return false;
                    }
                } else {
                    const float layer = f32(shader, shader_wire.at("mask_layer"));
                    if (!read_tile_image(tile_pool(mask_selector),
                            mask_selector & image_index_mask,
                            layer,
                            0,
                            80,
                            result.masks,
                            mask_indices,
                            water_tile.mask)) {
                        return false;
                    }
                    water_tile.layer = static_cast<std::uint32_t>(layer);
                }
                if (height_scale != 0) {
                    asset::SceneWaterHeight height;
                    if (height_selector == missing_selector) {
                        if (!read_code_image(defaults[1], false, result.height_maps, height.image)) {
                            return false;
                        }
                    } else {
                        const float layer = f32(shader, shader_wire.at("height_layer"));
                        if (!read_tile_image(tile_pool(height_selector),
                                height_selector & image_index_mask,
                                layer,
                                0,
                                56,
                                result.height_maps,
                                height_indices,
                                height.image)) {
                            return false;
                        }
                        height.layer = static_cast<std::uint32_t>(layer);
                    }
                    height.scale = height_scale;
                    water_tile.height = height;
                }
                // MP 08a0930e–9353 / SP 0887ab58–ab9b 绑定基态流向图。
                // 两份水 PS 的数组层来自 GfxWaterTile +160，FFFF 使用与高度分支相同的原代码图。
                const auto flow_selector = u16(tile, tile_wire.at("flow_selector"));
                const auto flow_layer = f32(shader, shader_wire.at("flow_layer"));
                asset::SceneWaterFlow flow;
                const auto alternate_flow_field = shader_layout.wire.fields.find("alternate_flow");
                flow.uses_alternate = alternate_flow_field != shader_layout.wire.fields.end() &&
                    f32(shader_row, alternate_flow_field->second.offset) > 0;
                const bool flow_ready = flow_selector == missing_selector
                    ? read_code_image(defaults[6], false, result.flow_maps, flow.image)
                    : read_tile_image(tile_pool(flow_selector),
                          flow_selector & image_index_mask,
                          flow_layer,
                          0,
                          83,
                          result.flow_maps,
                          flow_indices,
                          flow.image);
                if (flow_ready) {
                    flow.layer = flow_selector == missing_selector ? 0u : static_cast<std::uint32_t>(flow_layer);
                    water_tile.flow = flow;
                } else {
                    if (!asset::isolatable_content_error(failure.code) && failure.code != "unsupported_image_format" &&
                        !failure.code.starts_with("dependency_index_")) {
                        return false;
                    }
                    ++missing_flow;
                    if (!first_flow_problem) {
                        first_flow_problem = std::move(failure);
                    }
                    failure = {};
                }
                if (flow.uses_alternate) {
                    ++alternate_flow;
                }
                const auto read_tile_depth = [&](std::uint16_t selector,
                                                 float layer,
                                                 asset::Vec2 scale_bias,
                                                 asset::SceneWaterTileDepth &depth) {
                    depth.code_image = selector == missing_selector;
                    std::uint32_t image;
                    if (!std::isfinite(scale_bias[0]) || !std::isfinite(scale_bias[1])) {
                        failure = {"invalid_content", "FF25 native tile depth has non-finite red-channel coefficients"};
                    } else {
                        depth.scale_bias = scale_bias;
                        const bool bound = depth.code_image
                            ? read_code_image(defaults[7], false, result.depth_maps, image)
                            : read_tile_image(tile_pool(selector),
                                  selector & image_index_mask,
                                  layer,
                                  0,
                                  std::nullopt,
                                  result.depth_maps,
                                  depth_indices,
                                  image);
                        if (bound) {
                            depth.layer = depth.code_image ? 0u : static_cast<std::uint32_t>(layer);
                            depth.image = image;
                            return true;
                        }
                    }
                    if (!asset::isolatable_content_error(failure.code) && failure.code != "ambiguous_dependency" &&
                        failure.code != "unsupported_image_format" && !failure.code.starts_with("dependency_index_")) {
                        return false;
                    }
                    depth.diagnostic = asset::DataDiagnostic{std::move(failure.code), std::move(failure.message)};
                    failure = {};
                    return true;
                };
                // 原水块 +28/+30 是独立选择器。MP 08a09357–93e5 / SP 0887ab9f–ac29 写入相邻句柄。
                // 两侧原片段分别按 +164/+168 取层，再按 +132/+136 与 +140/+144 换算红通道。
                if (!read_tile_depth(u16(tile, tile_wire.at("depth_selector")),
                        f32(shader, shader_wire.at("depth_layer")),
                        {f32(shader, shader_wire.at("depth_scale")), f32(shader, shader_wire.at("depth_bias"))},
                        water_tile.depth.emplace()) ||
                    !read_tile_depth(u16(tile, tile_wire.at("thin_film_depth_selector")),
                        f32(shader, shader_wire.at("thin_film_depth_layer")),
                        {f32(shader, shader_wire.at("thin_film_depth_scale")),
                            f32(shader, shader_wire.at("thin_film_depth_bias"))},
                        water_tile.thin_film_depth.emplace())) {
                    return false;
                }
                if (optics) {
                    struct Selection {
                        std::uint16_t selector;
                        std::uint32_t profile;
                        float layer;
                        std::optional<View> pool;
                    };
                    std::vector<Selection> layers;
                    bool complete = true;
                    const auto &optical = shader_common;
                    const auto &profiles = *optical.child("optical_profiles");
                    const auto &image_layers = *optical.child("optical_layers");
                    const auto &selectors = *tile_layout.child("optical_selectors");
                    for (std::size_t lane = 0; lane < *profiles.fixed_count; ++lane) {
                        const auto raw_profile = u32(
                            shader, profiles.offset + lane * profiles.stride + profiles.element->wire.at("profile"));
                        if (raw_profile == optical.constants.at("missing_optical_profile")) {
                            continue;
                        }
                        const auto profile = raw_profile &
                            static_cast<std::uint32_t>(optical.constants.at("optical_profile_index_mask"));
                        const auto selector = u16(
                            tile, selectors.offset + lane * selectors.stride + selectors.element->wire.at("selector"));
                        const auto layer = f32(shader,
                            image_layers.offset + lane * image_layers.stride + image_layers.element->wire.at("layer"));
                        const auto pool = (selector & shared_selector_mask) ? shared_images : optical_pool;
                        if (profile >= optics->profiles.size() || !optics->profiles[profile].valid() ||
                            (selector != missing_selector && selector != black_optical_selector &&
                                (!pool ||
                                    std::size_t(selector & image_index_mask) * image_row.wire.size +
                                            image_slot.offset >=
                                        pool->size))) {
                            complete = false;
                            break;
                        }
                        layers.push_back({selector, profile, layer, pool});
                    }
                    if (complete) {
                        for (const auto &[selector, profile, layer, pool] : layers) {
                            std::uint32_t mask;
                            const bool code_image = selector == missing_selector || selector == black_optical_selector;
                            const bool white = selector == missing_selector;
                            // MP 08a093e9–08a0942b / SP 0887ac2d–0887ac6b 解析光学图像的两个代码分支。
                            // 原 PS 从 t55.1 +0/+32/+64 读取层、动态参数行和运行时图像句柄。
                            // 已核源图具有三级 mip，参考路径选原 LOD +3 的钳制级别 2。
                            const bool bound = code_image
                                ? read_code_image(defaults[white ? 2 : 3], white, optics->masks, mask)
                                : read_tile_image(pool,
                                      selector & image_index_mask,
                                      layer,
                                      2,
                                      80,
                                      optics->masks,
                                      optical_indices,
                                      mask);
                            if (!bound) {
                                if (!asset::isolatable_content_error(failure.code) &&
                                    failure.code != "unsupported_image_format") {
                                    return false;
                                }
                                preview.scene.diagnostics.push_back({failure.code,
                                    localization::Text("FF25 map water optical masks: ") + failure.message});
                                failure = {};
                                water_tile.optical_layers.clear();
                                for (auto &tile : result.tiles) {
                                    tile.optical_layers.clear();
                                    tile.wave_fade_distance.reset();
                                }
                                optics.reset();
                                defaults[2] = {};
                                defaults[3] = {};
                                break;
                            }
                            water_tile.optical_layers.push_back(
                                {profile, mask, code_image ? 0u : static_cast<std::uint32_t>(layer)});
                        }
                    }
                }
                if (optics && (shore_count == 0 || water_tile.wave_shore)) {
                    bool has_waves = false;
                    const bool source_ready =
                        std::ranges::all_of(water_tile.optical_layers, [&](const asset::SceneWaterOpticalLayer &layer) {
                        const auto &mask = optics->masks[layer.mask];
                        const auto constant = mask.constant_red();
                        if (constant == 0) {
                            return true;
                        }
                        const auto &profile = optics->profiles[layer.profile];
                        const auto &waves = profile.waves;
                        if (!waves) {
                            return false;
                        }
                        if (waves->empty()) {
                            return true;
                        }
                        has_waves = true;
                        const auto &image = mask.image;
                        // 全分辨率每边 16 个网格，原采样 LOD 为 log2(纹理宽 / 16)，在这里只会钳制到 mip 2。
                        return profile.wave_response &&
                            (constant ||
                                (image.width >= 64 && image.width == image.height && image.selected_mip == 2 &&
                                    image.mip_count == 3));
                    });
                    if (source_ready && has_waves) {
                        // MP 08a0df89／08a114ba 与 SP 0887f3fb／08882822 分别发布相同过渡范围。
                        constexpr float wave_end = 5800.f;
                        water_tile.wave_fade_distance = asset::Vec2{wave_end * .9f, wave_end};
                    }
                }
                result.tiles.push_back(std::move(water_tile));
            }
            if (std::ranges::find(rows, false) != rows.end()) {
                failure = {"invalid_content", "FF25 watersystem has an unplaced source row"};
                return false;
            }
            if (!result.tiles.empty()) {
                if (invalid_shore_ranges != 0) {
                    preview.scene.diagnostics.push_back({"invalid_content",
                        std::format("FF25 water shoreline ranges exceed the native segment table for {} tiles",
                            invalid_shore_ranges)});
                }
                if (first_flow_problem) {
                    preview.scene.diagnostics.push_back({first_flow_problem->code,
                        localization::Text(std::format(
                            "FF25 water flow unavailable for {} of {} tiles: ", missing_flow, result.tiles.size())) +
                            first_flow_problem->message});
                }
                if (alternate_flow) {
                    preview.scene.diagnostics.push_back({"unsupported_layout",
                        std::format("FF25 water uses an additional native flow for {} tiles", alternate_flow)});
                }
                const auto retain = [&](const asset::AssetRef &ref) {
                    if (std::ranges::find(preview.dependencies, ref) == preview.dependencies.end()) {
                        preview.dependencies.push_back(ref);
                    }
                };
                retain(result.source);
                for (const auto &mask : result.masks) {
                    retain(mask.source);
                }
                for (const auto &height : result.height_maps) {
                    retain(height.source);
                }
                for (const auto &flow : result.flow_maps) {
                    retain(flow.source);
                }
                for (const auto &depth : result.depth_maps) {
                    retain(depth.source);
                }
                if (optics && !optics->masks.empty()) {
                    const auto read_table = [&](WorldWaterCodeImage &binding,
                                                std::uint64_t key,
                                                bool (*valid)(const asset::SceneWaterImage &),
                                                std::optional<asset::SceneWaterImage> &table) {
                        View image;
                        native::ImageInput input;
                        asset::SceneWaterImage texture;
                        diagnostics::Failure table_failure;
                        if (open_map_codepost_image(request,
                                references,
                                world_source,
                                key,
                                binding.graph,
                                image,
                                binding.source,
                                table_failure) &&
                            native::image_input(*binding.graph, image, input, table_failure, stop) &&
                            native::read_image(input, image_options, extract, texture.image, table_failure, stop)) {
                            texture.source = binding.source;
                            if (valid(texture)) {
                                retain(texture.source);
                                table = std::move(texture);
                                return true;
                            }
                            table_failure = {
                                "unsupported_image_format", "FF25 water optical table has an unsupported layout"};
                        }
                        if (!asset::isolatable_content_error(table_failure.code) &&
                            !table_failure.code.starts_with("dependency_index_") &&
                            table_failure.code != "unsupported_image_format") {
                            failure = std::move(table_failure);
                            return false;
                        }
                        binding = {};
                        preview.scene.diagnostics.push_back({table_failure.code,
                            localization::Text(std::format("FF25 map water table {:016x}: ", key)) +
                                table_failure.message});
                        return true;
                    };
                    // t35.2 和 t106.2，hg_lut 在 MP 083d0831–0851 与 SP 0824ed71–ed91 独立注册。
                    if (!read_table(defaults[4],
                            0x7b69f2f477f6be11ull,
                            [](const asset::SceneWaterImage &table) {
                        return table.image.dxgi_format == 10 && asset::SceneWater::valid_environment_brdf(table);
                    },
                            optics->environment_brdf) ||
                        !read_table(
                            defaults[5], 0x02a3f0a532fde529ull, asset::SceneWater::valid_hg_phase, optics->hg_phase)) {
                        return false;
                    }
                    if (!optics->thin_film_masks.empty() &&
                        !read_table(defaults[9],
                            0x4d8094f355ea14beull,
                            asset::SceneWater::valid_thin_film_lut,
                            optics->thin_film_lut)) {
                        return false;
                    }
                    // 当前 MP 的 0855756d / 08787fa3 和 SP 的 0863153d / 08887b80 分别为 t7 发布同一原图。
                    if (optics->uses_local_foam_phase() &&
                        !read_table(defaults[8],
                            0x081aa6fb9e87c8a9ull,
                            asset::SceneWaterOptics::valid_local_foam_phase,
                            optics->local_foam_phase)) {
                        return false;
                    }
                    // MP 08788004 与 SP 08887be1 从同一 World 内嵌记录回读 Image14，供原 PS t8 使用。
                    auto &base_surface = optics->base_surface.emplace();
                    std::optional<View> base_image;
                    diagnostics::Failure base_problem;
                    const auto save_base_problem = [&] {
                        if (!asset::isolatable_content_error(base_problem.code) &&
                            base_problem.code != "unsupported_image_format" &&
                            !base_problem.code.starts_with("dependency_index_")) {
                            failure = std::move(base_problem);
                            return false;
                        }
                        base_surface.declared = true;
                        base_surface.diagnostic = asset::DataDiagnostic{base_problem.code, base_problem.message};
                        preview.scene.diagnostics.push_back({base_problem.code,
                            localization::Text("FF25 map water base surface: ") + base_problem.message});
                        return true;
                    };
                    if (!graph.asset_field(*world,
                            layout.water_base_image->offset,
                            layout.water_base_image->kind,
                            base_image,
                            base_problem)) {
                        if (!save_base_problem()) {
                            return false;
                        }
                    } else if (base_image) {
                        base_surface.declared = true;
                        std::optional<asset::AssetRef> image_ref;
                        native::ImageInput input;
                        asset::SceneWaterImage texture;
                        if (typed_record_ref(graph, *base_image, 14, 0xb35135fa, references, image_ref, base_problem) &&
                            native::image_input(graph, *base_image, input, base_problem, stop) &&
                            native::read_image(input, image_options, extract, texture.image, base_problem, stop)) {
                            texture.source = *image_ref;
                            if (asset::SceneWaterBaseSurface::valid_image(texture)) {
                                retain(texture.source);
                                base_surface.texture = std::move(texture);
                            } else {
                                base_problem = {"unsupported_image_format",
                                    "FF25 water base surface image has an unsupported layout"};
                            }
                        }
                        if (!base_surface.texture) {
                            if (image_ref) {
                                base_problem.message = localization::Text(std::format("Image {}: ",
                                                           image_ref->native_key.value_or(image_ref->asset_id))) +
                                    base_problem.message;
                            }
                            if (!save_base_problem()) {
                                return false;
                            }
                        }
                    }
                    retain(optics->source);
                    for (const auto &mask : optics->masks) {
                        retain(mask.source);
                    }
                    for (const auto &profile : optics->profiles) {
                        if (profile.surface_response && profile.surface_response->color_configuration) {
                            retain(*profile.surface_response->color_configuration);
                        }
                        if (profile.surface_response && profile.surface_response->foam &&
                            profile.surface_response->foam->projected &&
                            profile.surface_response->foam->projected->configuration) {
                            retain(*profile.surface_response->foam->projected->configuration);
                        }
                        if (profile.surface_response && profile.surface_response->foam &&
                            profile.surface_response->foam->local) {
                            const auto &local = *profile.surface_response->foam->local;
                            if (local.motion && local.motion->configuration) {
                                retain(*local.motion->configuration);
                            }
                            if (local.detail && local.detail->configuration) {
                                retain(*local.detail->configuration);
                            }
                        }
                        if (profile.moving_normal) {
                            retain(profile.moving_normal->configuration);
                        }
                        if (profile.thin_film && profile.thin_film->configuration) {
                            retain(*profile.thin_film->configuration);
                        }
                    }
                    for (const auto &texture : optics->surface_colors) {
                        retain(texture.source);
                    }
                    for (const auto &texture : optics->moving_normals) {
                        retain(texture.source);
                    }
                    for (const auto &texture : optics->projected_foam_masks) {
                        retain(texture.source);
                    }
                    for (const auto &texture : optics->local_foam_images) {
                        retain(texture.source);
                    }
                    for (const auto &texture : optics->thin_film_masks) {
                        retain(texture.source);
                    }
                    result.optics = std::move(optics);
                }
                preview.scene.water = std::move(result);
                image_sources = std::move(bindings);
            }
            return true;
        }

        /** @brief 读取已核验静止变换的 FF25 有界云的原始密度和光学参数。 */
        bool read_cloud_optical_inputs(const ff::PackageGraph &graph,
            ff::zone::View cloud,
            const native::FeatureRecord &layout,
            ff::ByteSpan fields,
            const catalog::IReferences &references,
            const native::StreamReader &extract,
            std::optional<asset::SceneCloudOptics> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto scalar = [&](std::string_view name) {
                return ff::zone::decode<float>(fields.subspan(layout.wire.at(name), 4));
            };
            const auto mode = ff::zone::decode<std::uint32_t>(fields.subspan(layout.wire.at("density_mode"), 4));
            // b3[60].z 选择密度算法。+0xac 发布到 b3[60].x，仅选择相函数的后续光照分支。
            if (mode > 1) {
                failure = {"unsupported_layout", "FF25 cloud uses an unhandled optical density mode"};
                return false;
            }
            asset::SceneCloudOptics result;
            result.color = {scalar("color_r"), scalar("color_g"), scalar("color_b")};
            // MP b3[54].w / SP 对应字段从 CloudVolume +0xa4 取得自遮挡倍率。
            // 调用方已核验位移向量与尺度的乘积为零、没有旋转或平铺，原 b3[66–68] 为恒等变换。
            const float occlusion_scale = scalar("occlusion_scale");
            if (std::isfinite(occlusion_scale) && occlusion_scale > 0) {
                result.ambient_occlusion_scale = occlusion_scale;
            }
            // MP 089fc7f2 / SP 0886df55 将原角向系数发布到云计算的 cb3[55].y。
            result.phase_anisotropy = scalar("phase_anisotropy");
            result.density = {scalar("density_0"),
                scalar("strength"),
                scalar("density_2"),
                std::clamp(
                    scalar("density_clamp"), mode == 1 ? 0.0001f : -std::numeric_limits<float>::max() / 2, 0.9999f)};
            result.noise = {scalar("noise_0"), scalar("noise_1"), scalar(mode == 1 ? "noise_linear" : "noise_legacy")};
            if (mode == 1) {
                // MP 89fc9c7 / SP 886e139 均调用 fmaxf(t, 43200)，随后发布 b3[61].xyz。
                // 固定预览源时间为零时使用原生下限，正负方向分量保留原值。
                const float magnitude = 43200.f * scalar("time_scale");
                result.linear_noise =
                    asset::SceneCloudLinearNoise{{magnitude * scalar("linear_noise_x") * (1.f / scalar("extent_x")),
                                                     magnitude * scalar("linear_noise_y") * (1.f / scalar("extent_y")),
                                                     magnitude * scalar("linear_noise_z") * (1.f / scalar("extent_z"))},
                        scalar("noise_blend")};
            }

            // MP 0x89fc738 及 SP 对应帧初始化读取 CloudVolume +8/+32；+16 是原剖面资源。
            // 原 `cs_volumetric_fog_clouds` 在 t4/t5/t2 分别消费这三个绑定。
            const auto inputs = {std::tuple{layout.child("type_map")->offset, &result.type_map},
                std::tuple{layout.child("profiles")->offset, &result.profiles},
                std::tuple{layout.child("noise_volume")->offset, &result.noise_volume}};
            asset::ImageReadOptions image_options;
            image_options.mip = 0;
            image_options.native_mips = false;
            for (const auto &[slot, input] : inputs) {
                std::optional<ff::zone::View> texture;
                if (!graph.asset_field(cloud, slot, 14, texture, failure)) {
                    return false;
                }
                if (!texture) {
                    failure = {"missing_dependency", "FF25 cloud does not bind all three density images"};
                    return false;
                }
                std::optional<asset::AssetRef> image_ref;
                if (!typed_record_ref(graph, *texture, 14, 0xb35135fa, references, image_ref, failure)) {
                    return false;
                }
                if (!image_ref) {
                    failure = {"dependency_unresolved", "Cloud density image has no unique frozen occurrence"};
                    return false;
                }
                native::ImageInput native_input;
                if (!native::image_input(graph, *texture, native_input, failure, stop) ||
                    !native::read_image(native_input, image_options, extract, input->image, failure, stop)) {
                    return false;
                }
                if (input->image.diagnostic) {
                    failure = {input->image.diagnostic->code, input->image.diagnostic->message};
                    return false;
                }
                input->source = std::move(*image_ref);
            }
            if (!result.valid()) {
                failure = {"unsupported_layout", "CloudVolume density inputs differ from the verified source layout"};
                return false;
            }
            output = std::move(result);
            return true;
        }

        /** @brief 冻结云和 World Lit 空间天气共用的 code_post_gfx 蓝噪声数组。 */
        bool read_map_blue_noise(ff::PackageRequest &request,
            const catalog::IReferences &references,
            const asset::AssetRef &world,
            const native::StreamReader &extract,
            std::shared_ptr<const ff::PackageGraph> &graph,
            asset::SceneCloudJitter &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            // MP 083d091b–3b / SP 0824ee5b–7b 注册同一原图键。
            // 云计算绑定 t9，MP 081b88cb–8f3 / SP 0803869b–6c3 则绑定前向 t40,space2。
            constexpr std::uint64_t blue_noise = 0x5a1b2c31bb3f5b2bull;
            ff::zone::View header;
            native::ImageInput input;
            asset::ImageReadOptions options;
            options.mip = 0;
            options.native_mips = false;
            auto &texture = output.texture;
            if (!open_map_codepost_image(
                    request, references, world, blue_noise, graph, header, texture.source, failure) ||
                !native::image_input(*graph, header, input, failure, stop) ||
                !native::read_image(input, options, extract, texture.image, failure, stop)) {
                return false;
            }
            if (texture.image.diagnostic) {
                failure = {texture.image.diagnostic->code, texture.image.diagnostic->message};
                return false;
            }
            if (!output.valid()) {
                failure = {"unsupported_layout", "FF25 map blue noise differs from the original R8 image array"};
                return false;
            }
            return true;
        }

        /** @brief 由原 4×4 相位表生成解析双瓣参数。MP 089fc802–089fc91a，SP 0886df65–0886e084。 */
        asset::Vec4 cloud_phase_coefficients(float anisotropy) {
            const float position = 50.f * std::pow(std::abs(anisotropy), 3.f);
            constexpr std::array<asset::Vec4, 4> columns{{
                {0.999f, 0.97f, 0.84f, 0.f},
                {0.63f, 0.51f, 0.30f, 0.f},
                {32.f, 17.f, 250.f, 250.f},
                {0.51f, 0.45f, 0.21f, 0.f},
            }};
            std::size_t index = 2;
            float factor = position / 1.5f;
            if (position >= 5.f) {
                index = 0;
                factor = (position - 5.f) / 45.f;
            } else if (position >= 1.5f) {
                index = 1;
                factor = (position - 1.5f) / 3.5f;
            }
            asset::Vec4 values;
            for (std::size_t lane = 0; lane < values.size(); ++lane) {
                values[lane] = columns[lane][index] * factor + columns[lane][index + 1] * (1.f - factor);
            }
            if (anisotropy < 0) {
                values[0] = -values[0];
                values[1] = -values[1];
            }
            return values;
        }

        /** @brief 仅在原云光学输入可用时冻结其模式 8 倍率及同安装区域的原 t3 图像。 */
        bool read_cloud_directional_reference(const ff::PackageGraph &parent,
            ff::zone::View header,
            ff::PackageRequest &request,
            const catalog::IReferences &references,
            const asset::AssetRef &source,
            const native::StreamReader &extract,
            std::shared_ptr<const ff::PackageGraph> &phase_graph,
            std::optional<asset::SceneCloudDirectLight> &output,
            std::optional<asset::SceneCloudGainField> &gain_field,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::optional<ff::zone::View> world;
            if (!native::resolve_world_body(parent, header, world, failure)) {
                return false;
            }
            if (!world) {
                return true;
            }
            native::WorldCloudGainReference reference;
            if (!native::read_reference_cloud_directional_gain(parent, *world, reference, failure)) {
                return false;
            }
            if (!reference.fallback_gain || (!reference.spatial && *reference.fallback_gain <= 0.f)) {
                return true;
            }
            std::optional<asset::SceneCloudGainField> spatial;
            if (reference.spatial &&
                !native::read_spatial_cloud_directional_gain(
                    parent, *world, source, *reference.fallback_gain, spatial.emplace(), failure, stop)) {
                return false;
            }
            // MP 083d0831–0851、SP 0824ed71–ed91 将同一 code 图绑定到云和水的 HG 输入。
            constexpr std::uint64_t hg_phase = 0x02a3f0a532fde529ull;
            std::shared_ptr<const ff::PackageGraph> image_graph;
            ff::zone::View image_view;
            native::ImageInput input;
            asset::ImageReadOptions options;
            options.mip = 0;
            options.native_mips = false;
            asset::SceneCloudDirectLight direct;
            auto &texture = direct.phase_table;
            if (!open_map_codepost_image(
                    request, references, source, hg_phase, image_graph, image_view, texture.source, failure) ||
                !native::image_input(*image_graph, image_view, input, failure, stop) ||
                !native::read_image(input, options, extract, texture.image, failure, stop)) {
                return false;
            }
            if (texture.image.diagnostic) {
                failure = {texture.image.diagnostic->code, texture.image.diagnostic->message};
                return false;
            }
            direct.configuration = source;
            direct.gain = *reference.fallback_gain;
            direct.jittered_shadow = true;
            if (!direct.valid()) {
                failure = {"unsupported_layout", "FF25 cloud directional source differs from the verified HG layout"};
                return false;
            }
            phase_graph = std::move(image_graph);
            output = std::move(direct);
            gain_field = std::move(spatial);
            return true;
        }

        /** @brief 取得原生 World 天气表。每一行的私有解释留给对应效果。 */
        bool world_weather_rows(const ff::PackageGraph &graph,
            ff::zone::View header,
            std::optional<ff::zone::View> &weather,
            std::uint32_t &count,
            const native::FeatureRecord *&layout,
            diagnostics::Failure &failure) {
            using ff::zone::View;
            std::optional<View> world;
            if (!native::resolve_world_body(graph, header, world, failure)) {
                return false;
            }
            if (!world) {
                return true;
            }
            native::WorldWeatherLayout source;
            if (!native::world_weather_layout(graph, *world, source, failure)) {
                return false;
            }
            layout = source.core->child("weather_rows")->element;
            return native::world_weather_rows(graph, *world, weather, count, failure);
        }

        /** @brief 从原天气状态读取降雨强度或曲线及其物理来源。
         * @note MP B553520 从 448 B 状态 +0xf8 选择曲线，SP B3CEC00 使用 440 B 状态 +0xf0。
         * @note 使用首通道及全通行选择掩码，保留已核验且无需额外变换的曲线。
         */
        bool read_surface_rain(const ff::PackageGraph &graph,
            ff::zone::View state,
            ff::ByteSpan configuration,
            const native::FeatureRecord &configuration_layout,
            const catalog::IReferences &references,
            asset::SceneWeatherRow &row,
            diagnostics::Failure &failure) {
            if (configuration[configuration_layout.wire.at("mode")] != 1) {
                return true;
            }
            ff::ByteSpan state_bytes;
            if (!graph.bytes(state, state_bytes, failure)) {
                return false;
            }
            const auto *state_layout = native::world_weather_state_layout(graph, state, failure);
            if (!state_layout) {
                return false;
            }
            if (!state_layout->constants.at("clock_available")) {
                return true;
            }
            const auto &descriptor = *state_layout->child("weather_descriptor");
            const auto &weather = *descriptor.element->child("weather");
            const auto legacy_gate = descriptor.offset + state_layout->constants.at("legacy_rain_gate_bias");
            if (ff::zone::decode<std::uint16_t>(
                    state_bytes.subspan(legacy_gate + descriptor.element->wire.at("primary_index"), 2)) != 0 ||
                ff::zone::decode<std::uint16_t>(state_bytes.subspan(legacy_gate + weather.count_offset, 2)) != 1) {
                return true;
            }
            std::optional<ff::zone::View> curves, curve;
            if (!graph.resolve(state, descriptor.offset + weather.offset, curves, failure)) {
                return false;
            }
            if (!curves) {
                return true;
            }
            const auto &weather_slot = *weather.element->child("weather");
            if (!graph.asset_field(*curves, weather_slot.offset, weather_slot.kind, curve, failure)) {
                return false;
            }
            if (!curve) {
                return true;
            }
            ff::ByteSpan curve_bytes;
            if (!graph.bytes(*curve, curve_bytes, failure)) {
                return false;
            }
            const auto *profile = graph.model_layouts(*curve, failure);
            if (!profile) {
                return false;
            }
            const auto *curve_layout = profile->features.root_for_extent(weather_slot.kind, curve_bytes.size());
            if (!curve_layout || !curve_layout->constants.contains("legacy_rain_curve")) {
                return true;
            }
            const auto &groups = *curve_layout->child("curve_groups");
            if (curve_bytes[curve_layout->wire.at("author_enabled")] !=
                    curve_layout->constants.at("author_enabled_value") ||
                curve_bytes[curve_layout->wire.at("mode")] != curve_layout->constants.at("legacy_rain_curve") ||
                curve_bytes[groups.offset + groups.element->wire.at("byte_0a")] != 0 ||
                curve_bytes[curve_layout->wire.at("rain_mask")] != curve_layout->constants.at("supported_rain_mask")) {
                return true;
            }
            std::vector<asset::SceneWeatherRainKnot> knots;
            using Interpolation = asset::SceneWeatherRainInterpolation;
            if (!native::read_world_precipitation_knots(graph, *curve, 0, Interpolation::cubic, knots, failure)) {
                return false;
            }
            if (knots.empty()) {
                return true;
            }
            // MP 08a32845 / SP 0889e8d0 在 WeatherState +0x29 置位时使用原常量 1。
            const float scale = state_bytes[state_layout->wire.at("curve_use_constant")] != 0
                ? 1.f
                : ff::zone::decode<float>(configuration.subspan(configuration_layout.wire.at("rain_scale"), 4));
            const bool constant = std::ranges::all_of(knots, [&](const asset::SceneWeatherRainKnot &knot) {
                return knot.interpolation != Interpolation::cubic && knot.value == knots.front().value;
            });
            const float first_strength = std::clamp(knots.front().value, 0.f, 1.f) * scale;
            if (!std::isfinite(scale) || scale < 0 || (constant ? first_strength > 1 : scale > 1)) {
                return true;
            }
            std::optional<asset::AssetRef> curve_ref;
            if (!typed_record_ref(graph, *curve, 256, 0x36404793, references, curve_ref, failure)) {
                return false;
            }
            if (!curve_ref) {
                failure = {"dependency_unresolved", "FF25 World rain input did not freeze its selected curve source"};
                return false;
            }
            if (constant) {
                row.constant_rain = asset::SceneWeatherRain{std::move(*curve_ref), first_strength};
            } else {
                row.rain_curve = asset::SceneWeatherRainCurve{std::move(*curve_ref), std::move(knots), scale};
            }
            return true;
        }

        /** @brief 按原作者标志冻结选定覆盖图组或公共图组。 */
        bool read_weather_layer_images(const ff::PackageGraph &graph,
            ff::zone::View layer,
            const native::FeatureRecord &layout,
            ff::ByteSpan fields,
            std::size_t group,
            const catalog::IReferences &references,
            asset::SceneWeatherLayerImages &result,
            std::array<std::optional<ff::zone::View>, 4> &image_headers,
            diagnostics::Failure &failure) {
            const auto start = native::world_weather_layer_image_slot(layout, fields, group);
            result.override_images = start == group;
            const auto &image_record = *layout.child(result.override_images ? "groups" : "common")->element;
            const std::array destinations{
                &result.colour_reflectance, &result.normal_surface, &result.coverage, &result.emission};
            for (std::size_t image_index = 0; image_index < destinations.size(); ++image_index) {
                const auto offset = start + image_record.child(native::world_weather_image_fields[image_index])->offset;
                auto &image = image_headers[image_index];
                if (!graph.asset_field(layer, offset, ff::zone::image_kind, image, failure)) {
                    return false;
                }
                auto &image_source = *destinations[image_index];
                if (image &&
                    !typed_record_ref(graph, *image, ff::zone::image_kind, 0xb35135fa, references, image_source, failure)) {
                    return false;
                }
                if (!image_source && ff::zone::decode<std::uint64_t>(fields.subspan(offset, 8)) != 0) {
                    failure = {"dependency_unresolved",
                        std::format("FF25 WeatherLayer image at {:#x} has no verified binding", offset)};
                    return false;
                }
            }
            return true;
        }

        /** @brief 按完整来源仅尝试一次，保留二维天气图的连续原生 mip 后缀。 */
        bool prepare_weather_texture(const ff::PackageGraph &graph,
            const asset::AssetRef &source,
            ff::zone::View header,
            const native::StreamReader &extract,
            std::vector<asset::AssetRef> &attempted,
            std::vector<asset::SceneImageSource> &textures,
            std::vector<asset::DataDiagnostic> &scene_diagnostics,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (std::ranges::find(attempted, source) != attempted.end()) {
                return true;
            }
            attempted.push_back(source);
            asset::SceneImageSource texture{.source = source};
            native::ImageInput input;
            diagnostics::Failure texture_failure;
            const asset::ImageReadOptions options;
            if (native::image_input(graph, header, input, texture_failure, stop) &&
                native::read_image(input, options, extract, texture.image, texture_failure, stop)) {
                if (asset::SceneWeather::valid_surface_layer_texture(texture)) {
                    textures.push_back(std::move(texture));
                    return true;
                }
                if (texture.image.diagnostic) {
                    const auto &diagnostic = *texture.image.diagnostic;
                    texture_failure = {diagnostic.code, diagnostic.message};
                } else {
                    texture_failure = {"unsupported_layout", "FF25 weather input has no verified native 2D mip payload"};
                }
            }
            if (!asset::isolatable_content_error(texture_failure.code) &&
                texture_failure.code != "unsupported_image_format") {
                failure = std::move(texture_failure);
                return false;
            }
            scene_diagnostics.push_back({texture_failure.code,
                localization::Text(std::format("FF25 World weather image {}: ", source.asset_id)) +
                    texture_failure.message});
            return true;
        }

        bool prepare_weather_layer_textures(const ff::PackageGraph &graph,
            const asset::SceneWeatherLayerImages &images,
            const std::array<std::optional<ff::zone::View>, 4> &headers,
            const native::StreamReader &extract,
            std::vector<asset::AssetRef> &attempted,
            std::vector<asset::SceneImageSource> &textures,
            std::vector<asset::DataDiagnostic> &scene_diagnostics,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto sources = images.image_sources();
            for (std::size_t i = 0; i < sources.size(); ++i) {
                const auto &source = *sources[i];
                if (source && !prepare_weather_texture(graph, *source, *headers[i], extract,
                        attempted, textures, scene_diagnostics, failure, stop)) {
                    return false;
                }
            }
            return true;
        }

        /** @brief 原天气覆盖映射将上下限换算为线性倍率和偏置。
         * @note 非有限输入保留在结果中，由调用方统一报告无效原参数。
         */
        asset::Vec2 weather_coverage_ramp(float minimum, float maximum, bool descending = false) {
            if (!std::isfinite(minimum) || !std::isfinite(maximum)) {
                return {minimum, maximum};
            }
            const auto upper = std::max(maximum, minimum + 0.0001f);
            const auto span = upper - minimum;
            if (!std::isfinite(span)) {
                return {span, 0.f};
            }
            const auto scale = 1.f / span;
            if (descending) {
                return {-scale, upper * scale};
            }
            return {scale, -minimum * scale};
        }

        /** @brief 按原选中图组解码实际着色的通道参数。
         * @note MP 085ad3e8–085ad632／SP 087fe96f–087febbe 的 R/G/B 字节都取自原 GfxImage +0x1c。
         */
        bool read_weather_spatial_sampling(const ff::PackageGraph &graph,
            const native::FeatureRecord &layout,
            ff::ByteSpan fields,
            std::size_t group,
            const asset::SceneWeatherLayerImages &images,
            const std::array<std::optional<ff::zone::View>, 4> &headers,
            asset::SceneWeatherSpatialSampling &output,
            diagnostics::Failure &failure) {
            const auto &image_record = *layout.child(images.override_images ? "groups" : "common");
            const auto start = images.override_images ? group : image_record.offset;
            const auto &sampling_fields = image_record.element->wire;
            const auto emission_scale_offset = start + sampling_fields.at("emission_scale");
            const auto colour_flags_offset = start + sampling_fields.at("colour_flags");
            const auto coverage_target_offset = start + sampling_fields.at("coverage_target");

            const auto image_remap = [&](ff::zone::View image, std::array<float, 3> &remap) {
                ff::ByteSpan header;
                if (!graph.bytes(image, header, failure)) {
                    return false;
                }
                const auto *image_layouts = graph.model_layouts(image, failure);
                if (!image_layouts) {
                    return false;
                }
                const auto channels = image_layouts->image.root.at("water_surface_channels");
                if (channels > header.size() || header.size() - channels < 4) {
                    failure = {"unsupported_layout", "FF25 WeatherLayer image has no original channel remap word"};
                    return false;
                }
                for (std::size_t channel = 0; channel < remap.size(); ++channel) {
                    remap[channel] = static_cast<float>(header[channels + channel]) / 255.f;
                }
                return true;
            };
            asset::SceneWeatherSpatialSampling sampling;
            std::array<float, 3> colour{};
            std::array<float, 3> normal{1.f, 0.f, 1.f};
            if ((headers[0] && !image_remap(*headers[0], colour)) ||
                (headers[1] && !image_remap(*headers[1], normal))) {
                return false;
            }
            sampling.reflectance = {colour[0], colour[1]};
            sampling.smoothness = {normal[0], normal[1]};
            sampling.normal_scale = normal[2];
            if (images.emission) {
                sampling.emission_scale = 2.f * ff::zone::decode<float>(fields.subspan(emission_scale_offset, 4));
            }
            const auto flag_mask = layout.constants.at("channel_flag_mask");
            sampling.emission_rgb = (fields[colour_flags_offset] & flag_mask) != 0;
            sampling.coverage_target = (fields[coverage_target_offset] & flag_mask) != 0;
            if (!sampling.valid()) {
                failure = {"invalid_content", "FF25 WeatherLayer has nonfinite spatial texture parameters"};
                return false;
            }
            output = sampling;
            return true;
        }

        /** @brief 读取空间层的世界投影、覆盖重映射和按表面分类选择的原参数。 */
        bool read_weather_spatial_weights(const native::FeatureRecord &layout,
            ff::ByteSpan fields,
            std::size_t group,
            bool classified,
            asset::SceneWeatherSpatialLayer &layer,
            diagnostics::Failure &failure) {
            const auto scalar = [&](std::size_t offset) {
                return ff::zone::decode<float>(fields.subspan(offset, 4));
            };
            const auto &common = *layout.child("common");
            const auto &group_fields = layout.child("groups")->element->wire;
            const auto size = scalar(group + group_fields.at("uv_size"));
            const auto coverage_minimum = scalar(common.offset + common.element->wire.at("coverage_minimum"));
            const auto coverage_maximum = scalar(common.offset + common.element->wire.at("coverage_maximum"));
            layer.world_uv_scale = size > 0x1p-23f ? 1.f / size : 1.f / 128.f;
            layer.coverage_transition_width = scalar(group + group_fields.at("transition_width"));
            layer.coverage_ramp = weather_coverage_ramp(coverage_minimum, coverage_maximum);
            if (classified) {
                // MP 085ad6bc / SP 087febe4 使用独立的 48 B 配置。原材质分类 2–10
                // 的标志为零时使用普通表面的第一项。
                const auto &categories = *layout.child("categories");
                const auto &category = categories.element->wire;
                for (std::size_t surface = 0; surface < *categories.fixed_count; ++surface) {
                    const auto row = categories.offset + surface * categories.stride;
                    const auto selected =
                        surface == 0 || fields[row + category.at("use_category")] != 0 ? row : categories.offset;
                    // MP 085adc15：扩展格式可令所选表面回到原中性指数 1。
                    const auto occlusion = category.fields.find("occlusion_enabled");
                    const bool neutral_occlusion =
                        occlusion != category.fields.end() && fields[selected + occlusion->second.offset] == 0;
                    const auto exponent = neutral_occlusion ? 1.f : scalar(selected + category.at("exponent"));
                    // MP 085adc52–085adcd2 / SP 087ff0f0–087ff170 发布同两段局部遮罩映射。
                    const auto slope = fields[selected + category.at("slope_enabled")] == 1
                        ? weather_coverage_ramp(scalar(selected + category.at("slope_minimum")),
                              scalar(selected + category.at("slope_maximum")))
                        : weather_coverage_ramp(1.f, 1.5f);
                    const auto smoothness = fields[selected + category.at("smoothness_enabled")] == 1
                        ? weather_coverage_ramp(scalar(selected + category.at("smoothness_minimum")),
                              scalar(selected + category.at("smoothness_maximum")),
                              fields[selected + category.at("invert_smoothness")] == 1)
                        : weather_coverage_ramp(-1.f, -0.5f);
                    layer.surface_weights.push_back({3.f * scalar(selected + category.at("smoothness")) - 1.f,
                        exponent,
                        asset::SceneWeatherLocalMaskRamps{slope, smoothness},
                        neutral_occlusion ? 1.f : 0.f});
                }
            } else {
                // MP 085ada2b：扩展空间图组另有光滑度作者开关。
                const auto enabled = group_fields.fields.find("smoothness_enabled");
                const auto exponent =
                    enabled != group_fields.fields.end() && fields[group + enabled->second.offset] == 0
                    ? 1.f
                    : scalar(group + group_fields.at("exponent"));
                layer.surface_weights.push_back(
                    {3.f * scalar(group + group_fields.at("smoothness")) - 1.f, exponent, std::nullopt});
            }
            if (!std::isfinite(size) || !std::isfinite(layer.coverage_transition_width) ||
                !std::ranges::all_of(layer.coverage_ramp, [](float value) { return std::isfinite(value); }) ||
                !std::ranges::all_of(layer.surface_weights, &asset::SceneWeatherSpatialSurface::valid)) {
                failure = {"invalid_content", "FF25 WeatherLayer has nonfinite spatial coverage parameters"};
                return false;
            }
            return true;
        }

        /** @brief 解析一个作者天气层在首组和 World Lit 空间层中的各次应用。 */
        bool prepare_world_weather_layer(const ff::PackageGraph &graph,
            ff::zone::View layer,
            std::uint32_t source_slot,
            const catalog::IReferences &references,
            const native::StreamReader &extract,
            asset::SceneWeatherRow &row,
            std::vector<asset::AssetRef> &attempted,
            std::vector<asset::SceneImageSource> &textures,
            std::vector<asset::DataDiagnostic> &scene_diagnostics,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using ff::zone::View;
            ff::ByteSpan fields;
            if (!graph.bytes(layer, fields, failure)) {
                return false;
            }
            const auto *layout = native::world_weather_layer_layout(graph, layer, failure);
            if (!layout || !layout->constants.at("surface_supported")) {
                failure = {"unsupported_layout", "FF25 WeatherLayer has no verified surface image layout"};
                return false;
            }
            std::optional<asset::AssetRef> source;
            if (!typed_record_ref(graph, layer, 372, 0xb5ca58fc, references, source, failure)) {
                return false;
            }
            if (!source) {
                failure = {"dependency_unresolved", "FF25 WeatherLayer has no verified source occurrence"};
                return false;
            }
            const auto diagnose = [&](diagnostics::Failure &reason, std::uint32_t slot) {
                if (!asset::isolatable_content_error(reason.code) && !reason.code.starts_with("dependency_index_")) {
                    failure = std::move(reason);
                    return false;
                }
                scene_diagnostics.push_back({reason.code,
                    localization::Text(std::format("FF25 World weather row {} frame slot {}: ", row.row, slot)) +
                        reason.message});
                return true;
            };
            const auto prepare_images = [&](std::size_t group,
                                            asset::SceneWeatherLayerImages &images,
                                            std::optional<asset::SceneWeatherSpatialSampling> *sampling,
                                            diagnostics::Failure &reason) {
                std::array<std::optional<View>, 4> headers;
                if (!read_weather_layer_images(
                        graph, layer, *layout, fields, group, references, images, headers, reason)) {
                    return false;
                }
                if (sampling &&
                    !read_weather_spatial_sampling(
                        graph, *layout, fields, group, images, headers, sampling->emplace(), reason)) {
                    return false;
                }
                return prepare_weather_layer_textures(
                    graph, images, headers, extract, attempted, textures, scene_diagnostics, reason, stop);
            };
            asset::SceneWeatherLayerImages primary{.slot = source_slot, .source = *source};
            diagnostics::Failure primary_failure;
            if (prepare_images(native::world_weather_layer_group(*layout, 0), primary, nullptr, primary_failure)) {
                row.surface_layer_images.push_back(std::move(primary));
            } else if (!diagnose(primary_failure, std::array{6u, 0u, 3u, 9u, 12u, 15u}[source_slot])) {
                return false;
            }

            for (const auto &route : native::world_weather_spatial_routes) {
                if (route.source_slot != source_slot) {
                    continue;
                }
                asset::SceneWeatherSpatialLayer spatial{.frame_slot = route.frame_slot,
                    .author_enabled = native::world_weather_layer_enabled(*layout, fields, route),
                    .images = {.slot = source_slot, .source = *source}};
                if (spatial.author_enabled) {
                    const auto group = native::world_weather_layer_group(*layout, route.group);
                    diagnostics::Failure spatial_failure;
                    if (!read_weather_spatial_weights(*layout,
                            fields,
                            group,
                            route.group == layout->constants.at("classified_group"),
                            spatial,
                            spatial_failure) ||
                        !prepare_images(group, spatial.images, &spatial.sampling, spatial_failure)) {
                        if (!diagnose(spatial_failure, spatial.frame_slot)) {
                            return false;
                        }
                        continue;
                    }
                }
                row.spatial_layers.push_back(std::move(spatial));
            }
            return true;
        }

        /** @brief 核验区域体的原投影图并与天气层共享原生图像载荷。 */
        bool prepare_weather_volume_projections(const ff::PackageGraph &graph,
            const native::FeatureRecord &layout,
            ff::zone::View rows,
            ff::ByteSpan row_bytes,
            const catalog::IReferences &references,
            const native::StreamReader &extract,
            asset::SceneWeatherRow &row,
            std::vector<asset::AssetRef> &attempted,
            std::vector<asset::SceneImageSource> &textures,
            std::vector<asset::DataDiagnostic> &scene_diagnostics,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto report = [&](diagnostics::Failure &source_failure, const std::string &context) {
                if (!asset::isolatable_content_error(source_failure.code) &&
                    !source_failure.code.starts_with("dependency_index_")) {
                    failure = std::move(source_failure);
                    return false;
                }
                scene_diagnostics.push_back({source_failure.code, localization::Text(context) + source_failure.message});
                return true;
            };
            for (const auto group : {native::WorldWeatherProjectionGroup::first,
                     native::WorldWeatherProjectionGroup::second}) {
                const bool first = group == native::WorldWeatherProjectionGroup::first;
                const auto label = first ? "first" : "second";
                native::WorldWeatherProjectionTable table;
                diagnostics::Failure table_failure;
                if (!native::read_world_weather_projection_table(graph,
                        layout,
                        rows,
                        std::size_t(row.row) * row_bytes.size(),
                        row_bytes,
                        group,
                        table,
                        table_failure)) {
                    if (!report(table_failure,
                            std::format("FF25 World weather row {} {} projection table: ", row.row, label))) {
                        return false;
                    }
                    continue;
                }
                for (std::size_t index = 0; index < row.spatial_volumes.size(); ++index) {
                    auto &input = row.spatial_volumes[index].classified_input;
                    if (!input || (!first && !input->secondary_projection)) {
                        continue;
                    }
                    const auto image_index = first
                        ? input->projection_image_index
                        : input->secondary_projection_image_index.value_or(table.absent_index);
                    if (image_index == table.absent_index) {
                        continue;
                    }
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    auto &slot_empty = first ? input->projection_slot_empty : input->secondary_projection->slot_empty;
                    auto &reference = first ? input->projection_image : input->secondary_projection->image;
                    std::optional<ff::zone::View> image;
                    diagnostics::Failure image_failure;
                    if (native::read_world_weather_projection_image(graph, table, image_index, image, image_failure)) {
                        if (!image) {
                            slot_empty = true;
                            continue;
                        }
                        if (typed_record_ref(graph, *image, ff::zone::image_kind, 0xb35135fa,
                                references, reference, image_failure)) {
                            if (reference) {
                                if (!prepare_weather_texture(graph, *reference, *image, extract,
                                        attempted, textures, scene_diagnostics, failure, stop)) {
                                    return false;
                                }
                                continue;
                            }
                            image_failure = {"dependency_unresolved",
                                "FF25 weather volume projection has no verified image identity"};
                        }
                    }
                    if (!report(image_failure, std::format(
                            "FF25 World weather row {} volume {} {} projection: ", row.row, index, label))) {
                        return false;
                    }
                }
            }
            return true;
        }

        /** @brief 读取原变体引用的单级三维纹理，保留 GPU 取样使用的原像素位值。 */
        bool read_sparse_weather_image(const ff::PackageGraph &graph,
            ff::zone::View variants,
            std::size_t offset,
            const catalog::IReferences &references,
            const native::StreamReader &extract,
            asset::SceneImageSource &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::optional<ff::zone::View> image;
            std::optional<asset::AssetRef> source;
            if (!graph.asset_field(variants, offset, ff::zone::image_kind, image, failure)) {
                return false;
            }
            if (!image) {
                failure = {"input_missing", "FF25 sparse weather variant image slot is empty"};
                return false;
            }
            if (!typed_record_ref(graph, *image, ff::zone::image_kind, 0xb35135fa, references, source, failure)) {
                return false;
            }
            if (!source) {
                failure = {"dependency_unresolved", "FF25 sparse weather variant image has no original identity"};
                return false;
            }
            native::ImageInput input;
            asset::ImageData pixels;
            if (!native::image_input(graph, *image, input, failure, stop) ||
                !native::read_image(input, {}, extract, pixels, failure, stop)) {
                return false;
            }
            output = {std::move(*source), std::move(pixels)};
            return true;
        }

        /** @brief 沿 World 原槽和该 World 主来源的活动注册记录冻结实际图像对。 */
        bool read_world_sparse_weather(const ff::PackageGraph &graph,
            ff::zone::View world,
            const catalog::IReferences &references,
            const native::StreamReader &extract,
            asset::SourceGeometryPreview &preview,
            std::optional<asset::SceneWeatherSparseTiles> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using native::WorldWeatherSparseTable;
            WorldWeatherSparseTable table{};
            if (!native::read_world_sparse_weather_table(graph, world, table, failure)) {
                return false;
            }
            if (!table.count && !table.control_byte && !table.grid_selector) {
                return true;
            }
            asset::SceneWeatherSparseTiles result{table.grid_selector, table.control_byte};
            if (!table.tiles || !table.count) {
                output = std::move(result);
                return true;
            }
            if (!table.has_scales && result.author_enabled()) {
                failure = {"unsupported_layout", "FF25 legacy sparse weather coordinate scales are unverified"};
                return false;
            }
            ff::ByteSpan base;
            const ff::LoadedZone *origin;
            if (!graph.bytes(*table.tiles, base, failure) || !graph.origin(world, origin, failure)) {
                return false;
            }
            struct Slot {
                std::size_t offset;
                std::optional<ff::zone::View> replacement;
                bool ambiguous = false;
            };
            std::map<std::uint16_t, Slot> slots;
            const auto &layout = *table.tile_layout;
            const auto &variant_field = *layout.child("variants");
            const auto registry_slot = layout.wire.at("base_tile_slot");
            for (std::size_t at = 0; at < base.size(); at += layout.wire.size) {
                const auto slot = ff::zone::decode<std::uint16_t>(base.subspan(at + registry_slot, 2));
                if (slot >= 1024 || !slots.try_emplace(slot, Slot{at}).second) {
                    failure = {"invalid_content", "FF25 World sparse weather contains an invalid or duplicate slot"};
                    return false;
                }
            }
            if (result.author_enabled()) {
                // SP 0b2e2930 / MP 0ac0ce20 以 WeatherTile +8 注册槽。只在当前 World 主来源内选择。
                const auto replacement_size = graph.model_layouts().features.records.at("WeatherTile").wire.size;
                for (const auto &record : origin->session->records()) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (record.kind != 259 || !record.header || record.header->size != replacement_size) {
                        continue;
                    }
                    native::WeatherTileSource tile;
                    if (!native::read_weather_tile_source(graph, *record.header, tile, failure)) {
                        return false;
                    }
                    const auto match = slots.find(tile.registry_slot);
                    if (match != slots.end()) {
                        match->second.ambiguous |= match->second.replacement.has_value();
                        match->second.replacement = *record.header;
                    }
                }
            }
            const auto add_dependency = [&](const asset::AssetRef &ref) {
                if (std::ranges::find(preview.dependencies, ref) == preview.dependencies.end()) {
                    preview.dependencies.push_back(ref);
                }
            };
            for (const auto &[slot, route] : slots) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto base_count =
                    ff::zone::decode<std::uint16_t>(base.subspan(route.offset + variant_field.count_offset, 2));
                auto &tile = result.tiles.emplace_back(asset::SceneWeatherSparseTile{slot, base_count});
                tile.variants.resize(base_count);
                if (!result.author_enabled()) {
                    continue;
                }
                if (route.ambiguous) {
                    preview.scene.diagnostics.push_back({"ambiguous_dependency",
                        std::format(
                            "FF25 sparse weather slot {} has multiple replacements in the World source", slot)});
                    continue;
                }
                auto owner = *table.tiles;
                auto offset = route.offset + variant_field.offset;
                auto count = base_count;
                const auto *variant_layout = table.variant_layout;
                diagnostics::Failure tile_failure;
                if (route.replacement) {
                    owner = *route.replacement;
                    native::WeatherTileSource replacement;
                    if (!native::read_weather_tile_source(graph, owner, replacement, failure)) {
                        return false;
                    }
                    offset = replacement.variants_offset;
                    count = replacement.count;
                    variant_layout = replacement.variant_layout;
                    if (typed_record_ref(graph, owner, 259, 0xca28fc07, references, tile.replacement, tile_failure) &&
                        !tile.replacement) {
                        tile_failure = {"dependency_unresolved", "FF25 WeatherTile has no original identity"};
                    }
                    if (tile.replacement) {
                        add_dependency(*tile.replacement);
                        tile.variants.resize(count);
                    }
                }
                const auto report = [&](diagnostics::Failure &issue) {
                    if (!asset::isolatable_content_error(issue.code) && issue.code != "unsupported_image_format" &&
                        !issue.code.starts_with("dependency_index_")) {
                        failure = std::move(issue);
                        return false;
                    }
                    preview.scene.diagnostics.push_back({issue.code,
                        localization::Text(std::format("FF25 sparse weather slot {}: ", slot)) + issue.message});
                    return true;
                };
                std::optional<ff::zone::View> variants;
                if (!tile_failure.code.empty() ||
                    !native::read_sparse_weather_variants(
                        graph, owner, offset, count, variant_layout->wire.size, variants, tile_failure)) {
                    if (!report(tile_failure)) {
                        return false;
                    }
                    continue;
                }
                if (!variants) {
                    continue;
                }
                ff::ByteSpan bytes;
                if (!graph.bytes(*variants, bytes, failure)) {
                    return false;
                }
                for (std::size_t index = 0; index < count; ++index) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto at = index * variant_layout->wire.size;
                    asset::SceneWeatherSparseVariant variant;
                    for (std::size_t axis = 0; axis < std::size(native::sparse_weather_scale_fields); ++axis) {
                        const auto offset = variant_layout->wire.at(native::sparse_weather_scale_fields[axis]);
                        variant.coordinate_scales[axis / 3][axis % 3] =
                            ff::zone::decode<float>(bytes.subspan(at + offset, 4));
                    }
                    diagnostics::Failure image_failure;
                    if (read_sparse_weather_image(graph,
                            *variants,
                            at + variant_layout->wire.at("index_image"),
                            references,
                            extract,
                            variant.index_image,
                            image_failure,
                            stop) &&
                        read_sparse_weather_image(graph,
                            *variants,
                            at + variant_layout->wire.at("lookup_image"),
                            references,
                            extract,
                            variant.lookup_image,
                            image_failure,
                            stop)) {
                        if (variant.valid()) {
                            add_dependency(variant.index_image.source);
                            add_dependency(variant.lookup_image.source);
                            tile.variants[index] = std::move(variant);
                            continue;
                        }
                        image_failure = {
                            "unsupported_layout", "FF25 sparse weather images or coordinate scales are invalid"};
                    }
                    if (!report(image_failure)) {
                        return false;
                    }
                }
            }
            output = std::move(result);
            return true;
        }

        /** @brief 从活动行槽解析 WeatherState 与 Weather 的原始表面天气输入。 */
        bool read_world_surface_weather(const ff::PackageGraph &graph,
            ff::zone::View header,
            const catalog::IReferences &references,
            const native::StreamReader &extract,
            asset::SourceGeometryPreview &preview,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::uint32_t count = 0;
            std::optional<ff::zone::View> world, rows;
            if (!native::resolve_world_body(graph, header, world, failure) ||
                (world && !native::world_weather_rows(graph, *world, rows, count, failure))) {
                return false;
            }
            if (!world) {
                return true;
            }
            asset::SceneWeather result;
            diagnostics::Failure sparse_failure;
            if (!read_world_sparse_weather(
                    graph, *world, references, extract, preview, result.sparse_tiles, sparse_failure, stop)) {
                if (!asset::isolatable_content_error(sparse_failure.code)) {
                    failure = std::move(sparse_failure);
                    return false;
                }
                preview.scene.diagnostics.push_back({sparse_failure.code, sparse_failure.message});
            }
            if (!rows) {
                if (result.sparse_tiles) {
                    preview.scene.weather = std::move(result);
                }
                return true;
            }
            ff::ByteSpan world_fields, weather_rows;
            const ff::LoadedZone *world_owner;
            if (!graph.bytes(*world, world_fields, failure) || !graph.bytes(*rows, weather_rows, failure) ||
                !graph.origin(*world, world_owner, failure)) {
                return false;
            }
            const bool campaign_world = io::filename_equals(world_owner->source.path.parent_path().filename(), L"sp26");
            const auto *weather_body = native::world_body_layout(graph, *world, failure);
            native::WorldWeatherLayout weather_layout;
            if (!weather_body || !native::world_weather_layout(graph, *world, weather_layout, failure)) {
                return false;
            }
            if (const auto source = native::world_weather_depth_source(*weather_body, world_fields)) {
                if (source->selector != 0) {
                    // MP 08a93a60 / SP 088ff580: 默认枚举 3、级联 4、步长位移 0，最大直径 32768。
                    constexpr std::uint32_t edge = 64u << 3;
                    constexpr std::uint32_t max_cascades = 4;
                    asset::SceneWeatherDepthSetup setup{{source->minimum_z, source->maximum_z}, edge};
                    const auto step = std::min(32u, 8192u >> (source->selector & 31u));
                    for (auto level = max_cascades; level > 0; --level) {
                        const auto cascade_step = step << (level - 1);
                        if (cascade_step * edge <= 32768u) {
                            setup.cascade_steps.push_back(cascade_step);
                        }
                    }
                    if (setup.valid()) {
                        result.dynamic_depth = std::move(setup);
                    } else {
                        preview.scene.diagnostics.push_back(
                            {"invalid_content", "FF25 World dynamic weather depth has invalid projection inputs"});
                    }
                }
            }
            std::vector<asset::AssetRef> attempted_textures;
            const auto &row_table = *weather_layout.core->child("weather_rows");
            const auto &row_layout = *row_table.element;
            const auto row_bytes = row_table.stride;
            const auto &state_slot = *row_layout.child("weather_state");
            const auto &configuration_slot = *row_layout.child("weather_volume");
            result.rows.reserve(count);
            for (std::uint32_t index = 0; index < count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto at = std::size_t(index) * row_bytes;
                std::optional<ff::zone::View> state, configuration;
                if (!graph.asset_field(*rows, at + state_slot.offset, state_slot.kind, state, failure) ||
                    !graph.asset_field(
                        *rows, at + configuration_slot.offset, configuration_slot.kind, configuration, failure)) {
                    return false;
                }
                if (!state || !configuration) {
                    failure = {
                        "missing_dependency", std::format("FF25 World weather row {} has an unbound source", index)};
                    return false;
                }
                ff::ByteSpan fields;
                if (!graph.bytes(*configuration, fields, failure)) {
                    return false;
                }
                const auto *layouts = graph.model_layouts(*configuration, failure);
                if (!layouts) {
                    return false;
                }
                const auto *layout = layouts->features.root_for_extent(configuration_slot.kind, fields.size());
                if (!layout) {
                    failure = {"unsupported_layout", "FF25 World weather row uses an unsupported configuration size"};
                    return false;
                }
                const bool legacy_surface_layout = layout->constants.at("legacy_surface") != 0;
                // MP 087a64fa / 0ae5b502、SP 08832581：原配置 +8 是作者开关。
                // 关闭时该配置的有效静态表面值为零，WeatherState 的空间输入仍独立读取。
                const bool enabled =
                    fields[layout->wire.at("author_enabled")] == layout->constants.at("author_enabled_value");
                if (enabled && !legacy_surface_layout) {
                    preview.scene.diagnostics.push_back({"unsupported_layout",
                        std::format(
                            "FF25 World weather row {} has unverified accumulated and spatial inputs in the 168-byte configuration",
                            index)});
                }
                const bool read_surface = enabled && legacy_surface_layout;
                // MP 0ae56ac3 与 SP 0b31acc5/08832719：同一基础湿度输入在新版前移 4 字节。
                const auto wetness_offset = layout->wire.at("base_wetness");
                const float wetness = enabled ? ff::zone::decode<float>(fields.subspan(wetness_offset, 4)) : 0.f;
                if (!std::isfinite(wetness) || wetness < 0 || wetness > 1) {
                    failure = {
                        "unsupported_layout", "FF25 authored weather base wetness is outside the verified range"};
                    return false;
                }
                std::optional<asset::AssetRef> state_ref, config_ref;
                if (!typed_record_ref(graph, *state, state_slot.kind, 0xd8ef0ee4, references, state_ref, failure) ||
                    !typed_record_ref(
                        graph, *configuration, configuration_slot.kind, 0x36404793, references, config_ref, failure)) {
                    return false;
                }
                if (!state_ref || !config_ref) {
                    failure = {"dependency_unresolved", "FF25 World weather row did not freeze both original sources"};
                    return false;
                }
                asset::SceneWeatherRow row{.row = index,
                    .state = std::move(*state_ref),
                    .configuration = std::move(*config_ref),
                    .base_wetness = wetness,
                    .surface_enabled = enabled};
                // SP 08832727–0883272d 从 +0x18 发布积水。8 组同键原配置在紧凑 MP 的 +0x14 保留同值；
                // MP PSB2DFC2 %3674–%3680 与 SP PS010AC7 %3924–%3930 读取相应帧槽。
                const auto puddle_offset = layout->wire.at("base_puddles");
                const float puddles = enabled ? ff::zone::decode<float>(fields.subspan(puddle_offset, 4)) : 0.f;
                if (std::isfinite(puddles)) {
                    row.base_puddles = std::clamp(puddles, 0.f, 1.f);
                } else {
                    preview.scene.diagnostics.push_back({"invalid_content",
                        std::format("FF25 World weather row {} has nonfinite base puddle input", index)});
                }
                row.spatial_volume_count =
                    native::world_weather_volume_count(row_layout, weather_rows.subspan(at, row_bytes));
                if (*row.spatial_volume_count != 0) {
                    auto puddle_page = native::WorldWeatherPuddlePage::unsupported;
                    if (row_layout.constants.at("nearest_puddle_page") && !legacy_surface_layout) {
                        puddle_page = native::WorldWeatherPuddlePage::nearest_xy;
                    } else if (row_layout.constants.at("spatial_puddle_page") && legacy_surface_layout &&
                        campaign_world) {
                        puddle_page = native::WorldWeatherPuddlePage::spatial;
                    }
                    diagnostics::Failure volume_failure;
                    if (!native::read_world_weather_volumes(graph,
                            row_layout,
                            *rows,
                            at,
                            *row.spatial_volume_count,
                            puddle_page,
                            row.spatial_volumes,
                            volume_failure)) {
                        if (!asset::isolatable_content_error(volume_failure.code) &&
                            !volume_failure.code.starts_with("dependency_index_")) {
                            failure = std::move(volume_failure);
                            return false;
                        }
                        preview.scene.diagnostics.push_back({volume_failure.code,
                            localization::Text(std::format("FF25 World weather row {} volumes: ", index)) +
                                volume_failure.message});
                    } else {
                        if (enabled && puddle_page == native::WorldWeatherPuddlePage::nearest_xy) {
                            diagnostics::Failure wetness_failure;
                            if (!native::read_world_nearest_wetness(
                                    graph, row_layout, *rows, at, row.spatial_volumes, wetness_failure, stop)) {
                                if (!asset::isolatable_content_error(wetness_failure.code) &&
                                    !wetness_failure.code.starts_with("dependency_index_")) {
                                    failure = std::move(wetness_failure);
                                    return false;
                                }
                                preview.scene.diagnostics.push_back({wetness_failure.code,
                                    localization::Text(std::format("FF25 World weather row {} nearest wetness: ", index)) +
                                        wetness_failure.message});
                            }
                        }
                        if (!prepare_weather_volume_projections(graph,
                                row_layout,
                                *rows,
                                weather_rows.subspan(at, row_bytes),
                                references,
                                extract,
                                row,
                                attempted_textures,
                                result.surface_layer_textures,
                                preview.scene.diagnostics,
                                failure,
                                stop)) {
                            return false;
                        }
                    }
                }
                // MP 08a328ba–08a328e2 / SP 0889e945–0889e96d。
                // 原配置发布三个独立强度，活动区域页和运行时覆盖可另行改变像素输入。
                asset::SceneWeatherSpatialDefaults defaults;
                if (read_surface) {
                    defaults.lower_layer_amount =
                        ff::zone::decode<float>(fields.subspan(layout->wire.at("lower_layer_amount"), 4));
                    defaults.classified_layer_amount =
                        ff::zone::decode<float>(fields.subspan(layout->wire.at("classified_layer_amount"), 4));
                    defaults.height_mask_amount =
                        ff::zone::decode<float>(fields.subspan(layout->wire.at("height_mask_amount"), 4));
                }
                if (legacy_surface_layout || !enabled) {
                    if (defaults.valid()) {
                        row.spatial_defaults = defaults;
                    } else {
                        preview.scene.diagnostics.push_back({"invalid_content",
                            localization::Text(std::format("FF25 World weather row {} has nonfinite spatial defaults", index))});
                    }
                }
                ff::ByteSpan state_fields;
                if (!graph.bytes(*state, state_fields, failure)) {
                    return false;
                }
                std::optional<native::WorldWeatherClockSource> clock;
                if (!native::world_weather_clock(graph, *state, state_fields, clock, failure)) {
                    return false;
                }
                if (clock && clock->milliseconds != 0) {
                    row.timing = asset::SceneWeatherTiming{clock->minutes, clock->milliseconds, clock->end_policy};
                }
                if (clock && *row.spatial_volume_count == row.spatial_volumes.size()) {
                    std::vector<native::WorldWeatherRegionRain> regions;
                    diagnostics::Failure region_failure;
                    if (!native::read_world_region_rain(graph,
                            row_layout,
                            *rows,
                            at,
                            weather_rows.subspan(at, row_bytes),
                            *state,
                            *clock,
                            regions,
                            region_failure,
                            stop)) {
                        if (!asset::isolatable_content_error(region_failure.code) &&
                            !region_failure.code.starts_with("dependency_index_")) {
                            failure = std::move(region_failure);
                            return false;
                        }
                        preview.scene.diagnostics.push_back({region_failure.code,
                            localization::Text(std::format("FF25 World weather row {} regional rain: ", index)) +
                                region_failure.message});
                    }
                    for (auto &region : regions) {
                        std::optional<asset::AssetRef> rain_ref, accumulation_ref;
                        if (!typed_record_ref(graph, region.rain_source, 256, 0x36404793, references, rain_ref, failure) ||
                            !typed_record_ref(graph, region.accumulation_source, 256, 0x36404793, references, accumulation_ref, failure)) {
                            return false;
                        }
                        if (!rain_ref || !accumulation_ref) {
                            failure = {"dependency_unresolved", "FF25 regional rain did not freeze both Weather sources"};
                            return false;
                        }
                        region.rain.rain_source = std::move(*rain_ref);
                        region.rain.accumulation_source = std::move(*accumulation_ref);
                        if (region.precipitation_image) {
                            auto &source = region.rain.nearest_page->precipitation_projection->image;
                            if (!typed_record_ref(graph, *region.precipitation_image, ff::zone::image_kind, 0xb35135fa,
                                    references, source, failure)) {
                                return false;
                            }
                            if (!source) {
                                preview.scene.diagnostics.push_back({"dependency_unresolved",
                                    std::format("FF25 World weather row {} regional rain group Image has no frozen source", index)});
                                region.rain.nearest_page.reset();
                            } else if (!prepare_weather_texture(graph, *source, *region.precipitation_image, extract,
                                    attempted_textures, result.surface_layer_textures, preview.scene.diagnostics, failure, stop)) {
                                return false;
                            }
                        }
                        row.regional_rain.push_back(std::move(region.rain));
                    }
                }
                if (read_surface && !read_surface_rain(graph, *state, fields, *layout, references, row, failure)) {
                    return false;
                }
                if (clock) {
                    // 原天气层选择依赖 WeatherState，独立于 Weather 的表面基底开关。
                    const auto *state_layout = native::world_weather_state_layout(graph, *state, failure);
                    if (!state_layout) {
                        return false;
                    }
                    std::uint32_t layer_index = 0;
                    for (const auto &field : state_layout->fields) {
                        if (field.action != native::FeatureAction::asset || field.kind != 372) {
                            continue;
                        }
                        const auto slot = layer_index++;
                        if (stop.stop_requested()) {
                            failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        std::optional<ff::zone::View> layer;
                        diagnostics::Failure layer_failure;
                        const auto offset = field.offset;
                        if (graph.asset_field(*state, offset, field.kind, layer, layer_failure)) {
                            if (layer) {
                                if (prepare_world_weather_layer(graph,
                                        *layer,
                                        slot,
                                        references,
                                        extract,
                                        row,
                                        attempted_textures,
                                        result.surface_layer_textures,
                                        preview.scene.diagnostics,
                                        layer_failure,
                                        stop)) {
                                    continue;
                                }
                            } else if (ff::zone::decode<std::uint64_t>(state_fields.subspan(offset, 8)) == 0) {
                                continue;
                            } else {
                                layer_failure = {"dependency_unresolved", "FF25 WeatherLayer reference is unbound"};
                            }
                        }
                        if (!asset::isolatable_content_error(layer_failure.code) &&
                            !layer_failure.code.starts_with("dependency_index_")) {
                            failure = std::move(layer_failure);
                            return false;
                        }
                        preview.scene.diagnostics.push_back({layer_failure.code,
                            localization::Text(std::format("FF25 World weather row {} layer {}: ", index, slot)) +
                                layer_failure.message});
                    }
                }
                std::ranges::sort(row.spatial_layers, {}, &asset::SceneWeatherSpatialLayer::frame_slot);
                result.rows.push_back(std::move(row));
            }
            const auto add_dependency = [&](const asset::AssetRef &ref) {
                if (std::ranges::find(preview.dependencies, ref) == preview.dependencies.end()) {
                    preview.dependencies.push_back(ref);
                }
            };
            const auto add_layer_dependencies = [&](const asset::SceneWeatherLayerImages &layer) {
                add_dependency(layer.source);
                for (const auto *image : layer.image_sources()) {
                    if (*image) {
                        add_dependency(**image);
                    }
                }
            };
            for (const auto &row : result.rows) {
                add_dependency(row.state);
                add_dependency(row.configuration);
                if (row.constant_rain) {
                    add_dependency(row.constant_rain->curve_configuration);
                }
                if (row.rain_curve) {
                    add_dependency(row.rain_curve->curve_configuration);
                }
                for (const auto &region : row.regional_rain) {
                    add_dependency(region.rain_source);
                    add_dependency(region.accumulation_source);
                    if (region.nearest_page && region.nearest_page->precipitation_projection &&
                        region.nearest_page->precipitation_projection->image) {
                        add_dependency(*region.nearest_page->precipitation_projection->image);
                    }
                }
                for (const auto &layer : row.surface_layer_images) {
                    add_layer_dependencies(layer);
                }
                for (const auto &layer : row.spatial_layers) {
                    add_layer_dependencies(layer.images);
                }
                for (const auto &volume : row.spatial_volumes) {
                    if (!volume.classified_input) {
                        continue;
                    }
                    const auto &input = *volume.classified_input;
                    if (input.projection_image) {
                        add_dependency(*input.projection_image);
                    }
                    if (input.secondary_projection && input.secondary_projection->image) {
                        add_dependency(*input.secondary_projection->image);
                    }
                }
            }
            preview.scene.weather = std::move(result);
            return true;
        }

        /** @brief 绑定 ColMap 声明的普通预览瓦片，并保留每个缺失节点流的来源诊断。 */
        bool read_world_dynamic_weather_depth(const ff::PackageGraph &graph,
            ff::zone::View collision,
            const catalog::IReferences &references,
            const native::StreamReader &extract,
            asset::SourceGeometryPreview &preview,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::vector<native::WorldWeatherDepthTileSlot> slots;
            if (!native::read_world_weather_depth_tile_slots(graph, collision, slots, failure, stop)) {
                return false;
            }
            auto &depth = *preview.scene.weather->dynamic_depth;
            depth.authored_tiles = static_cast<std::uint32_t>(slots.size());
            depth.tiles.reserve(slots.size());
            for (const auto &slot : slots) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                asset::SceneWeatherDepthTile tile;
                std::optional<ff::zone::View> source;
                std::optional<asset::AssetRef> ref;
                diagnostics::Failure tile_failure;
                bool ready = graph.asset_field(slot.candidates, slot.tile_offset, slot.tile_kind, source, tile_failure);
                if (ready && !source) {
                    tile_failure = {"dependency_unresolved", "FF25 ColMap first weather depth candidate is unbound"};
                    ready = false;
                }
                if (ready) {
                    ready = typed_record_ref(graph, *source, slot.tile_kind, 0x6e3ea016, references, ref, tile_failure);
                }
                if (ready) {
                    tile.source = *ref;
                    tile.index = slot.index;
                    tile.minimum_xy = slot.minimum_xy;
                    tile.extent = slot.extent;
                    ready = native::read_world_weather_depth_nodes(
                        graph, *source, extract, tile.nodes, tile_failure, stop);
                }
                if (ref && std::ranges::find(preview.dependencies, *ref) == preview.dependencies.end()) {
                    preview.dependencies.push_back(*ref);
                }
                if (ready) {
                    depth.tiles.push_back(std::move(tile));
                } else {
                    if (!asset::isolatable_content_error(tile_failure.code) &&
                        !tile_failure.code.starts_with("dependency_index_") &&
                        tile_failure.code != "ambiguous_dependency") {
                        failure = std::move(tile_failure);
                        return false;
                    }
                    preview.scene.diagnostics.push_back({tile_failure.code,
                        localization::Text(std::format("FF25 weather depth tile {}: ", slot.index)) +
                            tile_failure.message});
                }
            }
            return true;
        }

        /** @brief 当前风场输入与它实际打开的代码图像来源。 */
        struct WorldGlobalWind {
            asset::SceneGlobalWind value;
            std::shared_ptr<const ff::PackageGraph> flow_graph, ripple_graph;
        };

        /** @brief 读取活动 World 的全局风场输入和正常可核验的来源图。 */
        bool read_world_global_wind(ff::PackageRequest &request,
            const ff::PackageGraph &graph,
            ff::zone::View header,
            const ff::PackageGraph *collision_graph,
            ff::zone::View collision,
            const asset::AssetRef &world_ref,
            const catalog::IReferences &references,
            const native::StreamReader &extract,
            std::optional<WorldGlobalWind> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using ff::zone::View;
            if (!collision_graph) {
                return true;
            }
            std::optional<View> world;
            if (!native::resolve_world_body(graph, header, world, failure)) {
                return false;
            }
            if (!world) {
                return true;
            }
            native::WorldWeatherLayout weather;
            if (!native::world_weather_layout(graph, *world, weather, failure)) {
                return false;
            }
            if (!weather.core->constants.at("global_wind_scene")) {
                return true;
            }
            ff::ByteSpan fields;
            if (!graph.bytes(*world, fields, failure)) {
                return false;
            }
            // MP 08a35c10 / SP 088a1dc0 核对活动 World 的天气图与尾区启用字节。
            if (fields[weather.offset + weather.core->wire.at("global_wind_active")] != 1) {
                return true;
            }
            const auto *collision_layout = native::collision_map_layout(*collision_graph, collision, failure);
            if (!collision_layout) {
                return false;
            }
            const auto &entity_field = *collision_layout->child("map_entities");
            const auto &weather_map_field = *weather.core->child("weather_map");
            std::optional<View> weather_map, entities;
            if (!graph.asset_field(
                    *world, weather.offset + weather_map_field.offset, weather_map_field.kind, weather_map, failure) ||
                !collision_graph->asset_field(collision, entity_field.offset, entity_field.kind, entities, failure)) {
                return false;
            }
            if (!weather_map || !entities) {
                return true;
            }
            ff::ByteSpan map_fields, entity_fields;
            if (!graph.bytes(*weather_map, map_fields, failure) ||
                !collision_graph->bytes(*entities, entity_fields, failure)) {
                return false;
            }
            const auto *layouts = graph.model_layouts(*weather_map, failure);
            if (!layouts) {
                return false;
            }
            const auto *layout = layouts->features.root_for_extent(258, weather_map->size);
            if (!layout) {
                return true;
            }
            std::uint32_t entity_build;
            const auto *entity_profile = collision_graph->model_layouts(*entities, failure, &entity_build);
            if (!entity_profile) {
                return false;
            }
            const auto *entity_layout = entity_profile->features.root_for_source(37, entities->size, entity_build);
            if (!entity_layout) {
                return true;
            }
            const auto local_count = ff::zone::decode<std::uint32_t>(
                entity_fields.subspan(entity_layout->wire.at("local_wind_count"), sizeof(std::uint32_t)));
            if (local_count != 0 ||
                map_fields[layout->wire.at("author_enabled")] != layout->constants.at("author_enabled_value")) {
                return true;
            }

            WorldGlobalWind wind;
            std::optional<asset::AssetRef> config_ref, entities_ref;
            if (!typed_record_ref(graph, *weather_map, 258, 0x1f1260c3, references, config_ref, failure) ||
                !typed_record_ref(*collision_graph, *entities, 37, 0x0b58661c, references, entities_ref, failure)) {
                return false;
            }
            if (!config_ref || !entities_ref) {
                failure = {"dependency_unresolved", "FF25 global wind could not freeze both original map records"};
                return false;
            }
            wind.value.configuration = std::move(*config_ref);
            wind.value.entities = std::move(*entities_ref);
            // 两版默认页为 8×8，使用 16 原单位。全局方向为 (1,0,0)，所选原天气图将速度乘 17.6。
            wind.value.direction = {1.f, 0.f};
            wind.value.cell_size = 16.f;
            wind.value.speed = 17.6f;
            wind.value.angular_noise_radians = 30.f * 0x1.1df46ap-6f;
            wind.value.noise_frequency = 0x1.1a7b96p-5f;
            wind.value.speed_encoding_scale = 0x1.8d3018p-11f;

            asset::ImageReadOptions options;
            options.mip = 0;
            options.native_mips = false;
            const auto read_texture = [&](std::uint64_t key,
                                          std::shared_ptr<const ff::PackageGraph> &image_graph,
                                          asset::SceneImageSource &value) {
                View image;
                native::ImageInput input;
                if (!open_map_codepost_image(
                        request, references, world_ref, key, image_graph, image, value.source, failure) ||
                    !native::image_input(*image_graph, image, input, failure, stop) ||
                    !native::read_image(input, options, extract, value.image, failure, stop)) {
                    return false;
                }
                if (value.image.diagnostic) {
                    const auto &diagnostic = *value.image.diagnostic;
                    failure = {diagnostic.code, diagnostic.message};
                    return false;
                }
                return true;
            };
            // 两版分别发布计算的 t11 原图、以及实际 CB3[657].x 的前向风纹图。
            if (!read_texture(0x081aa6fb9e87c8a9, wind.flow_graph, wind.value.flow) ||
                !read_texture(0x43b7e705e0362d38, wind.ripple_graph, wind.value.ripple)) {
                return false;
            }
            if (!wind.value.valid()) {
                failure = {"unsupported_layout", "FF25 global wind inputs differ from the verified static fallback"};
                return false;
            }
            output = std::move(wind);
            return true;
        }

        /** @brief 读取已确认静态来源中的有界云和原始图像依赖。 */
        bool read_cloud_shape(const ff::PackageGraph &graph,
            ff::zone::View cloud,
            const catalog::IReferences &references,
            const native::StreamReader &extract,
            asset::SourceGeometryPreview &preview,
            std::optional<asset::SceneCloudShape> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using ff::zone::View;
            ff::ByteSpan fields;
            if (!graph.bytes(cloud, fields, failure)) {
                return false;
            }
            const auto *profile = graph.model_layouts(cloud, failure);
            if (!profile) {
                return false;
            }
            const auto *layout = profile->features.root_for_extent(140, fields.size());
            if (!layout) {
                failure = {"unsupported_layout", "FF25 CloudVolume does not match the verified bounds layout"};
                return false;
            }
            const auto value = [&](std::string_view name) {
                return ff::zone::decode<float>(fields.subspan(layout->wire.at(name), 4));
            };
            const auto strength = value("strength");
            if (std::isfinite(strength) && strength <= 0) {
                return true;
            }
            const asset::Vec3 velocity{value("velocity_x"), value("velocity_y"), value("velocity_z")};
            const float translation_scale = value("translation_scale");
            // MP 89fca59–89fca68 与 SP 886e1cb–886e1da 先乘尺度，再分别乘原世界方向。
            const bool static_translation =
                std::isfinite(translation_scale) && std::ranges::all_of(velocity, [&](float direction) {
                return std::isfinite(direction) && (translation_scale == 0.f || direction == 0.f);
            });
            if (!std::isfinite(strength) || value("rotation") != 0 || !static_translation ||
                fields[layout->wire.at("tiled")] != 0) {
                failure = {"unsupported_layout", "FF25 cloud shape uses an animated, rotated or unbounded frame"};
                return false;
            }
            std::optional<View> texture;
            std::optional<asset::AssetRef> cloud_ref, texture_ref;
            if (!graph.asset_field(cloud, layout->child("distance_field")->offset, 14, texture, failure) ||
                !typed_record_ref(graph, cloud, 140, 0x3ded151a, references, cloud_ref, failure)) {
                return false;
            }
            if (!texture) {
                failure = {"missing_dependency", "FF25 cloud volume has no bound distance field image"};
                return false;
            }
            if (!typed_record_ref(graph, *texture, 14, 0xb35135fa, references, texture_ref, failure)) {
                return false;
            }
            if (!cloud_ref || !texture_ref) {
                failure = {"dependency_unresolved", "FF25 cloud shape could not freeze both physical assets"};
                return false;
            }
            asset::ImageReadOptions image_options;
            image_options.mip = 0;
            native::ImageInput input;
            asset::SceneCloudShape result;
            if (!native::image_input(graph, *texture, input, failure, stop) ||
                !native::read_image(input, image_options, extract, result.distance_field, failure, stop)) {
                return false;
            }
            result.source = std::move(*cloud_ref);
            result.image_ref = std::move(*texture_ref);
            // MP 89fc945–89fc979 与 SP 886e0b7–886e0eb 发布原始起点及三轴长度的倒数。
            result.minimum = {value("minimum_x"), value("minimum_y"), value("minimum_z")};
            result.extent = {value("extent_x"), value("extent_y"), value("extent_z")};
            if (!result.valid()) {
                failure = {"unsupported_layout", "FF25 cloud distance field differs from the verified static shape"};
                return false;
            }
            diagnostics::Failure optical_failure;
            if (!read_cloud_optical_inputs(
                    graph, cloud, *layout, fields, references, extract, result.optics, optical_failure, stop)) {
                if (!asset::isolatable_content_error(optical_failure.code) &&
                    optical_failure.code != "unsupported_image_format") {
                    failure = std::move(optical_failure);
                    return false;
                }
                preview.scene.diagnostics.push_back(
                    {optical_failure.code, localization::Text("FF25 map cloud density: ") + optical_failure.message});
            }
            const auto retain = [&](const asset::AssetRef &dependency) {
                if (std::ranges::find(preview.dependencies, dependency) == preview.dependencies.end()) {
                    preview.dependencies.push_back(dependency);
                }
            };
            retain(result.source);
            retain(result.image_ref);
            if (result.optics) {
                retain(result.optics->type_map.source);
                retain(result.optics->profiles.source);
                retain(result.optics->noise_volume.source);
            }
            output = std::move(result);
            return true;
        }

        /** @brief 按每个原始天气行的实际选择收集有界云。共用同一来源的行只读取一次。 */
        bool read_world_cloud_shape(const ff::PackageGraph &graph,
            ff::zone::View header,
            ff::PackageRequest &request,
            const catalog::IReferences &references,
            const asset::AssetRef &world,
            const native::StreamReader &extract,
            asset::SourceGeometryPreview &preview,
            std::shared_ptr<const ff::PackageGraph> &phase_graph,
            asset::AssetRef &phase_source,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using ff::zone::View;
            std::uint32_t count = 0;
            std::optional<View> weather;
            const native::FeatureRecord *layout = nullptr;
            if (!world_weather_rows(graph, header, weather, count, layout, failure)) {
                return false;
            }
            if (!weather) {
                return true;
            }
            asset::SceneWeatherClouds clouds;
            const auto row_bytes = layout->wire.size;
            const auto &first_cloud = *layout->child("cloud_0");
            const auto &override_cloud = *layout->child("cloud_1");
            clouds.rows.resize(count);
            std::map<View, std::optional<std::uint32_t>> staged;
            bool directional_checked = false;
            std::optional<asset::SceneCloudDirectLight> directional;
            std::optional<asset::SceneCloudGainField> gain_field;
            for (std::uint32_t row = 0; row < count; ++row) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                // 优先使用原行最后一个云体槽，前一槽提供无覆盖时的云体。
                // MP 01cedf1f/01cedf33 读取 240 B 行中的同一对引用。
                const auto offset = std::size_t(row) * row_bytes;
                std::optional<View> cloud;
                diagnostics::Failure cloud_failure;
                if (!graph.asset_field(
                        *weather, offset + override_cloud.offset, override_cloud.kind, cloud, cloud_failure) ||
                    (!cloud &&
                        !graph.asset_field(
                            *weather, offset + first_cloud.offset, first_cloud.kind, cloud, cloud_failure))) {
                    if (!asset::isolatable_content_error(cloud_failure.code) &&
                        !cloud_failure.code.starts_with("dependency_index_")) {
                        failure = std::move(cloud_failure);
                        return false;
                    }
                    preview.scene.diagnostics.push_back({cloud_failure.code,
                        localization::Text(std::format("FF25 weather row {} cloud source: ", row)) +
                            cloud_failure.message});
                    continue;
                }
                if (!cloud) {
                    continue;
                }
                const auto [entry, inserted] = staged.try_emplace(*cloud);
                if (inserted) {
                    std::optional<asset::SceneCloudShape> shape;
                    if (!read_cloud_shape(graph, *cloud, references, extract, preview, shape, cloud_failure, stop)) {
                        if (!asset::isolatable_content_error(cloud_failure.code) &&
                            !cloud_failure.code.starts_with("dependency_index_") &&
                            cloud_failure.code != "unsupported_image_format") {
                            failure = std::move(cloud_failure);
                            return false;
                        }
                        preview.scene.diagnostics.push_back({cloud_failure.code,
                            localization::Text(std::format("FF25 weather row {} cloud shape: ", row)) +
                                cloud_failure.message});
                    } else if (shape) {
                        if (shape->optics && shape->optics->ambient_occlusion_scale) {
                            if (!directional_checked) {
                                directional_checked = true;
                                diagnostics::Failure directional_failure;
                                if (!read_cloud_directional_reference(graph,
                                        header,
                                        request,
                                        references,
                                        world,
                                        extract,
                                        phase_graph,
                                        directional,
                                        gain_field,
                                        directional_failure,
                                        stop)) {
                                    if (!asset::isolatable_content_error(directional_failure.code) &&
                                        !directional_failure.code.starts_with("dependency_index_") &&
                                        directional_failure.code != "unsupported_image_format") {
                                        failure = std::move(directional_failure);
                                        return false;
                                    }
                                    preview.scene.diagnostics.push_back({directional_failure.code,
                                        localization::Text("FF25 map cloud direction: ") +
                                            directional_failure.message});
                                }
                            }
                            if (directional) {
                                ff::ByteSpan fields;
                                if (!graph.bytes(*cloud, fields, failure)) {
                                    return false;
                                }
                                const auto &optics = *shape->optics;
                                const auto mode = fields[0xac];
                                if (mode <= 1 && std::abs(optics.phase_anisotropy) <= 1.f) {
                                    auto light = *directional;
                                    light.anisotropy = optics.phase_anisotropy;
                                    light.shadow_density_scale = *optics.ambient_occlusion_scale;
                                    if (mode == 1) {
                                        light.phase_coefficients = cloud_phase_coefficients(light.anisotropy);
                                    }
                                    phase_source = light.phase_table.source;
                                    shape->optics->direct_light = std::move(light);
                                } else {
                                    preview.scene.diagnostics.push_back({"unsupported_layout",
                                        "FF25 map cloud direction uses an unsupported phase policy"});
                                }
                            }
                        }
                        entry->second = static_cast<std::uint32_t>(clouds.shapes.size());
                        clouds.shapes.push_back(std::move(*shape));
                    }
                }
                clouds.rows[row] = entry->second;
            }
            if (!clouds.shapes.empty()) {
                if (count == 1) {
                    preview.scene.cloud_shape = std::move(clouds.shapes.front());
                } else {
                    preview.scene.weather_clouds = std::move(clouds);
                }
                if (!phase_source.asset_id.empty()) {
                    preview.scene.cloud_gain_field = std::move(gain_field);
                }
            }
            return true;
        }

        /** @brief 解码指定分区层的三张实际图像；空层不产生纹理或挂接受体。 */
        /// @brief 从已核验的分区内联描述符读取纹理形状，原载荷仍由来源图绑定。
        iw_fastfile::InlineTextureFields partition_texture_fields(
            ff::ByteSpan fields, const native::FeatureRecord &layout) {
            const auto word = [&](std::string_view name) {
                return ff::zone::decode<std::uint16_t>(fields.subspan(layout.wire.at(name), 2));
            };
            const auto dword = [&](std::string_view name) {
                return ff::zone::decode<std::uint32_t>(fields.subspan(layout.wire.at(name), 4));
            };
            return {fields[layout.wire.at("format")],
                fields[layout.wire.at("mip_count")],
                word("width"),
                word("height"),
                word("depth"),
                word("layers"),
                dword("flags"),
                dword("byte_count")};
        }

        bool read_surface_lightmap_atlas(const ff::PackageGraph &graph,
            ff::zone::View atlas,
            ff::ByteSpan descriptors,
            const native::FeatureRecord &layout,
            std::uint32_t layer,
            std::optional<asset::SceneSurfaceLightmap> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using ff::zone::View;
            const auto &groups = *layout.child("descriptor_sets");
            const auto &images = *groups.element->child("descriptors");
            const auto &image_layout = *images.element;
            const auto group = groups.offset + std::size_t(layer) * groups.stride + images.offset;
            const auto format = [&](std::size_t index) {
                return descriptors[group + index * images.stride + image_layout.wire.at("format")];
            };
            if (format(0) == 0 && format(1) == 0 && format(2) == 0) {
                return true;
            }
            asset::SceneSurfaceLightmap result;
            result.layer = layer;
            // 原分区层的权重与方向图共用压缩或线性布局。照明图在压缩布局中另可选用无符号 BC6H。
            const bool compressed = format(0) == 47 && format(2) == 48;
            const bool linear = format(0) == 1 && format(2) == 4;
            const auto lighting_format = std::uint32_t(format(1));
            const bool bc6h_lighting = compressed && lighting_format == 50;
            if ((!compressed && !linear) || (lighting_format != 40 && !bc6h_lighting)) {
                failure = {"unsupported_layout",
                    std::format("FF25 lightmap layer {} native formats are [{}, {}, {}]",
                        layer,
                        format(0),
                        format(1),
                        format(2))};
                return false;
            }
            for (const auto &[index, native_format, dxgi_format, output] :
                {std::tuple{0u, compressed ? 47u : 1u, compressed ? 80u : 61u, &result.weight},
                    std::tuple{1u, lighting_format, bc6h_lighting ? 95u : 26u, &result.lighting},
                    std::tuple{2u, compressed ? 48u : 4u, compressed ? 83u : 49u, &result.direction}}) {
                const auto row = group + index * images.stride;
                const auto texture =
                    partition_texture_fields(descriptors.subspan(row, image_layout.wire.size), image_layout);
                if (texture.format != native_format || texture.flags != 0x803 || texture.depth != 1 ||
                    texture.layers != 1 || texture.mip_count != 1) {
                    failure = {"unsupported_layout", "FF25 surface lightmap differs from the verified layer format"};
                    return false;
                }
                std::size_t expected_size;
                if (!qcodex::image::encoded_size(texture.width, texture.height, dxgi_format, expected_size, failure)) {
                    return false;
                }
                std::optional<View> payload;
                if (!graph.resolve(atlas, row + image_layout.child("payload")->offset, payload, failure)) {
                    return false;
                }
                if (!payload || texture.byte_count != expected_size || payload->size != expected_size) {
                    failure = {"invalid_content", "FF25 surface lightmap payload size differs from its image header"};
                    return false;
                }
                ff::ByteSpan pixels;
                if (!graph.bytes(*payload, pixels, failure) ||
                    !crypto::sha256(std::as_bytes(pixels), output->source_sha256, failure, stop)) {
                    return false;
                }
                output->internal_format = native_format;
                output->dxgi_format = dxgi_format;
                output->width = texture.width;
                output->height = texture.height;
                output->mip_count = 1;
                output->selected_mip = 0;
                output->mip_selectable = false;
                output->set_native_payload({pixels.begin(), pixels.end()});
            }

            output = std::move(result);
            return true;
        }

        /** @brief 核验普通帧使用唯一 World 状态。原分区关闭作者采样时，两个原 shader 均保留此状态。 */
        bool read_world_cloud_fallback_partition(const ff::PackageGraph &graph,
            ff::zone::View header,
            std::uint64_t name_key,
            const catalog::IReferences &references,
            native::WorldTransientSources &transients,
            const asset::SceneFallbackProbes &probes,
            std::optional<asset::AssetRef> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (probes.states.size() != 1 || probes.variants.size() >= 2 || !probes.states.front().scale_exponent) {
                return true;
            }
            const auto &probe = probes.states.front();
            if (*probe.scale_exponent < -126 || *probe.scale_exponent > 127 ||
                std::ranges::any_of(std::span(probe.coefficients).first<27>(), [](std::uint16_t coefficient) {
                return (coefficient & 0x7c00) == 0x7c00;
            })) {
                failure = {"invalid_content", "FF25 cloud World fallback probe has nonfinite radiance"};
                return false;
            }
            std::optional<ff::zone::View> metadata, world;
            if (!graph.assets_by_name(76, name_key, metadata, failure) ||
                !native::resolve_world_body(graph, header, world, failure)) {
                return false;
            }
            if (!metadata || !world) {
                return true;
            }
            std::vector<native::TransientFile> files;
            if (!native::read_transient_files(graph, *metadata, files, failure, stop)) {
                return false;
            }
            if (files.size() != 1 || files.front().key != name_key) {
                return true;
            }
            native::WorldZoneSource source;
            if (!transients.resolve(*world, 0, source, failure)) {
                return false;
            }
            const auto *partition = native::world_partition_layout(*source.graph, source.root, failure);
            if (!partition) {
                return false;
            }
            const auto &links = *partition->child("table_80");
            const auto grid_slot = links.offset + links.element->child("buffer_table")->offset;
            std::optional<ff::zone::View> grid;
            if (!source.graph->resolve(source.root, grid_slot, grid, failure)) {
                return false;
            }
            if (grid) {
                diagnostics::Failure grid_failure;
                const auto *layout = native::neural_grid_layout(*source.graph, *grid, grid_failure);
                if (!layout) {
                    if (grid_failure.code == "unsupported_layout") {
                        return true;
                    }
                    failure = std::move(grid_failure);
                    return false;
                }
                ff::ByteSpan fields;
                if (!source.graph->bytes(*grid, fields, failure)) {
                    return false;
                }
                // MP 087c6258–77 / SP 08637148–67：首字段开启时从四到十五字节读取作者点。
                if (fields[layout->wire.at("authored_gate")]) {
                    return true;
                }
            }
            return typed_record_ref(*source.graph, source.root, 42, 0x4bc2bdfe, references, output, failure);
        }

        /** @brief 读取候选映射指定的分区描述，不以场景表面是否引用分区过滤来源。 */
        bool read_reflection_probe_partition(const native::WorldZoneSource &source,
            std::span<const native::WorldReflectionProbeRoute> routes,
            std::span<const native::WorldProbeOctahedronAddress> addresses,
            const catalog::IReferences &references,
            asset::SceneReflectionProbePartition &output,
            std::vector<native::WorldProbeOctahedronAddress> &image_addresses,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &graph = *source.graph;
            const auto *partition = native::world_partition_layout(graph, source.root, failure);
            if (!partition) {
                return false;
            }
            const auto &probes = *partition->child("probe_textures");
            const auto &layout = *probes.element;
            const auto &index_field = *layout.child("table_indices");
            const auto &descriptor_field = *layout.child("table_entries");
            const auto &row_layout = *descriptor_field.element;
            const auto &wire = row_layout.wire;
            const auto &rules = row_layout.constants;
            std::optional<ff::zone::View> table, indices, descriptors;
            if (!graph.resolve(source.root, probes.offset, table, failure)) {
                return false;
            }
            if (!table || table->size != layout.wire.size) {
                failure = {"missing_dependency", "FF25 candidate partition has no verified reflection probe table"};
                return false;
            }
            ff::ByteSpan fields, rows;
            if (!graph.bytes(*table, fields, failure) || !graph.resolve(*table, index_field.offset, indices, failure) ||
                !graph.resolve(*table, descriptor_field.offset, descriptors, failure)) {
                return false;
            }
            const auto stride = descriptor_field.stride;
            const auto count = ff::zone::decode<std::uint16_t>(fields.subspan(index_field.count_offset, 2));
            if (!indices || indices->size != std::size_t(count) * index_field.stride || !descriptors ||
                descriptors->size != std::size_t(count) * stride) {
                failure = {"invalid_content", "FF25 reflection probe partition arrays differ from their declarations"};
                return false;
            }
            std::optional<asset::AssetRef> partition_ref;
            if (!graph.bytes(*descriptors, rows, failure) ||
                !typed_record_ref(graph, source.root, 42, 0x4bc2bdfe, references, partition_ref, failure)) {
                return false;
            }
            if (!partition_ref) {
                failure = {"dependency_unresolved", "FF25 reflection probe partition has no unique frozen occurrence"};
                return false;
            }
            asset::SceneReflectionProbePartition result{routes.front().partition, std::move(*partition_ref), {}};
            result.probes.reserve(routes.size());
            for (const auto &route : routes) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (route.descriptor >= count) {
                    failure = {"invalid_content", "FF25 reflection probe candidate selects a missing partition row"};
                    return false;
                }
                const auto row = rows.subspan(route.descriptor * stride, stride);
                // MP 08620efb–08620efe / SP 084a01cb–084a01ce：普通独立 World 使用零重定向的原探针编号。
                const auto world_probe = ff::zone::decode<std::uint16_t>(row.subspan(wire.at("world_probe"), 2));
                if (world_probe >= addresses.size()) {
                    failure = {
                        "invalid_content", "FF25 reflection probe descriptor points outside the World probe table"};
                    return false;
                }
                const auto vector = [&]<std::size_t N>(std::array<float, N> &target, std::size_t offset) {
                    for (auto &value : target) {
                        value = ff::zone::decode<float>(row.subspan(offset, 4));
                        offset += 4;
                    }
                };
                asset::SceneReflectionProbe probe;
                probe.candidate = route.candidate;
                probe.descriptor = route.descriptor;
                probe.priority = row[wire.at("priority")];
                const auto source_flags = row[wire.at("flags")];
                // MP 08628d6f–08628dd8 / SP 084a807f–084a80e8 的盘面筛除条件。
                vector(probe.half_extent, wire.at("half_extent"));
                probe.statically_disabled =
                    (source_flags & rules.at("static_disable_mask")) != 0 || probe.half_extent[0] <= 0.f;
                // MP 08625959–08625a61 / SP 084a4bd9–084a4ceb 生产视差平面和空间盒。
                vector(probe.origin, wire.at("origin"));
                vector(probe.center, wire.at("center"));
                for (std::size_t axis = 0; axis < probe.axes.size(); ++axis) {
                    vector(probe.axes[axis], wire.at("axes") + axis * probe.axes[axis].size() * sizeof(float));
                }
                vector(probe.negative_fade_width, wire.at("negative_fade_width"));
                vector(probe.positive_fade_width, wire.at("positive_fade_width"));
                for (std::size_t plane = 0; plane < probe.parallax_planes.size(); ++plane) {
                    vector(probe.parallax_planes[plane],
                        wire.at("parallax_planes") + plane * probe.parallax_planes[plane].size() * sizeof(float));
                }
                // MP 08625959、08626d96–08626de1、08627037–0862708f。
                // SP 084a4bd9、084a6016–084a6061、084a6287–084a62d2。
                auto &response = probe.response.emplace();
                vector(response.orientation, wire.at("orientation"));
                vector(response.radiance, wire.at("radiance"));
                const auto linked_probes = ff::zone::decode<std::uint16_t>(row.subspan(wire.at("linked_probes"), 2));
                response.directional_edge_fade = (source_flags & rules.at("edge_fade_mask")) != 0;
                response.bypass_parallax = (source_flags & rules.at("bypass_parallax_mask")) != 0 && linked_probes == 0;
                response.limit_to_scene_irradiance = (source_flags & rules.at("unbounded_irradiance_mask")) == 0;
                response.runtime_selection = (source_flags & rules.at("runtime_selection_mask")) != 0 ||
                    linked_probes != 0 ||
                    ff::zone::decode<std::uint16_t>(row.subspan(wire.at("relight_index"), 2)) !=
                        rules.at("null_relight_index") ||
                    addresses[world_probe].relighting_coefficients;
                result.probes.push_back(probe);
                image_addresses.push_back(addresses[world_probe]);
            }
            output = std::move(result);
            return true;
        }

        /** @brief 读取同一原分区的默认状态纹理。成功输入只复制一次，所有引用候选共用该索引。 */
        bool prepare_reflection_octahedra(const native::WorldZoneSource &source,
            const catalog::IReferences &references,
            const native::StreamReader &extract,
            const std::map<std::uint16_t, std::vector<asset::SceneReflectionProbe *>> &images,
            std::vector<asset::SceneImageSource> &output,
            std::vector<asset::DataDiagnostic> &diagnostics,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &graph = *source.graph;
            const auto *layout = native::world_partition_layout(graph, source.root, failure);
            std::optional<ff::zone::View> probe_table;
            if (!layout) {
                return false;
            }
            const auto &probe_field = *layout->child("probe_textures");
            if (!graph.resolve(source.root, probe_field.offset, probe_table, failure)) {
                return false;
            }
            if (!probe_table) {
                failure = {"missing_dependency", "FF25 reflection octahedron partition has no source table"};
                return false;
            }
            native::WorldProbeOctahedronTable table;
            std::optional<asset::AssetRef> partition_ref;
            if (!native::read_world_probe_octahedron_table(graph, *probe_table, *probe_field.element, table, failure) ||
                !typed_record_ref(graph, source.root, 42, 0x4bc2bdfe, references, partition_ref, failure)) {
                return false;
            }
            if (!partition_ref) {
                failure = {"dependency_unresolved", "FF25 reflection octahedron has no frozen partition occurrence"};
                return false;
            }
            std::set<std::string> reported;
            for (const auto &[index, targets] : images) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                diagnostics::Failure input_failure;
                native::WorldProbeOctahedronInput input;
                asset::ImageData image;
                const bool prepared =
                    native::read_world_probe_octahedron_input(graph, table, index, 0, input, input_failure) &&
                    (input.format == 0 ||
                        native::read_world_probe_octahedron_image(graph, input, extract, image, input_failure, stop));
                if (!prepared) {
                    if (!asset::isolatable_content_error(input_failure.code) &&
                        input_failure.code != "unsupported_image_format") {
                        failure = std::move(input_failure);
                        return false;
                    }
                    if (reported.insert(input_failure.code).second) {
                        diagnostics.push_back({input_failure.code,
                            localization::Text("FF25 reflection octahedron: ") + input_failure.message});
                    }
                    continue;
                }
                if (!input.format) {
                    continue;
                }
                image.logical_key = std::format("{}:{}", partition_ref->asset_id, index);
                const auto binding = static_cast<std::uint32_t>(output.size());
                output.push_back({*partition_ref, std::move(image)});
                for (auto *target : targets) {
                    target->octahedron = binding;
                }
            }
            return true;
        }

        /** @brief 读取 World 直属 typed14 图像的完整默认状态 mip，保留各自来源身份。 */
        bool prepare_world_reflection_octahedra(const ff::PackageGraph &graph,
            ff::zone::View probe_table,
            const native::FeatureRecord &probe_layout,
            const catalog::IReferences &references,
            const native::StreamReader &extract,
            const std::map<std::uint16_t, std::vector<asset::SceneReflectionProbe *>> &images,
            std::vector<asset::SceneImageSource> &output,
            std::vector<asset::DataDiagnostic> &diagnostics,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            native::WorldProbeOctahedronTable table;
            if (!native::read_world_probe_image_table(graph, probe_table, probe_layout, table, failure)) {
                return false;
            }
            const auto &image = *table.image_rows->element->child("image");
            const asset::ImageReadOptions options;
            std::set<std::string> reported;
            for (const auto &[index, targets] : images) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (!table.rows || index >= table.images_per_state || index >= table.row_count) {
                    failure = {"invalid_content", "FF25 World octahedron points outside the default state image range"};
                    return false;
                }
                std::optional<ff::zone::View> header;
                std::optional<asset::AssetRef> source;
                native::ImageInput input;
                asset::SceneImageSource binding;
                diagnostics::Failure input_failure;
                const auto offset = std::size_t(index) * table.image_rows->stride + image.offset;
                const bool located = graph.asset_field(*table.rows, offset, image.kind, header, input_failure);
                if (located && !header) {
                    continue;
                }
                const bool authored = located &&
                    typed_record_ref(graph, *header, 14, 0xb35135fa, references, source, input_failure) &&
                    native::image_input(graph, *header, input, input_failure, stop);
                const bool prepared =
                    authored && native::read_image(input, options, extract, binding.image, input_failure, stop);
                if (prepared && source) {
                    binding.source = std::move(*source);
                    if (binding.image.dimension == asset::ImageDimension::d2_array && binding.image.array_layers == 1) {
                        binding.image.dimension = asset::ImageDimension::d2;
                    }
                    if (asset::SceneReflectionProbes::valid_octahedron(binding)) {
                        const auto binding_index = static_cast<std::uint32_t>(output.size());
                        output.push_back(std::move(binding));
                        for (auto *target : targets) {
                            target->octahedron = binding_index;
                        }
                        continue;
                    }
                }
                if (prepared) {
                    input_failure = binding.image.diagnostic
                        ? diagnostics::Failure{binding.image.diagnostic->code, binding.image.diagnostic->message}
                        : diagnostics::Failure{"unsupported_image_format",
                              std::format("FF25 World reflection image {} has format {}, extent {}x{}, {} mips",
                                  index,
                                  binding.image.dxgi_format,
                                  binding.image.width,
                                  binding.image.height,
                                  binding.image.mip_count)};
                }
                if (!asset::isolatable_content_error(input_failure.code) &&
                    input_failure.code != "unsupported_image_format" &&
                    !input_failure.code.starts_with("dependency_index_")) {
                    failure = std::move(input_failure);
                    return false;
                }
                if (reported.insert(input_failure.code).second) {
                    auto context = localization::Text("FF25 World reflection octahedron: ");
                    diagnostics::Failure metadata_failure;
                    if (authored && (prepared || native::describe_image(input, binding.image, metadata_failure))) {
                        context = context +
                            localization::Text(std::format("image {} ({}, DXGI {}, {}x{}, {} layers, {} mips): ",
                                index,
                                binding.image.logical_key,
                                binding.image.dxgi_format,
                                binding.image.width,
                                binding.image.height,
                                binding.image.array_layers,
                                binding.image.mip_count));
                    }
                    diagnostics.push_back({input_failure.code, context + input_failure.message});
                }
            }
            return true;
        }

        /** @brief 沿 World 候选和同区 code_post_gfx 冻结反射探针的普通预览输入。 */
        bool read_world_reflection_probes(const ff::PackageGraph &graph,
            const auto &before_partition,
            ff::zone::View header,
            native::WorldTransientSources &transients,
            ff::PackageRequest &request,
            const catalog::IReferences &references,
            const asset::AssetRef &ref,
            const native::StreamReader &extract,
            std::optional<asset::SceneReflectionProbes> &output,
            std::array<std::shared_ptr<const ff::PackageGraph>, 3> &image_graphs,
            std::vector<asset::DataDiagnostic> &diagnostics,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::optional<ff::zone::View> world;
            if (!native::resolve_world_body(graph, header, world, failure)) {
                return false;
            }
            if (!world) {
                return true;
            }
            native::WorldSourceLayout layout;
            ff::zone::View table;
            native::WorldReflectionProbeRoutes routes;
            if (!native::world_source_layout(graph, *world, layout, failure)) {
                return false;
            }
            if (!layout.expanded) {
                return true;
            }
            if (!graph.subview(*world, layout.probes->offset, layout.probes->element->wire.size, table, failure) ||
                !native::read_world_reflection_probe_routes(
                    graph, table, *layout.probes->element, routes, failure, stop)) {
                return false;
            }
            if (routes.entries.empty()) {
                return true;
            }
            std::vector<native::WorldProbeOctahedronAddress> addresses;
            if (!native::read_world_probe_octahedron_addresses(
                    graph, table, *layout.probes->element, addresses, failure, stop)) {
                return false;
            }
            std::map<std::uint32_t, std::vector<native::WorldReflectionProbeRoute>> by_partition;
            for (const auto &route : routes.entries) {
                if (route.first) {
                    if (route.partition >= layout.transient_count) {
                        failure = {
                            "invalid_content", "FF25 reflection probe selects a partition outside the World table"};
                        return false;
                    }
                    by_partition[route.partition].push_back(route);
                }
            }
            asset::SceneReflectionProbes result;
            result.partitions.reserve(by_partition.size());
            std::map<std::uint16_t, std::map<std::uint16_t, std::vector<asset::SceneReflectionProbe *>>>
                octahedron_uses;
            // 同区图像趁分区仍活动时解出。跨区引用延后，最终按原分区、图像顺序发布。
            using ImageAddress = std::pair<std::uint32_t, std::uint16_t>;
            std::map<ImageAddress, std::optional<std::uint32_t>> prepared;
            const auto read_images = [&](std::uint32_t index,
                                         const native::WorldZoneSource &source,
                                         const auto &images,
                                         diagnostics::Failure &issue) {
                if (!prepare_reflection_octahedra(
                        source, references, extract, images, result.octahedra, diagnostics, issue, stop)) {
                    return false;
                }
                for (const auto &[image, targets] : images) {
                    prepared.emplace(ImageAddress{index, image}, targets.front()->octahedron);
                }
                return true;
            };
            for (const auto &[index, selected] : by_partition) {
                native::WorldZoneSource source;
                asset::SceneReflectionProbePartition partition;
                std::vector<native::WorldProbeOctahedronAddress> image_addresses;
                image_addresses.reserve(selected.size());
                if (!before_partition(index, failure)) {
                    return false;
                }
                if (!transients.resolve(*world, index, source, failure) ||
                    !read_reflection_probe_partition(
                        source, selected, addresses, references, partition, image_addresses, failure, stop)) {
                    return false;
                }
                result.partitions.push_back(std::move(partition));
                auto &probes = result.partitions.back().probes;
                for (std::size_t i = 0; i < probes.size(); ++i) {
                    if (!probes[i].statically_disabled) {
                        const auto &address = image_addresses[i];
                        octahedron_uses[address.partition][address.image].push_back(&probes[i]);
                    }
                }
                if (index < native::WorldProbeOctahedronAddress::world_images) {
                    const auto same = octahedron_uses.find(static_cast<std::uint16_t>(index));
                    if (same != octahedron_uses.end()) {
                        diagnostics::Failure issue;
                        if (!read_images(index, source, same->second, issue)) {
                            if (!asset::isolatable_content_error(issue.code)) {
                                failure = std::move(issue);
                                return false;
                            }
                            diagnostics.push_back(
                                {issue.code, localization::Text("FF25 reflection octahedron: ") + issue.message});
                        }
                    }
                }
            }
            for (auto &[index, images] : octahedron_uses) {
                std::map<std::uint16_t, std::vector<asset::SceneReflectionProbe *>> pending;
                if (index != native::WorldProbeOctahedronAddress::world_images) {
                    for (auto &[image, targets] : images) {
                        const auto found = prepared.find({index, image});
                        if (found == prepared.end()) {
                            pending.emplace(image, targets);
                        } else {
                            for (auto *target : targets) {
                                target->octahedron = found->second;
                            }
                        }
                    }
                    if (pending.empty()) {
                        continue;
                    }
                }
                diagnostics::Failure texture_failure;
                if (index == native::WorldProbeOctahedronAddress::world_images) {
                    if (prepare_world_reflection_octahedra(graph,
                            table,
                            *layout.probes->element,
                            references,
                            extract,
                            images,
                            result.octahedra,
                            diagnostics,
                            texture_failure,
                            stop)) {
                        continue;
                    }
                } else {
                    native::WorldZoneSource source;
                    if (index >= layout.transient_count) {
                        texture_failure = {
                            "invalid_content", "FF25 reflection octahedron points outside the World partition table"};
                    } else if (transients.resolve(*world, index, source, texture_failure) &&
                        read_images(index, source, pending, texture_failure)) {
                        continue;
                    }
                }
                if (!asset::isolatable_content_error(texture_failure.code)) {
                    failure = std::move(texture_failure);
                    return false;
                }
                diagnostics.push_back({texture_failure.code,
                    localization::Text("FF25 reflection octahedron: ") + texture_failure.message});
            }

            std::vector<asset::SceneImageSource> ordered;
            ordered.reserve(result.octahedra.size());
            for (const auto &[partition, images] : octahedron_uses) {
                for (const auto &[image, targets] : images) {
                    const auto binding = targets.front()->octahedron;
                    if (binding) {
                        for (auto *target : targets) {
                            target->octahedron = static_cast<std::uint32_t>(ordered.size());
                        }
                        ordered.push_back(std::move(result.octahedra[*binding]));
                    }
                }
            }
            result.octahedra = std::move(ordered);

            // MP/SP 原 World PS 的 t45/t46。两个原图在各自地区的 code_post_gfx 中声明。
            constexpr std::array<std::uint64_t, 2> keys{0x437239e791934bd2ull, 0x4d8477a5e2e4d40aull};
            const std::array inputs{&result.angular_lut, &result.roughness_lut};
            asset::ImageReadOptions options;
            options.mip = 0;
            options.native_mips = false;
            for (std::size_t i = 0; i < inputs.size(); ++i) {
                auto &image = *inputs[i];
                ff::zone::View image_header;
                native::ImageInput native_image;
                if (!open_map_codepost_image(
                        request, references, ref, keys[i], image_graphs[i], image_header, image.source, failure) ||
                    !native::image_input(*image_graphs[i], image_header, native_image, failure, stop) ||
                    !native::read_image(native_image, options, extract, image.image, failure, stop)) {
                    return false;
                }
                if (image.image.diagnostic) {
                    failure = {image.image.diagnostic->code, image.image.diagnostic->message};
                    return false;
                }
            }
            // MP / SP 原 World PS 读取与水面同槽的 t35/space2 GGX 表，分别消费 B、A。
            if (!result.octahedra.empty()) {
                asset::SceneImageSource table_image;
                ff::zone::View image_header;
                native::ImageInput native_image;
                diagnostics::Failure table_failure;
                const bool acquired = open_map_codepost_image(request,
                                          references,
                                          ref,
                                          0x7b69f2f477f6be11ull,
                                          image_graphs[2],
                                          image_header,
                                          table_image.source,
                                          table_failure) &&
                    native::image_input(*image_graphs[2], image_header, native_image, table_failure, stop) &&
                    native::read_image(native_image, options, extract, table_image.image, table_failure, stop);
                if (acquired && !table_image.image.diagnostic &&
                    asset::SceneReflectionProbes::valid_lut(table_image, asset::ImageDimension::d2, 64, 64, 1)) {
                    result.environment_brdf = std::move(table_image);
                } else {
                    if (acquired && table_image.image.diagnostic) {
                        table_failure = {table_image.image.diagnostic->code, table_image.image.diagnostic->message};
                    } else if (acquired) {
                        table_failure = {
                            "unsupported_image_format", "FF25 reflection GGX table differs from the original layout"};
                    }
                    if (!asset::isolatable_content_error(table_failure.code) &&
                        table_failure.code != "unsupported_image_format" &&
                        !table_failure.code.starts_with("dependency_index_")) {
                        failure = std::move(table_failure);
                        return false;
                    }
                    image_graphs[2].reset();
                    diagnostics.push_back({table_failure.code,
                        localization::Text("FF25 reflection GGX lookup: ") + table_failure.message});
                }
            }
            if (!result.valid()) {
                failure = {"invalid_content",
                    "FF25 reflection probe boxes or lookup images differ from the original input contract"};
                return false;
            }
            output = std::move(result);
            return true;
        }

        struct LightmapReceiver {
            std::uint32_t mesh, world_layer, offset, vertices, source_slot;
        };
        using SurfaceReceivers = std::map<std::uint32_t, std::vector<LightmapReceiver>>;
        using BakedPlacements = std::map<std::uint32_t, std::vector<asset::SceneBakedPlacement>>;

        /** @brief 仅从世界常驻表收集接收面，不在遍历时打开外部分区。 */
        bool collect_lightmap_receivers(const ff::PackageGraph &graph,
            ff::zone::View world,
            const native::WorldSourceLayout &world_layout,
            const asset::SourceGeometryPreview &preview,
            ff::zone::View &table,
            SurfaceReceivers &by_partition,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using ff::zone::View;
            const auto &input_layout = *world_layout.draw_inputs->element;
            const auto &surface_field = *input_layout.child("surfaces");
            const auto &draw_field = *input_layout.child("surface_draw");
            const auto &partition_field = *input_layout.child("surface_partitions");
            const auto &surface_wire = surface_field.element->wire;
            const auto &draw_wire = draw_field.element->wire;
            std::optional<View> surface_rows, draw_rows, zone_ids;
            if (!graph.subview(world, world_layout.draw_inputs->offset, input_layout.wire.size, table, failure) ||
                !graph.resolve(table, surface_field.offset, surface_rows, failure) ||
                !graph.resolve(table, draw_field.offset, draw_rows, failure) ||
                !graph.resolve(table, partition_field.offset, zone_ids, failure)) {
                return false;
            }
            if (!surface_rows || !draw_rows || !zone_ids) {
                failure = {"missing_dependency", "FF25 surface lightmap is missing its world draw tables"};
                return false;
            }
            ff::ByteSpan fields, surfaces, draws, partitions;
            if (!graph.bytes(table, fields, failure) || !graph.bytes(*surface_rows, surfaces, failure) ||
                !graph.bytes(*draw_rows, draws, failure) || !graph.bytes(*zone_ids, partitions, failure)) {
                return false;
            }
            const auto surface_count = ff::zone::decode<std::uint32_t>(fields.subspan(surface_field.count_offset, 4));
            const auto draw_count = ff::zone::decode<std::uint32_t>(fields.subspan(draw_field.count_offset, 4));
            if (surfaces.size() != std::uint64_t(surface_count) * surface_field.stride ||
                draws.size() != std::uint64_t(draw_count) * draw_field.stride ||
                partitions.size() != std::uint64_t(surface_count) * partition_field.stride) {
                failure = {"invalid_content", "FF25 surface lightmap tables differ from the world declaration"};
                return false;
            }

            for (const auto &placement : preview.scene.instances) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto &mesh = preview.scene.meshes[placement.mesh_index];
                if (mesh.payload.format != "ff25.world_mesh") {
                    continue;
                }
                const auto surface = std::size_t(mesh.surface_index);
                if (surface >= surface_count) {
                    failure = {"invalid_content", "FF25 lightmap receiver has an invalid world surface"};
                    return false;
                }
                const auto draw = ff::zone::decode<std::uint32_t>(
                    surfaces.subspan(surface * surface_field.stride + surface_wire.at("draw_index"), 4));
                if (draw >= draw_count) {
                    failure = {"invalid_content", "FF25 lightmap receiver has an invalid draw descriptor"};
                    return false;
                }
                const auto row = draws.subspan(std::size_t(draw) * draw_field.stride, draw_field.stride);
                const auto layer = ff::zone::decode<std::uint32_t>(row.subspan(draw_wire.at("lightmap_layer"), 4));
                const auto coordinates =
                    ff::zone::decode<std::uint32_t>(row.subspan(draw_wire.at("lightmap_coordinates"), 4));
                if (coordinates == 0) {
                    continue;
                }
                const auto vertex_source =
                    ff::zone::decode<std::uint32_t>(row.subspan(draw_wire.at("vertex_source"), 4));
                const auto zone =
                    ff::zone::decode<std::uint16_t>(partitions.subspan(surface * partition_field.stride, 2));
                const auto vertices = ff::zone::decode<std::uint32_t>(row.subspan(draw_wire.at("vertex_count"), 4));
                if (zone >= world_layout.transient_count || vertices != mesh.positions.size()) {
                    failure = {"invalid_content", "FF25 surface lightmap partition or receiver size is invalid"};
                    return false;
                }
                by_partition[zone].push_back({placement.mesh_index, layer, coordinates, vertices, vertex_source});
            }
            return true;
        }

        /** @brief 借用当前分区读取表面 UV 和图层。跨区只保留世界主表的顶点视图。 */
        bool read_partition_lightmaps(const ff::PackageGraph &graph,
            ff::zone::View table,
            const native::WorldSourceLayout &world_layout,
            const native::WorldZoneSource &zone_source,
            std::uint32_t partition,
            const std::vector<LightmapReceiver> &receivers,
            std::map<std::uint32_t, ff::ByteSpan> &shared_vertices,
            const catalog::IReferences &references,
            asset::SourceGeometryPreview &preview,
            diagnostics::Failure &zone_failure,
            std::stop_token stop) {
            using ff::zone::View;
            const auto &input_layout = *world_layout.draw_inputs->element;
            const auto &owner = *zone_source.graph;
            const auto zone = zone_source.root;
            const auto *partition_layout = native::world_partition_layout(owner, zone, zone_failure);
            if (!partition_layout) {
                return false;
            }
            const auto &draw = *partition_layout->child("draw");
            const auto &atlas_field = *partition_layout->child("descriptors");
            std::optional<View> atlas;
            if (!owner.resolve(zone, atlas_field.offset, atlas, zone_failure)) {
                return false;
            }
            if (!atlas) {
                return true;
            }
            const auto *atlas_layout = native::world_surface_atlas_layout(atlas_field, atlas->size);
            if (!atlas_layout) {
                zone_failure = {"unsupported_layout", "FF25 surface lightmap differs from the verified layout"};
                return false;
            }
            ff::ByteSpan descriptors;
            if (!owner.bytes(*atlas, descriptors, zone_failure)) {
                return false;
            }
            // MP 0847b0bf–0847b102 / SP 082fa9ff–082faa42 publish each local atlas at first + local index.
            const auto &wire = atlas_layout->wire;
            const auto owner_partition =
                ff::zone::decode<std::uint32_t>(descriptors.subspan(wire.at("partition_index"), 4));
            const auto layer_count = ff::zone::decode<std::uint32_t>(descriptors.subspan(wire.at("layer_count"), 4));
            const auto first_world_layer =
                ff::zone::decode<std::uint32_t>(descriptors.subspan(wire.at("first_world_layer"), 4));
            if (owner_partition != partition || layer_count > *atlas_layout->child("descriptor_sets")->fixed_count ||
                std::uint64_t(first_world_layer) + layer_count > std::numeric_limits<std::uint32_t>::max()) {
                zone_failure = {"invalid_content", "FF25 surface lightmap partition or atlas range is invalid"};
                return false;
            }
            std::optional<ff::ByteSpan> zone_vertices;
            std::map<std::uint32_t, std::optional<asset::SceneSurfaceLightmap>> loaded;
            for (const auto &receiver : receivers) {
                if (stop.stop_requested()) {
                    zone_failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (receiver.world_layer < first_world_layer ||
                    receiver.world_layer - first_world_layer >= layer_count) {
                    continue;
                }
                const auto local_layer = receiver.world_layer - first_world_layer;
                auto [entry, added] = loaded.try_emplace(local_layer);
                auto &lightmap = entry->second;
                if (added &&
                    !read_surface_lightmap_atlas(
                        owner, *atlas, descriptors, *atlas_layout, local_layer, lightmap, zone_failure, stop)) {
                    return false;
                }
                if (!lightmap) {
                    continue;
                }
                ff::ByteSpan geometry;
                if (receiver.source_slot == input_layout.constants.at("partition_source")) {
                    if (!zone_vertices) {
                        std::optional<View> vertices;
                        if (!owner.resolve(
                                zone, draw.offset + draw.element->child("vertices")->offset, vertices, zone_failure)) {
                            return false;
                        }
                        if (!vertices) {
                            zone_failure = {"missing_dependency", "FF25 lightmap zone has no vertices"};
                            return false;
                        }
                        ff::ByteSpan local;
                        if (!owner.bytes(*vertices, local, zone_failure)) {
                            return false;
                        }
                        zone_vertices = local;
                    }
                    geometry = *zone_vertices;
                } else {
                    auto source = shared_vertices.find(receiver.source_slot);
                    if (source == shared_vertices.end()) {
                        ff::ByteSpan shared;
                        if (!native::read_world_shared_vertices(
                                graph, table, input_layout, receiver.source_slot, shared, zone_failure)) {
                            return false;
                        }
                        source = shared_vertices.emplace(receiver.source_slot, shared).first;
                    }
                    geometry = source->second;
                }
                if (receiver.offset > geometry.size() ||
                    std::uint64_t(receiver.vertices) * 4 > geometry.size() - receiver.offset) {
                    zone_failure = {"invalid_content", "FF25 surface lightmap UV exceeds its vertex buffer"};
                    return false;
                }
                asset::SceneSurfaceLightmap::Receiver result;
                result.mesh = receiver.mesh;
                result.coordinates.reserve(receiver.vertices);
                // MP 和 SP 的原 World VS 从 t48.1 读取同一对 UNORM16。
                constexpr float normalize = 1.0f / 65535.0f;
                for (std::size_t n = 0; n < receiver.vertices; ++n) {
                    const auto uv = geometry.subspan(receiver.offset + n * 4, 4);
                    result.coordinates.push_back({normalize * ff::zone::decode<std::uint16_t>(uv.first(2)),
                        normalize * ff::zone::decode<std::uint16_t>(uv.last(2))});
                }
                lightmap->receivers.push_back(std::move(result));
            }
            if (std::ranges::none_of(loaded, [](const auto &entry) {
                return entry.second.has_value();
            })) {
                return true;
            }
            std::optional<asset::AssetRef> zone_ref;
            if (!typed_record_ref(owner, zone, 42, 0x4bc2bdfe, references, zone_ref, zone_failure)) {
                return false;
            }
            if (!zone_ref) {
                zone_failure = {"dependency_unresolved", "FF25 surface lightmap could not freeze its zone"};
                return false;
            }
            for (auto &[layer, lightmap] : loaded) {
                if (lightmap) {
                    lightmap->partition = partition;
                    lightmap->zone = *zone_ref;
                    if (!lightmap->valid(preview.scene.meshes)) {
                        zone_failure = {"invalid_content", "FF25 surface lightmap atlas or receiver is invalid"};
                        return false;
                    }
                }
            }
            if (std::ranges::find(preview.dependencies, *zone_ref) == preview.dependencies.end()) {
                preview.dependencies.push_back(*zone_ref);
            }
            for (auto &[layer, lightmap] : loaded) {
                if (lightmap) {
                    preview.scene.surface_lightmaps.push_back(std::move(*lightmap));
                }
            }
            return true;
        }

        /** @brief 独立冻结区域查询输入。状态行和照明变体按原表选择，空项不压缩。 */
        bool read_probe_fields(const native::WorldZoneSource &source,
            std::uint32_t partition,
            const catalog::IReferences &references,
            asset::SourceGeometryPreview &preview,
            diagnostics::Failure &failure) {
            const auto &graph = *source.graph;
            const auto *layout = native::world_partition_layout(graph, source.root, failure);
            if (!layout) {
                return false;
            }
            const auto &links = *layout->child("table_80");
            std::optional<ff::zone::View> grid;
            if (!graph.resolve(
                    source.root, links.offset + links.element->child("buffer_table")->offset, grid, failure)) {
                return false;
            }
            if (!grid) {
                return true;
            }
            native::NeuralGridHeader header;
            std::vector<std::optional<native::NeuralGridState>> states;
            std::optional<asset::AssetRef> zone;
            if (!native::read_neural_grid_header(graph, *grid, header, failure) ||
                !native::read_neural_grid_states(graph, *grid, header, states, failure) ||
                !typed_record_ref(graph, source.root, 42, 0x4bc2bdfe, references, zone, failure)) {
                return false;
            }
            if (!zone) {
                failure = {"missing_dependency", "FF25 probe field partition has no verified source"};
                return false;
            }
            std::vector<asset::ProviderPayload> fields;
            for (std::uint32_t i = 0; i < states.size(); ++i) {
                if (!states[i]) {
                    continue;
                }
                const auto &state = *states[i];
                const auto variant = std::ranges::find_if(state.variants, [&](const auto &row) {
                    return i < 64 && (row.mask & (1ull << i)) != 0;
                });
                if (variant == state.variants.end()) {
                    continue;
                }
                std::array<ff::ByteSpan, 10> buffers{};
                for (std::size_t slot = 0; slot < 9; ++slot) {
                    const auto &input = slot == 8 ? variant->buffer : state.buffers[slot];
                    if (input.count && !graph.bytes(input.bytes, buffers[slot], failure)) {
                        return false;
                    }
                }
                const iw_fastfile::ProbeField field{state.minimum, state.maximum, state.cells, 12, partition, i};
                auto frozen = field.freeze(buffers);
                if (frozen.bytes.empty()) {
                    failure = {"invalid_content", "FF25 probe field exceeds addressable buffer range"};
                    return false;
                }
                fields.push_back(std::move(frozen));
            }
            if (!fields.empty()) {
                if (std::ranges::find(preview.dependencies, *zone) == preview.dependencies.end()) {
                    preview.dependencies.push_back(*zone);
                }
                for (auto &field : fields) {
                    preview.scene.illumination_fields.push_back(std::move(field));
                }
            }
            return true;
        }

        /** @brief 读取已由模型选中的分区，保留原始的体纹理、采样表和放置索引。 */
        bool read_partition_baked_lighting(const native::WorldZoneSource &source,
            std::uint32_t partition,
            std::span<const asset::SceneBakedPlacement> placements,
            const catalog::IReferences &references,
            asset::SourceGeometryPreview &preview,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using ff::zone::View;
            const auto &graph = *source.graph;
            const auto zone = source.root;
            const auto *partition_layout = native::world_partition_layout(graph, zone, failure);
            if (!partition_layout) {
                return false;
            }
            const auto &table_links = *partition_layout->child("table_80");
            const auto &baked_field = *table_links.element->child("payload");
            const auto &layout = *baked_field.element;
            const auto &locations_field = *layout.child("rows_68");
            const auto &transforms_field = *layout.child("rows_70");
            std::optional<View> baked;
            // MP +0xa0 与 SP +0x98 的原始加载器分别发布自己的 128 B 分区光照记录。
            if (!graph.resolve(zone, table_links.offset + baked_field.offset, baked, failure)) {
                return false;
            }
            if (!baked) {
                return true;
            }
            if (baked->size != layout.wire.size) {
                failure = {"unsupported_layout", "FF25 baked lighting header differs from the verified layout"};
                return false;
            }
            ff::ByteSpan fields;
            asset::SceneBakedLighting result;
            if (!graph.bytes(*baked, fields, failure)) {
                return false;
            }
            if (ff::zone::decode<std::uint32_t>(fields.subspan(layout.wire.at("partition_index"), 4)) != partition) {
                failure = {"invalid_content", "FF25 baked lighting header belongs to a different partition"};
                return false;
            }
            result.partition = partition;
            result.sample_count = ff::zone::decode<std::uint32_t>(fields.subspan(layout.wire.at("row_count"), 4));
            if (result.sample_count == 0) {
                return true;
            }
            std::optional<View> locations, transforms;
            if (!graph.resolve(*baked, locations_field.offset, locations, failure) ||
                !graph.resolve(*baked, transforms_field.offset, transforms, failure)) {
                return false;
            }
            if (!locations || !transforms ||
                locations->size != locations_field.stride * std::uint64_t(result.sample_count) ||
                transforms->size != transforms_field.stride * std::uint64_t(result.sample_count)) {
                failure = {"invalid_content", "FF25 baked lighting tables have inconsistent extents"};
                return false;
            }
            for (const auto &[name, format, dxgi, image] : {std::tuple{"descriptor_a", 40u, 26u, &result.lighting},
                     std::tuple{"descriptor_b", 6u, 28u, &result.high_bands}}) {
                const auto &texture = *layout.child(name);
                const auto &image_layout = *texture.element;
                std::optional<View> source;
                if (!graph.resolve(*baked, texture.offset + image_layout.child("payload")->offset, source, failure)) {
                    return false;
                }
                if (!source) {
                    failure = {"missing_dependency", "FF25 baked lighting volume has no resident pixel data"};
                    return false;
                }
                ff::ByteSpan pixels;
                const auto descriptor =
                    partition_texture_fields(fields.subspan(texture.offset, image_layout.wire.size), image_layout);
                if (!graph.bytes(*source, pixels, failure) ||
                    !iw_fastfile::read_baked_volume_image(
                        descriptor, pixels, static_cast<std::uint8_t>(format), dxgi, *image, failure, stop)) {
                    return false;
                }
            }
            std::optional<asset::AssetRef> zone_ref;
            if (!typed_record_ref(graph, zone, 42, 0x4bc2bdfe, references, zone_ref, failure)) {
                return false;
            }
            if (!zone_ref) {
                failure = {"dependency_unresolved", "FF25 baked lighting could not freeze its physical partition"};
                return false;
            }
            result.zone = std::move(*zone_ref);
            if (!result.valid()) {
                failure = {"unsupported_layout", "FF25 baked lighting pages do not match the verified paired layout"};
                return false;
            }
            // MP/SP 原始 t79/t80 分别使用静态变换和局部纹素地址；运动行仍保留为空项。
            ff::ByteSpan location_rows, transform_rows;
            if (!graph.bytes(*locations, location_rows, failure) ||
                !graph.bytes(*transforms, transform_rows, failure)) {
                return false;
            }
            result.samples.resize(result.sample_count);
            const std::array dimensions{result.lighting.width, result.lighting.height, result.lighting.depth};
            const auto &location_layout = *locations_field.element;
            const auto &transform_layout = transforms_field.element->wire;
            const auto &packing = location_layout.constants;
            const std::array shifts{packing.at("x_shift"), packing.at("y_shift"), packing.at("z_shift")};
            const std::array origin_masks{
                packing.at("x_origin_mask"), packing.at("y_origin_mask"), packing.at("z_origin_mask")};
            const std::array span_masks{
                packing.at("x_span_mask"), packing.at("y_span_mask"), packing.at("z_span_mask")};
            for (std::size_t index = 0; index < result.samples.size(); ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto location = location_rows.subspan(index * locations_field.stride, locations_field.stride);
                const auto origin =
                    ff::zone::decode<std::uint32_t>(location.subspan(location_layout.wire.at("origin"), 4));
                const auto span = ff::zone::decode<std::uint32_t>(location.subspan(location_layout.wire.at("span"), 4));
                const auto row = transform_rows.subspan(index * transforms_field.stride, transforms_field.stride);
                if ((origin >> packing.at("origin_reserved_shift")) || (span >> packing.at("span_reserved_shift")) ||
                    ff::zone::decode<std::uint16_t>(row.subspan(transform_layout.at("motion"), 2)) != 0) {
                    continue;
                }
                asset::SceneBakedSample sample;
                for (std::size_t axis = 0; axis < sample.rows.size(); ++axis) {
                    sample.origin[axis] = static_cast<std::uint16_t>((origin >> shifts[axis]) & origin_masks[axis]);
                    sample.span[axis] = static_cast<std::uint16_t>((span >> shifts[axis]) & span_masks[axis]);
                    if (std::uint32_t(sample.origin[axis]) + sample.span[axis] >= dimensions[axis]) {
                        failure = {"invalid_content", "FF25 baked lighting sample exceeds its source volume"};
                        return false;
                    }
                    auto &out = sample.rows[axis];
                    for (std::size_t component = 0; component < 3; ++component) {
                        out[component] = model::half_float(ff::zone::decode<std::uint16_t>(
                            row.subspan(transform_layout.at("axes") + (3 * axis + component) * 2, 2)));
                    }
                    out[3] = ff::zone::decode<float>(row.subspan(transform_layout.at("translation") + axis * 4, 4));
                    if (!std::ranges::all_of(out, [](float value) {
                        return std::isfinite(value);
                    })) {
                        failure = {"invalid_content", "FF25 baked lighting sample has a nonfinite transform"};
                        return false;
                    }
                }
                result.samples[index] = sample;
            }
            for (const auto &placement : placements) {
                if (placement.sample < result.samples.size() && result.samples[placement.sample]) {
                    result.placements.push_back(placement);
                }
            }
            if (std::ranges::find(preview.dependencies, result.zone) == preview.dependencies.end()) {
                preview.dependencies.push_back(result.zone);
            }
            preview.scene.baked_lighting.push_back(std::move(result));
            return true;
        }

        /** @brief 按原静态模型绘制的分区索引和区内采样选择，读取实际使用的烘焙体。 */
        bool collect_baked_placements(const ff::PackageGraph &graph,
            ff::zone::View world,
            const native::WorldSourceLayout &world_layout,
            const asset::SourceGeometryPreview &preview,
            BakedPlacements &by_partition,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using ff::zone::View;
            View models;
            const auto &draw = *world_layout.draw->element;
            const auto &baked_selector = *draw.child("baked_selectors");
            const auto &selector_layout = *baked_selector.element;
            const auto &collections = *draw.child("static_collections");
            if (!graph.subview(world, world_layout.draw->offset, draw.wire.size, models, failure)) {
                return false;
            }
            ff::ByteSpan model_fields;
            std::optional<View> selectors;
            if (!graph.bytes(models, model_fields, failure) ||
                !graph.resolve(models, baked_selector.offset, selectors, failure)) {
                return false;
            }
            const auto instance_count =
                ff::zone::decode<std::uint32_t>(model_fields.subspan(baked_selector.count_offset, 4));
            if (selectors && selectors->size != std::uint64_t(instance_count) * baked_selector.stride) {
                failure = {"invalid_content", "FF25 model lighting indirection size differs from the world table"};
                return false;
            }
            by_partition[0];
            if (selectors) {
                ff::ByteSpan selector_rows;
                if (!graph.bytes(*selectors, selector_rows, failure)) {
                    return false;
                }
                const auto &placements = preview.scene.model_instances;
                const auto &collection_layout = collections.element->wire;
                const auto ordinary = draw.constants.at("ordinary_kind");
                const auto sample_mask = selector_layout.constants.at("sample_mask");
                const auto partition_shift = selector_layout.constants.at("partition_shift");
                for (std::size_t n = 0; n < placements.size(); ++n) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto &payload = placements[n].payload;
                    if (payload.format != "ff25.placement") {
                        continue;
                    }
                    native::instance_pose::PlacementSnapshot source;
                    if (!native::instance_pose::read_placement(payload, source, failure)) {
                        return false;
                    }
                    const auto &row = source.collection.row.bytes;
                    if (row.size() != collection_layout.size ||
                        ff::zone::decode<std::uint16_t>(ff::ByteSpan(row).subspan(collection_layout.at("kind"), 2)) !=
                            ordinary ||
                        source.source_index >= instance_count) {
                        continue;
                    }
                    const auto value = ff::zone::decode<std::uint32_t>(selector_rows.subspan(
                        baked_selector.stride * source.source_index + selector_layout.wire.at("word"), 4));
                    // MP VS %158/%159/%174 与 SP VS %198/%199：高 11 位是 t81 分区，低 21 位是区内采样。
                    const auto partition = value >> partition_shift;
                    const auto sample = static_cast<std::uint32_t>(value & sample_mask);
                    if (sample != sample_mask && partition < world_layout.transient_count) {
                        by_partition[partition].push_back({static_cast<std::uint32_t>(n), sample});
                    }
                }
            }
            return true;
        }

        /** @brief 两组接收者按分区并集依次解码。各自保留原表顺序和可隔离诊断，不跨分区保存图。 */
        /** @brief 单次 World 读取的有序光照需求。只保存路由与接收索引，不持有外部分区图。 */
        struct WorldLightingRead {
            const ff::PackageGraph &graph;
            const catalog::IReferences &references;
            native::WorldTransientSources &transients;
            asset::SourceGeometryPreview &preview;
            std::stop_token stop;
            std::optional<ff::zone::View> world;
            native::WorldSourceLayout world_layout;
            BakedPlacements baked;
            SurfaceReceivers surfaces;
            ff::zone::View table;
            std::set<std::uint32_t> partitions;
            std::map<std::uint32_t, ff::ByteSpan> shared_vertices;

            bool report(const diagnostics::Failure &issue, const std::string &context, diagnostics::Failure &failure) {
                if (!asset::isolatable_content_error(issue.code) && !issue.code.starts_with("dependency_index_")) {
                    failure = issue;
                    return false;
                }
                preview.scene.diagnostics.push_back({issue.code, localization::Text(context) + issue.message});
                return true;
            }

            bool prepare(ff::zone::View header, diagnostics::Failure &failure) {
                if (!native::resolve_world_body(graph, header, world, failure)) {
                    return false;
                }
                if (!world) {
                    return true;
                }
                if (!native::world_source_layout(graph, *world, world_layout, failure)) {
                    return false;
                }
                diagnostics::Failure baked_failure, surface_failure;
                if (!collect_baked_placements(graph, *world, world_layout, preview, baked, baked_failure, stop)) {
                    if (!report(baked_failure, "FF25 baked lighting inputs: ", failure)) {
                        return false;
                    }
                    baked.clear();
                }
                if (!collect_lightmap_receivers(
                        graph, *world, world_layout, preview, table, surfaces, surface_failure, stop)) {
                    if (!report(surface_failure, "FF25 surface lightmap inputs: ", failure)) {
                        return false;
                    }
                    surfaces.clear();
                }
                for (const auto &[id, rows] : baked) {
                    partitions.insert(id);
                }
                for (const auto &[id, rows] : surfaces) {
                    partitions.insert(id);
                }
                return true;
            }
            bool through(std::uint32_t last, diagnostics::Failure &failure) {
                QCODEX_MEASURE_SCOPE(Ff25::PrepareMapBakedLighting);
                while (!partitions.empty() && *partitions.begin() <= last) {
                    const auto partition = *partitions.begin();
                    partitions.erase(partitions.begin());
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    native::WorldZoneSource source;
                    diagnostics::Failure issue;
                    if (!transients.resolve(*world, partition, source, issue)) {
                        if (!report(issue, std::format("FF25 lighting partition {}: ", partition), failure)) {
                            return false;
                        }
                        continue;
                    }
                    if (const auto it = baked.find(partition); it != baked.end()) {
                        diagnostics::Failure field_failure, volume_failure;
                        if (!read_probe_fields(source, partition, references, preview, field_failure) &&
                            !report(
                                field_failure, std::format("FF25 probe field partition {}: ", partition), failure)) {
                            return false;
                        }
                        if (!read_partition_baked_lighting(
                                source, partition, it->second, references, preview, volume_failure, stop) &&
                            !report(volume_failure,
                                std::format("FF25 baked lighting partition {}: ", partition),
                                failure)) {
                            return false;
                        }
                    }
                    if (const auto it = surfaces.find(partition); it != surfaces.end()) {
                        diagnostics::Failure lightmap_failure;
                        if (!read_partition_lightmaps(graph,
                                table,
                                world_layout,
                                source,
                                partition,
                                it->second,
                                shared_vertices,
                                references,
                                preview,
                                lightmap_failure,
                                stop) &&
                            !report(lightmap_failure,
                                std::format("FF25 surface lightmap partition {}: ", partition),
                                failure)) {
                            return false;
                        }
                    }
                }
                return true;
            }
        };

        /** @brief 解出原始不透明贴花分支的体积、坐标及遮罩衰减输入。 */
        asset::SceneDecalProjection decal_projection(ff::ByteSpan row, std::uint32_t index) {
            const auto word = [&](std::size_t offset) {
                return ff::zone::decode<std::uint32_t>(row.subspan(offset, 4));
            };
            const auto half = [&](std::size_t offset) {
                return model::half_float(ff::zone::decode<std::uint16_t>(row.subspan(offset, 2)));
            };
            const asset::Vec3 center{ff::zone::decode<float>(row.subspan(0, 4)),
                ff::zone::decode<float>(row.subspan(4, 4)),
                ff::zone::decode<float>(row.subspan(8, 4))};
            const auto packed_rotation = word(12), packed_extent = word(16), projection_flags = word(56);
            const auto missing_lane = packed_rotation >> 30;
            std::array<float, 4> rotation{};
            float squared = 0;
            std::size_t packed_lane = 0;
            // MP/SP GenerateDrawData 对同一 64 B 静态记录的三条分量执行 10+10+10+2 解包。
            for (std::size_t lane = 0; lane < rotation.size(); ++lane) {
                if (lane == missing_lane) {
                    continue;
                }
                const auto code = (packed_rotation >> (10 * packed_lane++)) & 1023;
                rotation[lane] = static_cast<float>(code) * 0x1.6abf46p-10f - 0x1.6a09e6p-1f;
                squared += rotation[lane] * rotation[lane];
            }
            rotation[missing_lane] = std::sqrt(1.0f - std::min(squared, 1.0f));
            const auto [x, y, z, w] = rotation;
            const auto facing_sign = ((projection_flags >> 26) & 1) == ((projection_flags >> 27) & 1) ? -1.0f : 1.0f;
            const asset::Vec3 depth{facing_sign * (1 - 2 * y * y - 2 * z * z),
                facing_sign * 2 * (w * z + x * y),
                facing_sign * 2 * (x * z - w * y)};
            const asset::Vec3 u{2 * (x * y - w * z), 1 - 2 * x * x - 2 * z * z, 2 * (y * z + x * w)};
            const asset::Vec3 v{2 * (x * z + w * y), 2 * (y * z - x * w), 1 - 2 * x * x - 2 * y * y};
            const asset::Vec3 extents{model::half_float(static_cast<std::uint16_t>((packed_extent << 4) & 32752)),
                model::half_float(static_cast<std::uint16_t>((packed_extent >> 7) & 32752)),
                model::half_float(static_cast<std::uint16_t>((packed_extent >> 22) << 5))};
            const auto transform_row = [&](const asset::Vec3 &axis, float scale, float shift) {
                const std::array<float, 3> normal{axis[0] * scale, axis[1] * scale, axis[2] * scale};
                return std::array{normal[0],
                    normal[1],
                    normal[2],
                    shift - (normal[0] * center[0] + normal[1] * center[1] + normal[2] * center[2])};
            };
            asset::SceneDecalProjection result;
            result.record_index = index;
            result.center = center;
            result.plane_radius = (std::max)(extents[1], extents[2]);
            result.distance_scale = half(56);
            result.distance_class = static_cast<std::uint8_t>((word(48) >> 28) & 3);
            // MP 0x8193626 / SP 0x8013263 对应的 b0[20] 三条原始长度倍率均为 1。
            result.projection_rows = {transform_row(u, 0.5f / extents[1], 0.5f),
                transform_row(v, 0.5f / extents[2], 0.5f),
                transform_row(depth, 1.0f / extents[0], 0.0f)};
            result.facing = depth;
            result.mask_uv = {{{half(24), half(26), half(32)}, {half(28), half(30), half(34)}}};
            result.surface_uv = {{{half(36), half(38), half(44)}, {half(40), half(42), half(46)}}};
            const auto packed_fade = word(52);
            result.opacity = static_cast<float>(packed_fade >> 24) / 255.0f;
            for (std::size_t axis = 0; axis < 3; ++axis) {
                const auto fade = (packed_fade >> (8 * axis)) & 255;
                result.edge_fade[axis] = fade == 0 ? -32700.0f : -255.0f / static_cast<float>(fade);
            }
            const auto packed_range = word(20);
            const auto lower = static_cast<float>(packed_range & 255) / 255.0f;
            const auto upper = static_cast<float>((packed_range >> 8) & 255) / 255.0f;
            const auto gain = half(22);
            result.mask_range = lower >= upper || gain <= 0 ? asset::Vec3{0, 1, 1} : asset::Vec3{lower, upper, gain};
            return result;
        }

        /** @brief 共享同一地图各贴花分区实际选用的代码遮罩及其来源图。 */
        struct WorldDecalCodeMask {
            ff::PackageRequest &request;
            const asset::AssetRef &world;
            std::shared_ptr<const ff::PackageGraph> graph;
            std::optional<asset::SceneDecalTexture> texture;
        };

        /** @brief 读取指定分区的普通静态颜色和表面投影，使用 World 的原全局材质表。 */
        bool read_world_partition_decals(const ff::PackageGraph &graph,
            ff::zone::View world,
            const native::FeatureField &world_decals,
            const native::WorldZoneSource &source,
            std::uint32_t partition,
            const catalog::IReferences &references,
            const native::StreamReader &extract,
            const asset::ImageReadOptions &image_options,
            auto &preview,
            WorldDecalCodeMask &code_mask,
            const asset::SceneProjectionSelection &select_projection,
            std::map<std::string, asset::SceneDecalTexture> &textures,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using ff::zone::View;
            const auto &owner = *source.graph;
            const auto zone = source.root;
            const auto *layout = native::world_partition_layout(owner, zone, failure);
            if (!layout) {
                return false;
            }
            const auto &decal_field = *layout->child("decals");
            const auto &instances = *decal_field.element->child("instances");
            std::optional<View> decals, rows, material_table, mask_table;
            if (!owner.resolve(zone, decal_field.offset, decals, failure) ||
                (decals && !owner.resolve(*decals, instances.offset, rows, failure))) {
                return false;
            }
            if (!decals || !rows) {
                return true;
            }
            if (decals->size != decal_field.element->wire.size) {
                failure = {"unsupported_layout", "FF25 map decal header differs from the verified static zone table"};
                return false;
            }
            ff::ByteSpan world_bytes, header_bytes, row_bytes;
            if (!graph.bytes(world, world_bytes, failure) || !owner.bytes(*decals, header_bytes, failure) ||
                !owner.bytes(*rows, row_bytes, failure)) {
                return false;
            }
            const auto count = ff::zone::decode<std::uint32_t>(header_bytes.subspan(instances.count_offset, 4));
            const auto &material_slots = *world_decals.element->child("materials");
            const auto &mask_slots = *world_decals.element->child("masks");
            const auto &material_ref = *material_slots.element->child("material");
            const auto &mask_ref = *mask_slots.element->child("mask");
            const auto material_count = ff::zone::decode<std::uint32_t>(
                world_bytes.subspan(world_decals.offset + material_slots.count_offset, 4));
            const auto mask_count =
                ff::zone::decode<std::uint32_t>(world_bytes.subspan(world_decals.offset + mask_slots.count_offset, 4));
            if (count == 0 || material_count == 0) {
                return true;
            }
            if (!graph.resolve(world, world_decals.offset + material_slots.offset, material_table, failure) ||
                (mask_count && !graph.resolve(world, world_decals.offset + mask_slots.offset, mask_table, failure))) {
                return false;
            }
            if (std::uint64_t(count) * instances.stride != row_bytes.size() || !material_table ||
                material_table->size != std::uint64_t(material_count) * material_slots.stride ||
                (mask_count && (!mask_table || mask_table->size != std::uint64_t(mask_count) * mask_slots.stride))) {
                failure = {"invalid_content", "FF25 map decal tables have inconsistent extents"};
                return false;
            }
            asset::SceneDecals result;
            result.source_count = count;
            result.partition = partition;
            struct ImageSet {
                std::optional<std::uint32_t> index;
                bool additive_normal = false;
            };
            std::map<std::pair<std::uint32_t, std::uint32_t>, ImageSet> image_sets;
            std::set<std::string> loaded_textures;
            std::optional<diagnostics::Failure> image_issue, stream_issue, code_mask_issue;
            const auto bind = [&](View target,
                                  std::uint32_t kind,
                                  std::uint32_t type,
                                  asset::AssetRef &ref,
                                  diagnostics::Failure &failure) {
                std::optional<asset::AssetRef> resolved;
                if (!typed_record_ref(graph, target, kind, type, references, resolved, failure)) {
                    return false;
                }
                if (!resolved) {
                    failure = {"dependency_unresolved", "FF25 map decal input could not be frozen"};
                    return false;
                }
                ref = std::move(*resolved);
                return true;
            };
            const auto read_texture = [&](View image, asset::AssetRef &ref, diagnostics::Failure &failure) {
                if (!bind(image, 14, 0xb35135fa, ref, failure)) {
                    return false;
                }
                const auto saved = textures.find(ref.asset_id);
                if (saved != textures.end() && saved->second.source != ref) {
                    failure = {"source_changed", "FF25 decal image source differs between map partitions"};
                    return false;
                }
                if (loaded_textures.contains(ref.asset_id)) {
                    return true;
                }
                if (saved != textures.end()) {
                    loaded_textures.insert(ref.asset_id);
                    result.textures.push_back(saved->second);
                    return true;
                }
                native::ImageInput image_input;
                auto pixels = std::make_shared<asset::ImageData>();
                if (!native::image_input(graph, image, image_input, failure, stop) ||
                    !native::read_image(image_input, image_options, extract, *pixels, failure, stop)) {
                    if (failure.code == "invalid_stream") {
                        failure.message = localization::Text(std::format("Image {}: ", ref.asset_id)) + failure.message;
                    }
                    return false;
                }
                if (pixels->diagnostic) {
                    failure = {pixels->diagnostic->code, pixels->diagnostic->message};
                    return false;
                }
                loaded_textures.insert(ref.asset_id);
                asset::SceneDecalTexture texture{ref, std::move(pixels)};
                textures.emplace(ref.asset_id, texture);
                result.textures.push_back(std::move(texture));
                return true;
            };
            const auto read_image_slot =
                [&](View owner, std::size_t slot, std::optional<View> &image, asset::AssetRef &ref) {
                if (!graph.asset_field(owner, slot, 14, image, failure)) {
                    return false;
                }
                if (!image) {
                    failure = {
                        "missing_dependency", std::format("FF25 map decal image slot {} has no bound image", slot)};
                    return false;
                }
                return read_texture(*image, ref, failure);
            };
            const auto retain_input_issue = [](diagnostics::Failure &problem,
                                                std::optional<diagnostics::Failure> &issue) {
                if (!asset::isolatable_content_error(problem.code) && problem.code != "unsupported_image_format" &&
                    problem.code != "invalid_stream" && !problem.code.starts_with("dependency_index_")) {
                    return false;
                }
                if (!issue) {
                    issue = std::move(problem);
                }
                problem = {};
                return true;
            };
            const auto retain_image_issue = [&](diagnostics::Failure &problem) {
                return retain_input_issue(problem, problem.code == "invalid_stream" ? stream_issue : image_issue);
            };
            const auto read_code_mask = [&](asset::AssetRef &ref) {
                if (!code_mask.texture) {
                    // MP 08193502–14 / SP 08013142–51 将原 $white 的句柄写入 DecalVolumeCsConstants +0x124。
                    constexpr auto white_key = 0x3c29eeff15212c37ull;
                    View image;
                    native::ImageInput input;
                    asset::SceneDecalTexture texture;
                    auto pixels = std::make_shared<asset::ImageData>();
                    if (!open_map_codepost_image(code_mask.request,
                            references,
                            code_mask.world,
                            white_key,
                            code_mask.graph,
                            image,
                            texture.source,
                            failure) ||
                        !native::image_input(*code_mask.graph, image, input, failure, stop) ||
                        !native::read_image(input, {}, extract, *pixels, failure, stop)) {
                        return false;
                    }
                    const auto &payload = pixels->native_payload();
                    if (pixels->diagnostic || pixels->dimension != asset::ImageDimension::d2 ||
                        pixels->dxgi_format != 29 || pixels->width != 1 || pixels->height != 1 || pixels->depth != 1 ||
                        pixels->array_layers != 1 || pixels->selected_mip != 0 || payload.size() != 4 ||
                        !std::ranges::all_of(payload, [](std::uint8_t value) {
                        return value == 255;
                    })) {
                        failure = {"invalid_content", "FF25 decal default mask differs from the original white image"};
                        return false;
                    }
                    texture.image = std::move(pixels);
                    code_mask.texture = std::move(texture);
                }
                ref = code_mask.texture->source;
                if (loaded_textures.insert(ref.asset_id).second) {
                    result.textures.push_back(*code_mask.texture);
                }
                return true;
            };
            const auto read_projected_normal =
                [&](View material, asset::SceneDecalImages &input, diagnostics::Failure &failure) {
                const auto *profile = graph.model_layouts(material, failure);
                if (!profile) {
                    return false;
                }
                const auto *layout = profile->features.root_for_extent(125, material.size);
                if (!layout) {
                    failure = {"unsupported_layout", "FF25 decal projected normal uses an unsupported material layout"};
                    return false;
                }
                const auto &surface = *layout->child("asset_10");
                std::optional<View> image;
                if (!graph.asset_field(material, surface.offset, surface.kind, image, failure)) {
                    return false;
                }
                if (!image) {
                    failure = {"missing_dependency", "FF25 decal projected normal has no bound surface image"};
                    return false;
                }
                ff::ByteSpan header;
                if (!graph.bytes(*image, header, failure)) {
                    return false;
                }
                const auto *image_profile = graph.model_layouts(*image, failure);
                if (!image_profile) {
                    return false;
                }
                const auto &wire = image_profile->image.root;
                const auto format = wire.at("internal_format");
                // 物理 MP／SP 表面图使用线性 BC7，原 global 图像也使用线性 RGBA8。
                const auto &options = layout->constants;
                if (header.size() != wire.size ||
                    (header[format] != options.at("projected_bc7") &&
                        header[format] != options.at("projected_rgba8"))) {
                    failure = {
                        "unsupported_image_format", "FF25 decal projected normal uses an unsupported surface format"};
                    return false;
                }
                asset::AssetRef source;
                if (!read_texture(*image, source, failure)) {
                    return false;
                }
                // MP 08195b94 / SP 08015944 read the image word at +0x1c. The compute shader
                // publishes byte 2 as the strength for the centered G/A pair (DrawData +208).
                const auto channels = wire.at("water_surface_channels");
                input.surface_image = std::move(source);
                input.projected_normal_strength = static_cast<float>(header[channels + 2]) / 255.0f;
                input.projected_gloss_range = asset::Vec2{
                    static_cast<float>(header[channels]) / 255.0f, static_cast<float>(header[channels + 1]) / 255.0f};
                return true;
            };
            for (std::uint32_t index = 0; index < count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto &wire = instances.element->wire;
                const auto row = row_bytes.subspan(std::size_t(index) * instances.stride, instances.stride);
                const auto packed = ff::zone::decode<std::uint32_t>(row.subspan(wire.at("packed"), 4));
                const auto material_index = packed & 0x3fff;
                const auto mask_index = (packed >> 14) & 0xfff;
                const auto normal_blend = (packed >> 26) & 3;
                const auto instance_flags = ff::zone::decode<std::uint32_t>(row.subspan(wire.at("flags"), 4));
                // MP/SP GenerateDrawData 在 4095 分支选择 b0[18].y，在两者分别核过 CPU 代码图像写入。
                constexpr auto use_code_mask = 4095u;
                if (material_index >= material_count || (mask_index != use_code_mask && mask_index >= mask_count) ||
                    (packed & 0x40000000) || (instance_flags & 0x01000000)) {
                    continue;
                }
                const auto distance_class = (packed >> 28) & 3;
                if (distance_class >= 3) {
                    continue;
                }
                auto projection = decal_projection(row, index);
                if (select_projection && !select_projection(asset::projection_bounds(projection))) {
                    continue;
                }
                auto [entry, inserted] = image_sets.try_emplace({material_index, mask_index});
                if (inserted) {
                    std::optional<View> wrapper, material, mask;
                    if (!graph.asset_field(*material_table,
                            std::size_t(material_index) * material_slots.stride + material_ref.offset,
                            material_ref.kind,
                            wrapper,
                            failure) ||
                        (mask_index != use_code_mask &&
                            !graph.asset_field(*mask_table,
                                std::size_t(mask_index) * mask_slots.stride + mask_ref.offset,
                                mask_ref.kind,
                                mask,
                                failure))) {
                        return false;
                    }
                    if (!wrapper || (mask_index != use_code_mask && !mask)) {
                        continue;
                    }
                    const native::MaterialLayouts *material_layouts;
                    if (!native::material_layouts(graph, *wrapper, material_layouts, failure)) {
                        return false;
                    }
                    const auto *material_root = material_layouts->for_size(wrapper->size);
                    if (!material_root) {
                        continue;
                    }
                    ff::ByteSpan material_header;
                    if (!graph.bytes(*wrapper, material_header, failure)) {
                        return false;
                    }
                    if (ff::zone::decode<std::uint64_t>(
                            material_header.subspan(material_root->at("technique_discriminator"), 8)) !=
                        material_layouts->decal_discriminator) {
                        continue;
                    }
                    if (!graph.asset_field(*wrapper, material_root->at("technique"), 125, material, failure)) {
                        return false;
                    }
                    if (!material) {
                        continue;
                    }
                    const auto *profile = graph.model_layouts(*material, failure);
                    if (!profile) {
                        return false;
                    }
                    const auto *decal_layout = profile->features.root_for_extent(125, material->size);
                    if (!decal_layout) {
                        continue;
                    }
                    ff::ByteSpan material_bytes;
                    if (!graph.bytes(*material, material_bytes, failure)) {
                        return false;
                    }
                    const auto flags = ff::zone::decode<std::uint32_t>(
                        material_bytes.subspan(decal_layout->wire.at("projection_flags"), sizeof(std::uint32_t)));
                    if (!(flags & decal_layout->constants.at("allowed_projection_mask")) ||
                        (flags & decal_layout->constants.at("disabled_projection_mask"))) {
                        continue;
                    }
                    asset::SceneDecalImages input;
                    if (!bind(*wrapper, 10, 0xd2e4d060, input.material_binding, failure) ||
                        !bind(*material, 125, 0x92fcdf29, input.material, failure) ||
                        (mask && !bind(*mask, 126, 0xe6e4f168, input.mask, failure))) {
                        return false;
                    }
                    if (!mask) {
                        if (code_mask_issue) {
                            continue;
                        }
                        if (!read_code_mask(input.mask_image)) {
                            if (!retain_input_issue(failure, code_mask_issue)) {
                                return false;
                            }
                            continue;
                        }
                        input.mask_origin = asset::SceneDecalMaskOrigin::code_image;
                    }
                    // MP 0x81967d0/0x8195b80 与 SP 0x8016580/0x8015930 对应到 DrawData +64/+72/+252。
                    std::optional<View> image;
                    if (!read_image_slot(*material, 24, image, input.coverage_image) ||
                        (mask && !read_image_slot(*mask, 8, image, input.mask_image))) {
                        if (!retain_image_issue(failure)) {
                            return false;
                        }
                        continue;
                    }
                    if (flags & 4) {
                        std::optional<View> color;
                        if (read_image_slot(*material, 8, color, input.color_image) &&
                            read_image_slot(*material, 32, image, input.modulation_image)) {
                            ff::ByteSpan header;
                            if (!graph.bytes(*color, header, failure)) {
                                return false;
                            }
                            // 原 DrawData +188 来自颜色图头 +0x1c 的低两字节。
                            if (header.size() == 64) {
                                input.projected_reflectance_range = asset::Vec2{
                                    static_cast<float>(header[28]) / 255.0f, static_cast<float>(header[29]) / 255.0f};
                            }
                        } else {
                            if (!retain_image_issue(failure)) {
                                return false;
                            }
                            input.color_image = {};
                            input.modulation_image = {};
                        }
                    }
                    if (flags & 8) {
                        diagnostics::Failure source_failure;
                        if (!read_projected_normal(*material, input, source_failure) &&
                            !retain_image_issue(source_failure)) {
                            failure = std::move(source_failure);
                            return false;
                        }
                    }
                    if (input.color_image.asset_id.empty() && input.surface_image.asset_id.empty()) {
                        continue;
                    }
                    for (std::size_t channel = 0; channel < input.modulation_color.size(); ++channel) {
                        input.modulation_color[channel] = static_cast<float>(material_bytes[0x54 + channel]) / 255;
                    }
                    entry->second.index = static_cast<std::uint32_t>(result.images.size());
                    entry->second.additive_normal = (flags & 1) != 0;
                    result.images.push_back(std::move(input));
                }
                if (entry->second.index) {
                    projection.images = *entry->second.index;
                    if (normal_blend == 1 || (normal_blend != 0 && entry->second.additive_normal)) {
                        // MP PS6e91 %2629–2655 与 SP PS010a %2623–2649 在插值前只向源 XY 加投影分量。
                        projection.normal_mode = asset::SceneDecalNormalMode::add_in_source_plane;
                    }
                    result.volumes.push_back(std::move(projection));
                }
            }
            if (result.volumes.empty()) {
                if (select_projection && image_sets.empty()) {
                    return true;
                }
                if (code_mask_issue) {
                    failure = std::move(*code_mask_issue);
                } else if (stream_issue) {
                    failure = std::move(*stream_issue);
                } else if (image_issue) {
                    failure = std::move(*image_issue);
                } else {
                    failure = {"unsupported_layout", "FF25 partition has no supported static decal projection"};
                }
                return false;
            }
            std::optional<asset::AssetRef> zone_ref;
            if (!typed_record_ref(owner, zone, 42, 0x4bc2bdfe, references, zone_ref, failure)) {
                return false;
            }
            if (!zone_ref) {
                failure = {"dependency_unresolved", "FF25 decal partition could not bind a native occurrence"};
                return false;
            }
            result.zone = std::move(*zone_ref);
            if (!result.valid()) {
                failure = {
                    "unsupported_layout", "FF25 map decal parameters are outside the verified projection ranges"};
                return false;
            }
            const auto retain = [&](const asset::AssetRef &ref) {
                if (std::ranges::find(preview.dependencies, ref) == preview.dependencies.end()) {
                    preview.dependencies.push_back(ref);
                }
            };
            retain(result.zone);
            loaded_textures.clear();
            for (const auto &input : result.images) {
                retain(input.material_binding);
                retain(input.material);
                if (!input.mask.asset_id.empty()) {
                    retain(input.mask);
                }
                for (const auto *ref : {&input.color_image,
                         &input.coverage_image,
                         &input.modulation_image,
                         &input.mask_image,
                         &input.surface_image}) {
                    if (!ref->asset_id.empty()) {
                        retain(*ref);
                        loaded_textures.insert(ref->asset_id);
                    }
                }
            }
            std::erase_if(result.textures, [&](const asset::SceneDecalTexture &texture) {
                return !loaded_textures.contains(texture.source.asset_id);
            });
            for (const auto *issue : {&image_issue, &stream_issue}) {
                if (*issue) {
                    preview.scene.diagnostics.push_back({(*issue)->code,
                        localization::Text(std::format("FF25 decal image partition {}: ", partition)) +
                            (*issue)->message});
                }
            }
            if (code_mask_issue) {
                preview.scene.diagnostics.push_back({code_mask_issue->code,
                    localization::Text(std::format("FF25 decal code mask partition {}: ", partition)) +
                        code_mask_issue->message});
            }
            preview.scene.decals.push_back(std::move(result));
            return true;
        }

        /** @brief 按已绑定的真实世界表面分区准备贴花，区内保留原始记录号。 */
        bool read_world_decals(const ff::PackageGraph &graph,
            ff::zone::View header,
            const catalog::IReferences &references,
            native::WorldTransientSources &transients,
            const native::StreamReader &extract,
            std::optional<std::uint32_t> native_max_edge,
            auto &preview,
            WorldDecalCodeMask &code_mask,
            const asset::SceneProjectionSelection &select_projection,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using ff::zone::View;
            std::optional<View> world;
            if (!native::resolve_world_body(graph, header, world, failure)) {
                return false;
            }
            if (!world) {
                return true;
            }
            native::WorldSourceLayout world_layout;
            if (!native::world_source_layout(graph, *world, world_layout, failure)) {
                return false;
            }
            std::set<std::uint32_t> partitions{0};
            const auto &inputs = *world_layout.draw_inputs->element;
            const auto &partition_table = *inputs.child("surface_partitions");
            View table;
            std::optional<View> zone_ids;
            if (!graph.subview(*world, world_layout.draw_inputs->offset, inputs.wire.size, table, failure) ||
                !graph.resolve(table, partition_table.offset, zone_ids, failure)) {
                return false;
            }
            if (zone_ids) {
                ff::ByteSpan ids;
                if (!graph.bytes(*zone_ids, ids, failure)) {
                    return false;
                }
                for (const auto &placement : preview.scene.instances) {
                    const auto &mesh = preview.scene.meshes[placement.mesh_index];
                    if (mesh.payload.format != "ff25.world_mesh") {
                        continue;
                    }
                    if (mesh.surface_index >= ids.size() / partition_table.stride) {
                        failure = {"invalid_content", "FF25 decal receiver has no original partition"};
                        return false;
                    }
                    partitions.insert(ff::zone::decode<std::uint16_t>(
                        ids.subspan(partition_table.stride * mesh.surface_index, sizeof(std::uint16_t))));
                }
            }
            // 只在本次同步地图读取内复用已从相同冻结来源取得的完整原生 mip。
            std::map<std::string, asset::SceneDecalTexture> textures;
            asset::ImageReadOptions image_options;
            image_options.native_max_edge = native_max_edge;
            for (const auto partition : partitions) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (partition >= world_layout.transient_count) {
                    failure = {"invalid_content", "FF25 decal partition exceeds the World table"};
                    return false;
                }
                native::WorldZoneSource source;
                diagnostics::Failure zone_failure;
                if (!transients.resolve(*world, partition, source, zone_failure) ||
                    !read_world_partition_decals(graph,
                        *world,
                        *world_layout.decals,
                        source,
                        partition,
                        references,
                        extract,
                        image_options,
                        preview,
                        code_mask,
                        select_projection,
                        textures,
                        zone_failure,
                        stop)) {
                    if (!asset::isolatable_content_error(zone_failure.code) &&
                        zone_failure.code != "unsupported_image_format" &&
                        !zone_failure.code.starts_with("dependency_index_")) {
                        failure = std::move(zone_failure);
                        return false;
                    }
                    preview.scene.diagnostics.push_back({zone_failure.code,
                        localization::Text(std::format("FF25 static decal partition {}: ", partition)) +
                            zone_failure.message});
                }
            }
            return true;
        }

        /** @brief 从已选择的碰撞图材质和可选序列冻结一套天空图集。 */
    } // namespace
    bool read_map_layers(ff::PackageRequest &request,
        const ff::PackageGraph &graph,
        ff::zone::View header,
        std::uint64_t key,
        const catalog::IReferences &references,
        native::WorldTransientSources &transients,
        const native::StreamReader &extract,
        const native::StreamReader &images,
        const asset::SceneReadOptions &options,
        native::WorldTerrainInputs *terrain_inputs,
        asset::SourceScene &result,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::vector<std::shared_ptr<const asset::ISourceLease>> leases;
        const auto retain = [&](const ff::PackageGraph &companion, const asset::AssetRef &ref) {
            result.dependencies.push_back(ref);
            companion.append_equivalent_dependencies(result.dependencies);
            leases.push_back(companion.source_lease());
            for (const auto &zone : companion.zones()) {
                for (const auto &part : zone.source.components) {
                    const auto it = std::ranges::find(result.components, part.path, &asset::SourceComponent::path);
                    if (it == result.components.end()) {
                        result.components.push_back(part);
                    } else if (it->revision != part.revision || it->size != part.size) {
                        failure = {"source_changed", "Map layer component changed"};
                        return false;
                    }
                }
            }
            return true;
        };
        const auto open = [&](std::uint32_t type, native::WorldZoneSource &item, asset::AssetRef &ref) {
            return open_world_companion(
                       request, references, result.asset, key, type, item.graph, item.root, ref, failure) &&
                (!item.graph || retain(*item.graph, ref));
        };
        if (terrain_inputs) {
            auto &[terrain, height, cutout] = *terrain_inputs;
            asset::AssetRef terrain_ref, height_ref, cutout_ref, page_ref;
            if (!open(0x77f1b323, terrain, terrain_ref)) {
                return false;
            }
            if (terrain.graph) {
                auto &data = result.scene.terrain_texture_bindings.emplace();
                if (!prepare_world_terrain_texture_bindings(
                        *terrain.graph, terrain.root, terrain_ref, references, options, images, data, failure, stop)) {
                    return false;
                }
                for (const auto &image : data.images) {
                    if (image) {
                        result.dependencies.push_back(*image);
                    }
                }
                if (data.enabled) {
                    const auto *profile = native::terrain_layout(*terrain.graph, terrain.root, failure);
                    if (!profile || !open(0xfbec5dca, height, height_ref)) {
                        return false;
                    }
                    if (!height.graph) {
                        failure = {"missing_dependency", "Map terrain has no height source"};
                        return false;
                    }
                    const auto &constants = profile->child("chunks")->element->constants;
                    if (const auto kind = constants.find("cutout_asset"); kind != constants.end() &&
                        !open(static_cast<std::uint32_t>(kind->second), cutout, cutout_ref)) {
                        return false;
                    }
                    if (!native::read_world_terrain_high_lod(
                            *terrain.graph, terrain.root, data.high_lod_topology, failure, stop) ||
                        !native::read_world_height_source(*height.graph,
                            height.root,
                            height_ref,
                            extract,
                            data.height_source.emplace(),
                            failure,
                            stop) ||
                        !native::freeze_world_terrain(*terrain.graph,
                            terrain.root,
                            *profile,
                            cutout.graph.get(),
                            cutout.root,
                            data,
                            failure,
                            stop)) {
                        return false;
                    }
                    native::WorldZoneSource pages;
                    if (!open(0x188b37fe, pages, page_ref)) {
                        return false;
                    }
                    if (pages.graph &&
                        !native::read_world_virtual_texture_source(*pages.graph,
                            pages.root,
                            page_ref,
                            extract,
                            true,
                            result.scene.virtual_texture.emplace(),
                            failure,
                            stop)) {
                        return false;
                    }
                }
            }
        } else if (options.static_decals) {
            WorldDecalCodeMask mask{request, result.asset};
            if (!read_world_decals(graph,
                    header,
                    references,
                    transients,
                    images,
                    options.image_options.native_max_edge,
                    result,
                    mask,
                    {},
                    failure,
                    stop) ||
                (mask.texture && !retain(*mask.graph, mask.texture->source))) {
                return false;
            }
        }
        if (!leases.empty()) {
            result.lease = std::make_shared<WorldCompanionLease>(std::move(result.lease), std::move(leases));
        }
        return true;
    }
    bool GeometryPreviewReader::read(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        const asset::GeometryPreviewOptions &requested,
        asset::GeometryPreviewSource &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const catalog::IReferences *references) const {
        QCODEX_MEASURE_SCOPE(Ff25::GeometryPreview);
        const auto &progress = std::visit([](const auto &options) -> const asset::GeometryReadProgressSink & {
            return options.read_progress;
        }, requested);
        const auto *model_options = std::get_if<asset::ModelReadOptions>(&requested);
        const auto dependency_selection = !model_options
            ? ff::PackageRequest::DependencySelection::map_catalog
            : model_options->native_fields ? ff::PackageRequest::DependencySelection::unique
                                           : ff::PackageRequest::DependencySelection::equal_values;
        // 实际预览材质读取借用严格离线程序源，等值核验的输入租约由结果拥有。
        const auto *scene_options = std::get_if<asset::SceneReadOptions>(&requested);
        if (scene_options && scene_options->vehicle_track_phases) {
            operation_failure = {"scene_track_phase_unavailable", "This source has no track phase binding"};
            return false;
        }
        if (scene_options && !scene_options->vehicle_track_motion.empty()) {
            operation_failure = {"scene_track_motion_unavailable", "This source has no track motion graph"};
            return false;
        }
        if (scene_options && scene_options->environment_member) {
            operation_failure = {
                "scene_environment_unavailable", "This source has no selectable world environment member table"};
            return false;
        }
        ff::PackageRequest request(packages,
            installation,
            references,
            stop,
            progress,
            dependency_selection);
        std::optional<asset::GeometryPreviewSource> prepared;
        asset::GeometryPreviewSource initial_value;
        diagnostics::Failure initial_failure;
        bool structure_headers_consulted = false;
        const bool initial = candidate(installation,
            ref,
            requested,
            initial_value,
            initial_failure,
            stop,
            true,
            request,
            references,
            &structure_headers_consulted);
        if (initial) {
            prepared = std::move(initial_value);
            const auto *partial = std::get_if<std::shared_ptr<const asset::SourceGeometryPreview>>(&*prepared);
            if (!partial) {
                operation_output = std::move(*prepared);
                return true;
            }
            const auto &units = (*partial)->coverage.units;
            const auto geometry = [](const auto &unit) {
                return unit.capability == "geometry";
            };
            // 独立重读只补原文件中的几何；材质或运行帧能力的诊断仍随原场景发布。
            const auto geometry_ready = [&](const auto &unit) {
                if (unit.capability == "native_material" || unit.capability == "material_source" ||
                    unit.capability == "frame_deformation") {
                    return true;
                }
                // 未实现的摆放语义不会因独立解析而恢复；保留其诊断，避免重复解码已有的整图几何。
                if (unit.capability == "placement" && unit.diagnostic && unit.diagnostic->code == "semantic_unknown") {
                    return true;
                }
                return !unit.diagnostic && (!geometry(unit) || unit.mesh.has_value());
            };
            const auto unresolved = std::ranges::count_if(units, [&](const auto &unit) {
                return !geometry_ready(unit);
            });
            QCODEX_MEASURE_COUNT(Ff25::FallbackUnresolvedSourceUnits, unresolved);
            if (unresolved == 0 && std::ranges::any_of(units, geometry)) {
                operation_output = std::move(*prepared);
                return true;
            }
            // 两种世界根读取只在有序解析的外部结构头查询上有区别。读取未触及该查询，
            // 后续几何仍使用原冻结目录、相同可见范围和相同原生材料摆放判定。
            if (scene_options && !structure_headers_consulted && request.stable_dependency_resolution()) {
                QCODEX_MEASURE_COUNT(Ff25::EquivalentWorldGeometryReplaysOmitted, 1);
                operation_output = std::move(*prepared);
                return true;
            }
        } else if (!asset::isolatable_content_error(initial_failure.code)) {
            operation_failure = initial_failure;
            return false;
        }
        if (!prepared) {
            asset::GeometryPreviewSource read_1;
            if (!candidate(installation, ref, requested, read_1, operation_failure, stop, false, request, references)) {
                return false;
            }
            operation_output = std::move(read_1);
            return true;
        }
        auto probe_options = requested;
        std::visit([](auto &options) {
            options.materials = false;
            options.shaders = false;
            options.images = false;
            options.all_images = false;
            options.inspect_materials = false;
            options.discover_references = false;
        }, probe_options);
        std::shared_ptr<const asset::ISourceLease> original_proof, probe_proof;
        bool retained = false;
        // 已准备的来源只持有实际结果和输入租约。独立比较前释放前一策略保留的解码图。
        request.release_read_graphs();
        {
            using Key = std::tuple<std::string,
                std::string,
                std::optional<std::uint32_t>,
                std::optional<std::uint32_t>,
                std::optional<std::uint32_t>,
                std::optional<std::uint32_t>>;
            const auto key = [](const asset::GeometryUnit &unit) -> Key {
                return {unit.asset.asset_id, unit.object, unit.lod, unit.surface, unit.material_slot, unit.instance};
            };
            const auto available_geometry = [](const asset::GeometryUnit &unit) {
                return unit.mesh && !unit.diagnostic && unit.capability == "geometry";
            };
            std::map<Key, std::vector<asset::AssetRef>> available;
            {
                const auto baseline = std::get<std::shared_ptr<const asset::SourceGeometryPreview>>(*prepared);
                for (const auto &unit : baseline->coverage.units) {
                    if (stop.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (available_geometry(unit)) {
                        available[key(unit)].push_back(unit.asset);
                    }
                }
                if (!model_options) {
                    // 整图比较只保留原覆盖身份和来源租约，随后释放第一份几何、外观与图像。
                    original_proof = baseline->lease;
                    prepared.reset();
                }
            }

            asset::GeometryPreviewSource probe;
            if (!candidate(installation, ref, probe_options, probe, operation_failure, stop, false, request, nullptr)) {
                return false;
            }
            if (const auto *partial = std::get_if<std::shared_ptr<const asset::SourceGeometryPreview>>(&probe)) {
                retained = true;
                for (const auto &unit : (*partial)->coverage.units) {
                    if (stop.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (!available_geometry(unit)) {
                        continue;
                    }
                    const auto found = available.find(key(unit));
                    if (found == available.end() ||
                        std::ranges::find(found->second, unit.asset) == found->second.end()) {
                        retained = false;
                        break;
                    }
                }
                if (retained && prepared) {
                    operation_output = std::move(*prepared);
                    return true;
                }
            }
            probe_proof = std::visit([](const auto &value) {
                return value->lease;
            }, probe);
            if (!probe_proof->verify(operation_failure)) {
                return false;
            }
        }

        // 独立几何探查和覆盖索引已释放。按原比较结果重读实际选中的路线，并复核两次原来源。
        prepared.reset();
        request.release_read_graphs();
        if (original_proof && !original_proof->verify(operation_failure)) {
            return false;
        }
        if (stop.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        asset::GeometryPreviewSource selected;
        if (!candidate(
                installation, ref, requested, selected, operation_failure, stop, retained, request, references)) {
            return false;
        }
        if ((original_proof && !original_proof->verify(operation_failure)) || !probe_proof->verify(operation_failure)) {
            return false;
        }
        if (stop.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(selected);
        return true;
    }

    bool GeometryPreviewReader::candidate(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        const asset::GeometryPreviewOptions &requested,
        asset::GeometryPreviewSource &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool dependencies,
        ff::PackageRequest &request,
        const catalog::IReferences *references,
        bool *structure_headers_consulted) const {
        QCODEX_MEASURE_SCOPE(Ff25::GeometryPreviewCandidate);
        qcodex::asset_readers::ff25::catalog_detail::Occurrence target;
        if (!occurrence(ref, target, operation_failure)) {
            return false;
        }
        const auto *model_options = std::get_if<asset::ModelReadOptions>(&requested);
        const bool model = model_options != nullptr;
        const bool surface_set = model && target.type == 0xc69eb639u;
        const bool composite = !model && target.type == 0xf2af5147u;
        if (!surface_set && !composite && target.type != (model ? 0xddc67364u : 0x02dbd7a1u)) {
            operation_failure =
                diagnostics::Failure{"unsupported_asset", "Occurrence has no requested geometry preview reader"};
            return false;
        }
        const auto scope = model ? ff::zone::Scope{ff::zone::Scope::Mode::available,
                                       target.type,
                                       false,
                                       static_cast<std::size_t>(target.ordinal),
                                       true}
                                 : ff::zone::Scope{.mode = ff::zone::Scope::Mode::complete, .isolate_failures = true};
        const auto &progress = std::visit([](const auto &options) -> const asset::GeometryReadProgressSink & {
            return options.read_progress;
        }, requested);
        native::ReadStage open_source(progress, asset::GeometryReadPhase::source, 1);
        std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::PackageGraph> graph;
        if (!request.open(ref.source_path, scope, dependencies, graph, operation_failure, {}, target.region)) {
            return false;
        }
        if (structure_headers_consulted) {
            *structure_headers_consulted = graph->consulted_structure_headers();
        }
        if (graph->zones()[0].source.input_sha256 != ref.source_revision) {
            operation_failure =
                diagnostics::Failure{"source_changed", "Geometry preview input changed; refresh the catalog"};
            return false;
        }
        const qcodex::asset_readers::ff25::native::fastfile::zone::Record *read_1;
        if (!graph->zones()[0].session->record(static_cast<std::size_t>(target.ordinal), read_1, operation_failure)) {
            return false;
        }
        const auto &record = *read_1;
        if (record.type_hash != target.type) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.session.native_directory_differs_from_verified_metadata")};
            return false;
        }
        if (!model) {
            request.set_map_root(graph->zones()[0]);
        }
        open_source.update(1);
        memory::Lease geometry_charge;
        auto result = std::make_shared<asset::SourceGeometryPreview>();
        static_cast<asset::SourceReceipt &>(*result) = graph->zones()[0].source;
        describe_geometry_origin(*result, installation, graph->zones()[0]);
        result->asset = ref;
        if (model && !surface_set) {
            result->selected_lod = model_options->lod;
        }
        std::optional<native::WorldTransientSources> transients;
        std::vector<std::shared_ptr<const asset::ISourceLease>> world_companion_leases;
        std::optional<native::Streams> streams;
        std::vector<std::shared_ptr<const io::ReadOnlyFile>> files;
        native::ImageStreams image_streams(installation,
            this->cdn,
            std::visit(
                [](const auto &options) {
            return options.image_options.mip;
        }, requested),
            std::visit(
                [](const auto &options) {
            return options.stream_progress;
        }, requested),
            stop);
        const auto image_extract =
            [&](std::uint64_t key, std::size_t size, native::StreamData &output, diagnostics::Failure &failure) {
            return image_streams.read(key, size, output, failure);
        };
        const auto read_local = [&](std::uint64_t key,
                                 std::size_t size,
                                 native::StreamData &operation_output,
                                 diagnostics::Failure &operation_failure) -> bool {
            if (!streams) {
                qcodex::asset_readers::ff25::native::Streams read_1;
                if (!native::Streams::open(installation, read_1, operation_failure, stop)) {
                    return false;
                }
                streams.emplace(std::move(read_1));
            }
            return streams->read(key, size, operation_output, operation_failure, stop);
        };
        const auto extract = [&](std::uint64_t key,
                                 std::size_t size,
                                 native::StreamData &operation_output,
                                 diagnostics::Failure &operation_failure) -> bool {
            qcodex::asset_readers::ff25::native::StreamData local_value;
            diagnostics::Failure local_failure;
            const bool local = read_local(key, size, local_value, local_failure);
            if (local) {
                operation_output = std::move(local_value);
                return true;
            }
            if (local_failure.code != "missing_stream") {
                operation_failure = local_failure;
                return false;
            }
            qcodex::asset_readers::ff25::native::CdnData found_input_value;
            if (!this->cdn.read(installation.asset_root,
                    *streams,
                    key,
                    size,
                    found_input_value,
                    operation_failure,
                    stop,
                    std::visit([](const auto &options) {
                return options.stream_progress;
            }, requested))) {
                return false;
            }
            auto found = std::move(found_input_value);
            files.insert(files.end(), found.leases.begin(), found.leases.end());
            operation_output = std::move(found.data);
            return true;
        };
        const auto unavailable =
            [&](std::string object, std::string capability, const asset::DataDiagnostic &diagnostic) {
            result->coverage.units.push_back(
                {ref, std::move(object), std::move(capability), {}, {}, {}, {}, {}, diagnostic});
        };
        const auto appearance_coverage = [&](asset::MeshView meshes) {
            if (!result->appearance) {
                return;
            }
            QCODEX_MEASURE_SCOPE(Ff25::RecordAppearanceCoverage);
            const auto &appearance = *result->appearance;
            std::map<std::uint32_t, const asset::ModelMaterialBinding *> slots;
            std::vector<const asset::DataDiagnostic *> vertex_diagnostics(meshes.size());
            for (const auto &binding : appearance.model_slots) {
                // 保持原查找行为，重复槽仍使用第一个已发布绑定。
                if (!slots.try_emplace(binding.slot, &binding).second) {
                    continue;
                }
                for (const auto &vertex : binding.vertex_candidates) {
                    const auto mesh_index = vertex.mesh_index;
                    if (mesh_index < meshes.size() && meshes.slot(mesh_index) == binding.slot && vertex.selected &&
                        vertex.diagnostic && !vertex_diagnostics[mesh_index]) {
                        vertex_diagnostics[mesh_index] = &*vertex.diagnostic;
                    }
                }
            }
            for (std::size_t n = 0; n < meshes.size(); ++n) {
                const auto &mesh = meshes[n];
                std::optional<asset::DataDiagnostic> issue;
                const auto slot = slots.find(meshes.slot(n));
                const auto *binding = slot != slots.end() ? slot->second : nullptr;
                if (!binding) {
                    issue = asset::DataDiagnostic{"required_input_missing",
                        qcodex::localization::message(
                            "message.source-materials.geometry_material_slot_was_not_published")};
                } else if (binding->diagnostic) {
                    issue = binding->diagnostic;
                } else if (!binding->material || *binding->material >= appearance.materials.size()) {
                    issue = asset::DataDiagnostic{"required_input_missing",
                        qcodex::localization::message(
                            "message.source-materials.geometry_material_slot_has_no_material")};
                } else {
                    const auto &material = appearance.materials[*binding->material];
                    if (!material.adaptation ||
                        material.adaptation->selected >= material.adaptation->candidates.size()) {
                        issue = asset::DataDiagnostic{"required_input_missing",
                            qcodex::localization::message(
                                "message.source-materials.material_source_inputs_are_unavailable")};
                    } else {
                        const auto &selected = material.adaptation->candidates[material.adaptation->selected];
                        if (selected.diagnostic) {
                            issue = selected.diagnostic;
                        } else if (selected.source_preparation != asset::MaterialSourcePreparation::ready) {
                            issue = asset::DataDiagnostic{"required_input_missing",
                                qcodex::localization::message(
                                    "message.material-primitive.selected_material_source_preparation_is_incomplete")};
                        }
                    }
                    if (!issue && vertex_diagnostics[n]) {
                        issue = *vertex_diagnostics[n];
                    }
                }
                result->coverage.units.push_back({ref,
                    "material_slot",
                    "material_source",
                    result->selected_lod,
                    mesh.surface_index,
                    meshes.slot(n),
                    {},
                    {},
                    std::move(issue)});
            }
        };
        const auto read_stream =
            [&](std::uint64_t key, std::size_t size, ff::Bytes &output, diagnostics::Failure &failure) {
            native::StreamData data;
            if (!extract(key, size, data, failure)) {
                return false;
            }
            output = std::move(data.bytes);
            return true;
        };
        if (record.diagnostic) {
            unavailable("root", "geometry", *record.diagnostic);
        } else {
            if (!record.header || !record.name_key || ref.native_key != std::format("0x{:016x}", *record.name_key)) {
                operation_failure =
                    diagnostics::Failure{"source_changed", "Geometry preview occurrence identity changed"};
                return false;
            }
            if (surface_set) {
                if (!native::read_surface_set_preview(
                        *graph, *record.header, read_stream, *result, operation_failure, stop)) {
                    return false;
                }
            } else if (model) {
                native::ReadStage model_geometry(progress, asset::GeometryReadPhase::model_geometry);
                std::optional<native::ModelUnits> decoded;
                if (diagnostics::Failure attempt_5_failure; ![&]() -> bool {
                    qcodex::asset_readers::ff25::native::ModelUnits read_1;
                    if (!native::read_model_units(*graph,
                            *record.header,
                            model_options->lod,
                            read_stream,
                            read_1,
                            attempt_5_failure,
                            stop,
                            ref)) {
                        return false;
                    }
                    decoded = std::move(read_1);
                    return true;
                }()) {
                    const auto &e = attempt_5_failure;
                    if (!asset::isolatable_content_error(e.code)) {
                        operation_failure = diagnostics::Failure(e);
                        return false;
                    }
                    unavailable("root", "geometry", {e.code, e.message});
                }
                if (decoded) {
                    auto &data = decoded->data;
                    if (references && !model_options->native_fields) {
                        diagnostics::Failure collision_failure;
                        if (!model_physics(*graph,
                                *record.header,
                                data.skeleton ? &*data.skeleton : nullptr,
                                *references,
                                *result,
                                result->physics,
                                collision_failure,
                                stop)) {
                            if (collision_failure.kind == diagnostics::FailureKind::cancelled ||
                                collision_failure.code == "source_changed") {
                                operation_failure = std::move(collision_failure);
                                return false;
                            }
                            result->physics_diagnostic = {collision_failure.code, collision_failure.message};
                        }
                    }
                    result->coverage = std::move(decoded->coverage);
                    result->selected_lod = data.selected_lod;
                    if (model_options->materials || model_options->shaders || model_options->images ||
                        model_options->inspect_materials) {
                        if (diagnostics::Failure attempt_4_failure; ![&]() -> bool {
                            // 正常 preview-compose/read 的可用单位入口也必须冻结同一新实例合同。
                            // 原始 native_fields 不创建预览上下文；缺失来源不会因此取得资格。
                            native::ShaderReader shaders(installation, this->cdn, streams, stop);
                            native::MaterialReader reader(*graph,
                                stop,
                                programs,
                                (model_options->shaders || model_options->images) ? &shaders : nullptr);
                            if (!model_options->native_fields &&
                                !reader.reference_material_request(
                                    model_options->reference_material_request, attempt_4_failure)) {
                                return false;
                            }
                            if (!reader.model(*record.header, data, attempt_4_failure)) {
                                return false;
                            }

                            if (model_options->images) {
                                qcodex::asset_readers::ff25::native::MaterialError validation_failure;
                                if (!reader.acquire_images(image_extract,
                                        validation_failure,
                                        model_options->image_options,
                                        model_options->all_images,
                                        progress)) {
                                    attempt_4_failure =
                                        qcodex::asset_readers::ff25::native::material_failure(validation_failure);
                                    return false;
                                }
                            }
                            if (model_options->images) {
                                qcodex::asset_readers::ff25::native::MaterialError validation_failure;
                                if (!reader.prepare_vertices(data.meshes, validation_failure)) {
                                    attempt_4_failure =
                                        qcodex::asset_readers::ff25::native::material_failure(validation_failure);
                                    return false;
                                }
                            }
                            if (!model_options->native_fields && model_options->inspect_materials &&
                                result->coverage.complete() &&
                                !bind_material_images(reader, *graph, references, *result, attempt_4_failure)) {
                                return false;
                            }
                            qcodex::asset::AppearanceData read_1;
                            qcodex::asset_readers::ff25::native::MaterialError read_1_failure;
                            if (!reader.take(read_1, read_1_failure, model_options->inspect_materials)) {
                                attempt_4_failure =
                                    qcodex::asset_readers::ff25::native::material_failure(read_1_failure);
                                return false;
                            }
                            result->appearance = std::move(read_1);
                            const auto &cache = shaders.cache_leases();
                            files.insert(files.end(), cache.begin(), cache.end());
                            return true;
                        }()) {
                            const auto &e = attempt_4_failure;
                            if (!asset::isolatable_content_error(e.code)) {
                                operation_failure = diagnostics::Failure(e);
                                return false;
                            }
                            result->appearance.reset();
                            unavailable("appearance", "native_material", {e.code, e.message});
                        }
                    }
                    appearance_coverage(data.meshes);
                    bool complete = result->coverage.complete();
                    if (complete) {
                        if (diagnostics::Failure attempt_3_failure; ![&]() -> bool {
                            return data.validate(attempt_3_failure);
                        }()) {
                            const auto &e = attempt_3_failure;
                            if (!asset::isolatable_content_error(e.code)) {
                                operation_failure = diagnostics::Failure(e);
                                return false;
                            }
                            complete = false;
                            unavailable("root", "geometry", {e.code, e.message});
                        }
                    }
                    if (complete) {
                        graph->append_equivalent_dependencies(result->dependencies);
                        auto full = std::make_shared<asset::SourceModel>();
                        static_cast<asset::SourceReceipt &>(*full) = static_cast<const asset::SourceReceipt &>(*result);
                        full->asset = ref;
                        describe_geometry_origin(*full, installation, graph->zones()[0]);
                        full->model = std::move(data);
                        full->physics = result->physics;
                        full->physics_diagnostic = result->physics_diagnostic;
                        full->appearance = std::move(result->appearance);
                        for (std::size_t z = 1; z < graph->zones().size(); ++z) {
                            const auto &parts = graph->zones()[z].source.components;
                            full->components.insert(full->components.end(), parts.begin(), parts.end());
                        }
                        if (streams) {
                            const auto local = streams->leases();
                            files.insert(files.end(), local.begin(), local.end());
                        }
                        for (const auto &file : files) {
                            full->components.push_back({file->path(),
                                file->opened_observation().size,
                                file->opened_observation().revision_key()});
                        }
                        full->lease = ff::source_lease(std::move(files),
                            streams ? streams->bind_lease(graph->source_lease()) : graph->source_lease());
                        if (!image_streams.bind(*full, operation_failure)) {
                            return false;
                        }
                        if (!native::name_labels(*full, dictionary, operation_failure, stop)) {
                            return false;
                        }

                        if (!full->lease->verify(operation_failure)) {
                            return false;
                        }

                        if ((stop).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        operation_output = std::shared_ptr<const asset::SourceModel>(std::move(full));
                        return true;
                    }
                    result->label_baseline.push_back({{asset::LabelKind::root}, {}, data.name});
                    result->scene.source_units_per_meter = data.source_units_per_meter;
                    result->scene.source_up_axis = data.source_up_axis;
                    result->scene.logical_key = data.logical_key;
                    result->scene.material_keys = std::move(data.material_keys);
                    result->scene.meshes = std::move(data.meshes);
                    result->skeleton = std::move(data.skeleton);
                    result->scene.partitions.push_back({"reference_pose", {}});
                    constexpr asset::SceneTransform identity = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
                    for (std::size_t n = 0; n < result->scene.meshes.size(); ++n) {
                        result->scene.instances.push_back({static_cast<std::uint32_t>(n), 0, identity});
                    }
                }
            } else {
                const auto &options = std::get<asset::SceneReadOptions>(requested);
                native::ShaderReader shaders(installation, this->cdn, streams, stop);
                // 伴随资产沿用地图的目录与按键选择规则，解析图由独立请求持有。
                ff::PackageRequest companion_request(
                    packages, installation, references, stop, {}, ff::PackageRequest::DependencySelection::map_catalog);
                native::WorldTerrainInputs terrain_inputs{};
                auto &[terrain_input, height_input, cutout] = terrain_inputs;
                auto &[terrain_graph, terrain_body] = terrain_input;
                auto &[height_graph, height_body] = height_input;
                asset::AssetRef terrain_source, height_source, cutout_source;
                diagnostics::Failure terrain_failure, height_failure, cutout_failure;
                std::optional<asset::AssetRef> distribution_image;
                const native::FeatureRecord *terrain_profile = nullptr;
                if (!composite && references && !options.map_overview) {
                    const auto open_input = [&](std::uint32_t type,
                                                native::WorldZoneSource &input,
                                                asset::AssetRef &source,
                                                diagnostics::Failure &failure) {
                        if (!open_world_companion(companion_request,
                                *references,
                                ref,
                                *record.name_key,
                                type,
                                input.graph,
                                input.root,
                                source,
                                failure)) {
                            input = {};
                        }
                    };
                    open_input(0x77f1b323, terrain_input, terrain_source, terrain_failure);
                    if (terrain_graph) {
                        open_input(0xfbec5dca, height_input, height_source, height_failure);
                    }
                    if (height_graph) {
                        terrain_profile = native::terrain_layout(*terrain_graph, terrain_body, cutout_failure);
                    }
                    if (terrain_profile) {
                        const auto &constants = terrain_profile->child("chunks")->element->constants;
                        if (const auto kind = constants.find("cutout_asset"); kind != constants.end()) {
                            open_input(static_cast<std::uint32_t>(kind->second), cutout, cutout_source, cutout_failure);
                        }
                    }
                }
                if (!composite) {
                    transients.emplace(packages, installation, graph, *record.name_key, stop);
                }
                // 记录几何读取之前的来源。环境和烘焙光照使用世界根及各自的分区，不借用材质读取器。
                const auto finish_geometry =
                    !composite && options.select_model_lods ? graph->model_read_checkpoint() : nullptr;
                {
                    native::MaterialReader reader(*graph, stop, programs);
                    reader.request_reference_world_surface();
                    if (diagnostics::Failure attempt_2_failure; ![&]() -> bool {
                        asset::SceneGeometry read_1;
                        if (!native::read_world(*graph,
                                *record.header,
                                [&](std::uint64_t key,
                                    std::size_t size,
                                    ff::Bytes &operation_output,
                                    diagnostics::Failure &operation_failure) -> bool {
                            qcodex::asset_readers::ff25::native::StreamData data;
                            if (!extract(key, size, data, operation_failure)) {
                                return false;
                            }
                            operation_output = std::move(data.bytes);
                            return true;
                        },
                                reader,
                                read_1,
                                attempt_2_failure,
                                stop,
                                &result->coverage,
                                &ref,
                                [&](std::uint32_t zone,
                                    std::optional<qcodex::asset_readers::ff25::native::WorldZoneSource>
                                        &operation_output,
                                    diagnostics::Failure &operation_failure) -> bool {
                            return transients->read(zone, operation_output, operation_failure);
                        },
                                progress,
                                options.coarse_static_lods,
                                terrain_inputs,
                                options.select_model_lods,
                                options.map_overview,
                                &geometry_charge,
                                result.get(),
                                options.map_base)) {
                            return false;
                        }
                        if (transients) {
                            result->map_reads.surface_partitions = transients->opened();
                            if (const auto state = std::dynamic_pointer_cast<native::WorldSurfaceState>(result->map_state)) {
                                state->inputs.lease = graph->freeze_inputs();
                                graph->append_equivalent_dependencies(state->inputs.dependencies);
                                transients->bind(state->inputs);
                            }
                        }
                        result->scene = std::move(read_1);
                        return true;
                    }()) {
                        const auto &e = attempt_2_failure;
                        if (!asset::isolatable_content_error(e.code)) {
                            operation_failure = diagnostics::Failure(e);
                            return false;
                        }
                        for (auto &unit : result->coverage.units) {
                            if (unit.mesh) {
                                unit.mesh.reset();
                                unit.diagnostic = asset::DataDiagnostic{"missing_dependency", e.message};
                            }
                        }
                        unavailable("root", "geometry", {e.code, e.message});
                    }
                    if (!composite && references && !result->scene.meshes.empty()) {
                        diagnostics::Failure color_failure;
                        if (terrain_graph && options.images &&
                            !prepare_world_colors(*terrain_graph,
                                terrain_body,
                                *references,
                                image_extract,
                                reader,
                                distribution_image,
                                color_failure,
                                stop)) {
                            if (!asset::isolatable_content_error(color_failure.code) &&
                                !color_failure.code.starts_with("dependency_index_") &&
                                color_failure.code != "unsupported_image_format" &&
                                color_failure.code != "invalid_stream") {
                                operation_failure = std::move(color_failure);
                                return false;
                            }
                            result->scene.diagnostics.push_back({color_failure.code,
                                localization::Text("FF25 World instance color: ") + color_failure.message});
                        }
                    }
                    if (!result->scene.meshes.empty()) {
                        if (diagnostics::Failure attempt_1_failure; ![&]() -> bool {
                            if (options.images) {
                                qcodex::asset_readers::ff25::native::MaterialError validation_failure;
                            if (!reader.acquire_images(image_extract,
                                    validation_failure,
                                    options.image_options,
                                    options.all_images,
                                    progress,
                                    options.base_material_texture_edge)) {
                                    attempt_1_failure =
                                        qcodex::asset_readers::ff25::native::material_failure(validation_failure);
                                    return false;
                                }
                            }
                            if (progress) {
                                progress({asset::GeometryReadPhase::vertex_inputs});
                            }
                            if (options.images) {
                                qcodex::asset_readers::ff25::native::MaterialError validation_failure;
                                if (!reader.prepare_vertices(result->scene.meshes, validation_failure)) {
                                    attempt_1_failure =
                                        qcodex::asset_readers::ff25::native::material_failure(validation_failure);
                                    return false;
                                }
                            }
                            qcodex::asset::AppearanceData read_1;
                            qcodex::asset_readers::ff25::native::MaterialError read_1_failure;
                            if (!reader.take(read_1, read_1_failure, options.inspect_materials)) {
                                attempt_1_failure =
                                    qcodex::asset_readers::ff25::native::material_failure(read_1_failure);
                                return false;
                            }
                            result->appearance = std::move(read_1);
                            return true;
                        }()) {
                            const auto &e = attempt_1_failure;
                            if (!asset::isolatable_content_error(e.code)) {
                                operation_failure = diagnostics::Failure(e);
                                return false;
                            }
                            result->appearance.reset();
                            unavailable("appearance", "native_material", {e.code, e.message});
                        }
                    }
                }
                if (finish_geometry) {
                    QCODEX_MEASURE_SCOPE(Ff25::FinishWorldGeometry);
                    graph->measure_owners();
                    finish_geometry(*result);
                }
                const bool prepare_environment = !composite && references && !result->scene.meshes.empty();
                if (prepare_environment) {
                    QCODEX_MEASURE_SCOPE(Ff25::PrepareMapEnvironment);
                    if (progress) {
                        progress({asset::GeometryReadPhase::map_environment});
                    }
                    const auto retain = [&](const asset::AssetRef &dependency) {
                        if (std::ranges::find(result->dependencies, dependency) == result->dependencies.end()) {
                            result->dependencies.push_back(dependency);
                        }
                    };
                    const auto retain_companion = [&](const ff::PackageGraph &companion,
                                                      const asset::AssetRef &source) {
                        retain(source);
                        for (const auto &dependency : companion.equivalent_dependencies()) {
                            retain(dependency);
                        }
                        for (const auto &zone : companion.zones()) {
                            for (const auto &part : zone.source.components) {
                                const auto existing =
                                    std::ranges::find(result->components, part.path, &asset::SourceComponent::path);
                                if (existing == result->components.end()) {
                                    result->components.push_back(part);
                                } else if (existing->revision != part.revision || existing->size != part.size) {
                                    operation_failure = {
                                        "source_changed", "FF25 World companion component revision differs"};
                                    return false;
                                }
                            }
                        }
                        auto lease = companion.source_lease();
                        if (std::ranges::find(world_companion_leases, lease) == world_companion_leases.end()) {
                            world_companion_leases.push_back(std::move(lease));
                        }
                        return true;
                    };
                    std::shared_ptr<const ff::PackageGraph> sky_graph;
                    ff::zone::View collision{};
                    asset::AssetRef collision_source;
                    diagnostics::Failure sky_failure;
                    bool retained_collision = false;
                    const bool opened = open_world_companion(companion_request,
                        *references,
                        ref,
                        *record.name_key,
                        0x523e0214,
                        sky_graph,
                        collision,
                        collision_source,
                        sky_failure);
                    if (opened && sky_graph) {
                        diagnostics::Failure state_failure;
                        if (!read_world_environment_overrides(*graph,
                                *record.header,
                                *sky_graph,
                                collision,
                                result->scene.environment_overrides,
                                state_failure)) {
                            if (!asset::isolatable_content_error(state_failure.code) &&
                                !state_failure.code.starts_with("dependency_index_")) {
                                operation_failure = std::move(state_failure);
                                return false;
                            }
                            result->scene.diagnostics.push_back({state_failure.code,
                                localization::Text("FF25 alternate map environment: ") + state_failure.message});
                        }
                        native::MaterialReader sky_materials(*sky_graph, stop, programs);
                        std::optional<WorldSkyBlendVision> sky_blend_vision;
                        if (read_world_sky(companion_request,
                                *sky_graph,
                                collision,
                                ref,
                                sky_materials,
                                *references,
                                options.image_options,
                                image_extract,
                                *result,
                                sky_blend_vision,
                                sky_failure,
                                stop) &&
                            (result->scene.sky || !result->scene.sky_regions.empty() ||
                                result->scene.environment_overrides)) {
                            if (!retain_companion(*sky_graph, collision_source)) {
                                return false;
                            }
                            retained_collision = true;
                            if (sky_blend_vision) {
                                for (const auto &[source, vision_graph] : sky_blend_vision->sources) {
                                    if (std::ranges::find(result->dependencies, source) != result->dependencies.end() &&
                                        !retain_companion(*vision_graph, source)) {
                                        return false;
                                    }
                                }
                            }
                        }
                    }
                    if (!sky_failure.code.empty()) {
                        sky_failure.message =
                            localization::Text(opened ? "FF25 sky inputs: " : "FF25 sky collision source: ") +
                            sky_failure.message;
                        if (!asset::isolatable_content_error(sky_failure.code) &&
                            sky_failure.code != "ambiguous_dependency" &&
                            !sky_failure.code.starts_with("dependency_index_")) {
                            operation_failure = std::move(sky_failure);
                            return false;
                        }
                        result->scene.sky_issue = asset::DataDiagnostic{sky_failure.code, sky_failure.message};
                    }

                    diagnostics::Failure water_failure;
                    WorldWaterImageSources water_sources;
                    if (!read_world_water(companion_request,
                            *graph,
                            *record.header,
                            ref,
                            *references,
                            image_extract,
                            sky_graph.get(),
                            collision,
                            *result,
                            water_sources,
                            water_failure,
                            stop)) {
                        if (!asset::isolatable_content_error(water_failure.code) &&
                            water_failure.code != "ambiguous_dependency" &&
                            water_failure.code != "unsupported_image_format") {
                            operation_failure = std::move(water_failure);
                            return false;
                        }
                        result->scene.diagnostics.push_back({water_failure.code,
                            localization::Text("FF25 map water coverage: ") + water_failure.message});
                    }
                    if (result->scene.water && result->scene.water->optics &&
                        !retain_companion(*sky_graph, result->scene.water->optics->source)) {
                        return false;
                    }
                    for (const auto &image : water_sources.code_images) {
                        if (image.graph && !retain_companion(*image.graph, image.source)) {
                            return false;
                        }
                    }
                    if (result->scene.water && result->scene.water->optics) {
                        const auto &optics = *result->scene.water->optics;
                        for (const auto &[key, image] : water_sources.profile_images) {
                            const auto retained = [&](const std::vector<asset::SceneWaterImage> &images) {
                                return std::ranges::find(images, image.source, &asset::SceneWaterImage::source) !=
                                    images.end();
                            };
                            if ((retained(optics.moving_normals) || retained(optics.projected_foam_masks)) &&
                                !retain_companion(*image.graph, image.source)) {
                                return false;
                            }
                        }
                    }
                    water_sources.code_images = {};
                    water_sources.profile_images.clear();
                    std::optional<WorldGlobalWind> wind;
                    diagnostics::Failure wind_failure;
                    if (!read_world_global_wind(companion_request,
                            *graph,
                            *record.header,
                            sky_graph.get(),
                            collision,
                            ref,
                            *references,
                            image_extract,
                            wind,
                            wind_failure,
                            stop)) {
                        if (!asset::isolatable_content_error(wind_failure.code) &&
                            wind_failure.code != "unsupported_image_format" &&
                            !wind_failure.code.starts_with("dependency_index_")) {
                            operation_failure = std::move(wind_failure);
                            return false;
                        }
                        result->scene.diagnostics.push_back(
                            {wind_failure.code, localization::Text("FF25 map global wind: ") + wind_failure.message});
                    }
                    if (wind) {
                        if (!retain_companion(*sky_graph, collision_source) ||
                            !retain_companion(*wind->flow_graph, wind->value.flow.source) ||
                            !retain_companion(*wind->ripple_graph, wind->value.ripple.source)) {
                            return false;
                        }
                        for (const auto *source : {&wind->value.configuration, &wind->value.entities}) {
                            if (std::ranges::find(result->dependencies, *source) == result->dependencies.end()) {
                                result->dependencies.push_back(*source);
                            }
                        }
                        result->scene.global_wind = std::move(wind->value);
                        wind.reset();
                    }
                    std::shared_ptr<const ff::PackageGraph> light_graph;
                    ff::zone::View common_map;
                    asset::AssetRef light_source;
                    diagnostics::Failure light_failure;
                    native::ComMapLightTables light_tables;
                    if (open_world_companion(companion_request,
                            *references,
                            ref,
                            *record.name_key,
                            0xcf845943,
                            light_graph,
                            common_map,
                            light_source,
                            light_failure) &&
                        (!light_graph ||
                            native::read_com_map_light_tables(*light_graph, common_map, light_tables, light_failure))) {
                        if (sky_graph) {
                            read_world_directional_lighting(*graph,
                                *record.header,
                                *sky_graph,
                                collision,
                                collision_source,
                                light_tables,
                                light_source,
                                result->scene,
                                light_failure,
                                stop);
                            if (result->scene.directional_lighting && !retained_collision &&
                                !retain_companion(*sky_graph, collision_source)) {
                                return false;
                            }
                        }
                        if (light_graph) {
                            read_world_local_lighting(light_tables, light_source, result->scene);
                            const auto &selection = result->scene.directional_lighting;
                            if ((result->scene.local_lighting ||
                                    (selection &&
                                        std::ranges::any_of(selection->rows,
                                            [](const auto &row) {
                                return row.light.has_value();
                            }))) &&
                                !retain_companion(*light_graph, light_source)) {
                                return false;
                            }
                        }
                    }
                    if (!light_failure.code.empty()) {
                        if (!asset::isolatable_content_error(light_failure.code) &&
                            !light_failure.code.starts_with("dependency_index_")) {
                            operation_failure = std::move(light_failure);
                            return false;
                        }
                        result->scene.diagnostics.push_back({light_failure.code,
                            localization::Text("FF25 authored map lighting: ") + light_failure.message});
                    }
                    if (!options.map_overview) {
                        std::shared_ptr<const ff::PackageGraph> virtual_texture_graph;
                        ff::zone::View body;
                        asset::AssetRef source;
                        diagnostics::Failure texture_failure;
                        asset::SceneVirtualTextureSource textures;
                        const auto &options = std::get<asset::SceneReadOptions>(requested);
                        const native::StreamReader read_pages = options.images ? native::StreamReader(read_local)
                                                                             : native::StreamReader{};
                        if (open_world_companion(companion_request,
                                *references,
                                ref,
                                *record.name_key,
                                0x188b37fe,
                                virtual_texture_graph,
                                body,
                                source,
                                texture_failure) &&
                            virtual_texture_graph &&
                            native::read_world_virtual_texture_source(*virtual_texture_graph,
                                body,
                                source,
                                read_pages,
                                options.all_images || terrain_graph,
                                textures,
                                texture_failure,
                                stop)) {
                            if (!retain_companion(*virtual_texture_graph, source)) {
                                return false;
                            }
                            result->scene.virtual_texture = std::move(textures);
                        }
                        if (!texture_failure.code.empty()) {
                            if (!asset::isolatable_content_error(texture_failure.code) &&
                                !texture_failure.code.starts_with("dependency_index_")) {
                                operation_failure = std::move(texture_failure);
                                return false;
                            }
                            result->scene.diagnostics.push_back({texture_failure.code,
                                localization::Text("FF25 World virtual texture source: ") + texture_failure.message});
                        }
                    }
                    if (!options.map_overview) {
                        if ((terrain_graph && !retain_companion(*terrain_graph, terrain_source)) ||
                            (height_graph && !retain_companion(*height_graph, height_source)) ||
                            (cutout.graph && !retain_companion(*cutout.graph, cutout_source))) {
                            return false;
                        }
                        if (distribution_image) {
                            retain(*distribution_image);
                        }
                        asset::SceneTerrainTextureBindings terrain;
                        if (terrain_graph &&
                            prepare_world_terrain_texture_bindings(*terrain_graph,
                                terrain_body,
                                terrain_source,
                                *references,
                                options,
                                image_extract,
                                terrain,
                                terrain_failure,
                                stop)) {
                            for (const auto &image : terrain.images) {
                                if (image) {
                                    retain(*image);
                                }
                            }
                            diagnostics::Failure topology_failure;
                            if (terrain.enabled &&
                                !native::read_world_terrain_high_lod(
                                    *terrain_graph, terrain_body, terrain.high_lod_topology, topology_failure, stop)) {
                                if (!asset::isolatable_content_error(topology_failure.code)) {
                                    operation_failure = std::move(topology_failure);
                                    return false;
                                }
                                result->scene.diagnostics.push_back({topology_failure.code,
                                    localization::Text("FF25 World terrain high LOD: ") + topology_failure.message});
                            }
                            if (terrain.enabled) {
                                asset::SceneTerrainHeightSource height;
                                if (height_graph &&
                                    native::read_world_height_source(*height_graph,
                                        height_body,
                                        height_source,
                                        read_local,
                                        height,
                                        height_failure,
                                        stop)) {
                                    terrain.height_source = std::move(height);
                                }
                                if (!height_failure.code.empty()) {
                                    if (!asset::isolatable_content_error(height_failure.code) &&
                                        !height_failure.code.starts_with("dependency_index_")) {
                                        operation_failure = std::move(height_failure);
                                        return false;
                                    }
                                    result->scene.diagnostics.push_back({height_failure.code,
                                        localization::Text("FF25 World terrain height source: ") + height_failure.message});
                                }
                            }
                            diagnostics::Failure surface_failure;
                            const auto freeze_surface = [&]() {
                                if (!terrain_profile || !cutout_failure.code.empty()) {
                                    surface_failure = cutout_failure;
                                    return false;
                                }
                                return native::freeze_world_terrain(*terrain_graph,
                                    terrain_body,
                                    *terrain_profile,
                                    cutout.graph.get(),
                                    cutout.root,
                                    terrain,
                                    surface_failure,
                                    stop);
                            };
                            if (terrain.high_lod_topology && terrain.height_source && !freeze_surface()) {
                                if (!operation_failure.code.empty()) {
                                    return false;
                                }
                                if (!asset::isolatable_content_error(surface_failure.code)) {
                                    operation_failure = std::move(surface_failure);
                                    return false;
                                }
                                result->scene.diagnostics.push_back({surface_failure.code,
                                    localization::Text("FF25 World terrain geometry: ") + surface_failure.message});
                            }
                            if (terrain.coverage) {
                                result->scene.diagnostics.push_back({"semantic_unknown",
                                    "FF terrain special coverage and dynamic weather are unresolved"});
                            }
                            result->scene.terrain_texture_bindings = std::move(terrain);
                        }
                        if (!terrain_failure.code.empty()) {
                            if (!asset::isolatable_content_error(terrain_failure.code) &&
                                !terrain_failure.code.starts_with("dependency_index_")) {
                                operation_failure = std::move(terrain_failure);
                                return false;
                            }
                            result->scene.diagnostics.push_back({terrain_failure.code,
                                localization::Text("FF25 World terrain texture bindings: ") + terrain_failure.message});
                        }
                    }
                    diagnostics::Failure weather_failure;
                    if (!read_world_surface_weather(
                            *graph, *record.header, *references, image_extract, *result, weather_failure, stop)) {
                        if (!asset::isolatable_content_error(weather_failure.code) &&
                            !weather_failure.code.starts_with("dependency_index_")) {
                            operation_failure = std::move(weather_failure);
                            return false;
                        }
                        result->scene.diagnostics.push_back(
                            {weather_failure.code, localization::Text("FF25 map weather: ") + weather_failure.message});
                    }
                    if (sky_graph && result->scene.weather && result->scene.weather->dynamic_depth) {
                        diagnostics::Failure depth_failure;
                        if (!read_world_dynamic_weather_depth(
                                *sky_graph, collision, *references, read_local, *result, depth_failure, stop)) {
                            if (!asset::isolatable_content_error(depth_failure.code) &&
                                !depth_failure.code.starts_with("dependency_index_")) {
                                operation_failure = std::move(depth_failure);
                                return false;
                            }
                            result->scene.diagnostics.push_back({depth_failure.code,
                                localization::Text("FF25 weather depth grid: ") + depth_failure.message});
                        } else if (!retained_collision && !retain_companion(*sky_graph, collision_source)) {
                            return false;
                        }
                    }
                    sky_graph.reset();
                    light_graph.reset();
                    std::optional<WorldAtmosphericFog> fog;
                    std::vector<WorldAtmosphericFog> fog_states;
                    diagnostics::Failure fog_failure;
                    if (!read_world_atmospheric_fog(companion_request,
                            *references,
                            ref,
                            *record.name_key,
                            image_extract,
                            fog,
                            fog_states,
                            result->scene.diagnostics,
                            fog_failure,
                            stop)) {
                        if (!asset::isolatable_content_error(fog_failure.code) &&
                            !fog_failure.code.starts_with("dependency_index_")) {
                            operation_failure = std::move(fog_failure);
                            return false;
                        }
                        result->scene.diagnostics.push_back({fog_failure.code,
                            localization::Text("FF25 atmospheric fog inputs: ") + fog_failure.message});
                    }
                    std::shared_ptr<const ff::PackageGraph> grade_graph;
                    std::optional<asset::SceneColorGrade> grade;
                    diagnostics::Failure grade_failure;
                    if (!read_world_color_grade(companion_request,
                            *graph,
                            *references,
                            ref,
                            *record.name_key,
                            fog,
                            image_extract,
                            grade_graph,
                            grade,
                            grade_failure,
                            stop)) {
                        if (!asset::isolatable_content_error(grade_failure.code) &&
                            !grade_failure.code.starts_with("dependency_index_") &&
                            grade_failure.code != "ambiguous_dependency") {
                            operation_failure = std::move(grade_failure);
                            return false;
                        }
                        result->scene.diagnostics.push_back(
                            {grade_failure.code, localization::Text("FF25 map color grade: ") + grade_failure.message});
                    }
                    const auto retain_fog = [&](const WorldAtmosphericFog &state) {
                        if (!retain_companion(*state.vision, state.value.configuration) ||
                            !retain_companion(*state.spline, state.value.source) ||
                            (state.fallback_image && !retain_companion(*state.fallback_image, state.value.image_ref))) {
                            return false;
                        }
                        retain(state.value.image_ref);
                        return true;
                    };
                    if (fog) {
                        if (!retain_fog(*fog)) {
                            return false;
                        }
                        result->scene.atmospheric_fog = std::move(fog->value);
                    }
                    for (auto &state : fog_states) {
                        if (!retain_fog(state)) {
                            return false;
                        }
                        result->scene.atmospheric_fog_states.push_back(std::move(state.value));
                    }
                    if (grade) {
                        if ((!fog || grade_graph != fog->vision) &&
                            !retain_companion(*grade_graph, grade->configuration)) {
                            return false;
                        }
                        retain(grade->source);
                        retain(grade->image_ref);
                        result->scene.color_grade = std::move(*grade);
                    }

                    diagnostics::Failure cloud_failure;
                    std::shared_ptr<const ff::PackageGraph> cloud_phase_graph;
                    asset::AssetRef cloud_phase_source;
                    if (!read_world_cloud_shape(*graph,
                            *record.header,
                            companion_request,
                            *references,
                            ref,
                            image_extract,
                            *result,
                            cloud_phase_graph,
                            cloud_phase_source,
                            cloud_failure,
                            stop)) {
                        if (!asset::isolatable_content_error(cloud_failure.code) &&
                            cloud_failure.code != "unsupported_image_format") {
                            operation_failure = std::move(cloud_failure);
                            return false;
                        }
                        result->scene.diagnostics.push_back(
                            {cloud_failure.code, localization::Text("FF25 map cloud shape: ") + cloud_failure.message});
                    } else if (!cloud_phase_source.asset_id.empty() &&
                        !retain_companion(*cloud_phase_graph, cloud_phase_source)) {
                        return false;
                    }
                    std::shared_ptr<const ff::PackageGraph> ordinary_vision;
                    asset::AssetRef ordinary_vision_ref;
                    std::string_view ordinary_vision_text;
                    diagnostics::Failure vision_failure;
                    if (!read_world_ordinary_vision(companion_request,
                            *references,
                            ref,
                            *record.name_key,
                            ordinary_vision,
                            ordinary_vision_ref,
                            ordinary_vision_text,
                            vision_failure)) {
                        if (!asset::isolatable_content_error(vision_failure.code) &&
                            !vision_failure.code.starts_with("dependency_index_") &&
                            vision_failure.code != "ambiguous_dependency") {
                            operation_failure = std::move(vision_failure);
                            return false;
                        }
                        result->scene.diagnostics.push_back({vision_failure.code,
                            localization::Text("FF25 ordinary map Vision: ") + vision_failure.message});
                    } else if (ordinary_vision) {
                        if (!retain_companion(*ordinary_vision, ordinary_vision_ref)) {
                            return false;
                        }
                        asset::SceneVeil veil;
                        veil.configuration = ordinary_vision_ref;
                        diagnostics::Failure veil_failure;
                        if (iw_fastfile::read_vision_veil(ordinary_vision_text, veil, veil_failure, stop)) {
                            veil.clamp_hdr_input = true;
                            result->scene.veil = std::move(veil);
                        } else {
                            if (!asset::isolatable_content_error(veil_failure.code)) {
                                operation_failure = std::move(veil_failure);
                                return false;
                            }
                            result->scene.diagnostics.push_back(
                                {veil_failure.code, localization::Text("FF25 map veil: ") + veil_failure.message});
                        }
                        asset::SceneLocalExposure local_exposure;
                        local_exposure.configuration = ordinary_vision_ref;
                        // MP 与 SP 的原 Tonemap 均先加权对数增益，再生成线性乘数。
                        local_exposure.blend = asset::SceneLocalExposureBlend::logarithmic_gain;
                        diagnostics::Failure exposure_failure;
                        if (iw_fastfile::read_vision_local_exposure(
                                ordinary_vision_text, local_exposure, exposure_failure, stop)) {
                            result->scene.local_exposure = std::move(local_exposure);
                        } else {
                            if (!asset::isolatable_content_error(exposure_failure.code)) {
                                operation_failure = std::move(exposure_failure);
                                return false;
                            }
                            result->scene.diagnostics.push_back({exposure_failure.code,
                                localization::Text("FF25 map local exposure: ") + exposure_failure.message});
                        }
                        if (result->scene.cloud_shape || result->scene.weather_clouds) {
                            std::optional<float> authored;
                            diagnostics::Failure gain_failure;
                            if (iw_fastfile::read_vision_cloud_probe_gain(
                                    ordinary_vision_text, authored, gain_failure, stop)) {
                                auto &gain = result->scene.cloud_probe_gain.emplace();
                                gain.configuration = ordinary_vision_ref;
                                gain.gain = authored.value_or(1.f);
                                gain.authored = authored.has_value();
                            } else {
                                if (!asset::isolatable_content_error(gain_failure.code)) {
                                    operation_failure = std::move(gain_failure);
                                    return false;
                                }
                                result->scene.diagnostics.push_back({gain_failure.code,
                                    localization::Text("FF25 cloud probe Vision input: ") + gain_failure.message});
                            }
                        }
                    }
                    diagnostics::Failure fallback_failure;
                    if (!read_world_fallback_probes(*graph,
                            *record.header,
                            ref,
                            extract,
                            result->scene.fallback_probes,
                            result->scene.diagnostics,
                            fallback_failure,
                            stop)) {
                        if (!asset::isolatable_content_error(fallback_failure.code)) {
                            operation_failure = std::move(fallback_failure);
                            return false;
                        }
                        result->scene.diagnostics.push_back({fallback_failure.code,
                            localization::Text("FF25 World fallback probe: ") + fallback_failure.message});
                    }
                    diagnostics::Failure sky_svd_failure;
                    if (!read_world_sky_svd(*graph,
                            *record.header,
                            ref,
                            *references,
                            extract,
                            result->scene.sky_svd,
                            sky_svd_failure,
                            stop)) {
                        if (!asset::isolatable_content_error(sky_svd_failure.code) &&
                            sky_svd_failure.code != "unsupported_image_format" &&
                            !sky_svd_failure.code.starts_with("dependency_index_")) {
                            operation_failure = std::move(sky_svd_failure);
                            return false;
                        }
                        result->scene.diagnostics.push_back({sky_svd_failure.code,
                            localization::Text("FF25 World sky SVD: ") + sky_svd_failure.message});
                    } else if (result->scene.sky_svd) {
                        auto &svd = *result->scene.sky_svd;
                        const auto &probes = result->scene.fallback_probes;
                        if (svd.boundary_projection && (!probes ||
                                (!probes->variants.empty() &&
                                    (!probes->root_view_regions || probes->root_view_regions->rows.empty())))) {
                            result->scene.diagnostics.push_back({"missing_dependency",
                                "FF25 sky SVD boundary reprojection requires the original fallback probe and view regions"});
                        }
                        if (ordinary_vision) {
                            // MP 0fe3e708 / SP 0fd30908 将此 Vision 字段写入 +0x614。
                            std::optional<float> distance;
                            diagnostics::Failure radius_failure;
                            if (iw_fastfile::read_vision_scalar(ordinary_vision_text,
                                    0x0217aa91d933e8e0ull,
                                    0.f,
                                    16384.f,
                                    distance,
                                    radius_failure,
                                    stop)) {
                                // MP 0825c103、086e2d28 / SP 080dbaaa、0855c57c。原附加距离默认 4500。
                                svd.baked_volume_blend_radius = static_cast<std::uint32_t>(distance.value_or(0.f)) + 4500u;
                            } else {
                                if (!asset::isolatable_content_error(radius_failure.code)) {
                                    operation_failure = std::move(radius_failure);
                                    return false;
                                }
                                result->scene.diagnostics.push_back({radius_failure.code,
                                    localization::Text("FF25 static sky SVD volume distance: ") + radius_failure.message});
                            }
                        }
                        retain(svd.detail_mask.source);
                        retain(svd.height_map.source);
                        if (svd.variants.empty()) {
                            retain(svd.coefficients.source);
                            retain(svd.basis.source);
                        }
                        if (svd.blocks) {
                            retain(svd.blocks->indirection.source);
                            retain(svd.blocks->atlas.source);
                        }
                    }
                    if (result->scene.cloud_probe_gain && result->scene.fallback_probes) {
                        auto &gain = *result->scene.cloud_probe_gain;
                        diagnostics::Failure probe_failure;
                        if (!read_world_cloud_fallback_partition(*graph,
                                *record.header,
                                *record.name_key,
                                *references,
                                *transients,
                                *result->scene.fallback_probes,
                                gain.world_fallback_partition,
                                probe_failure,
                                stop)) {
                            if (!asset::isolatable_content_error(probe_failure.code) &&
                                !probe_failure.code.starts_with("dependency_index_")) {
                                operation_failure = std::move(probe_failure);
                                return false;
                            }
                            result->scene.diagnostics.push_back({probe_failure.code,
                                localization::Text("FF25 cloud World fallback probe: ") + probe_failure.message});
                        } else if (gain.world_fallback_partition) {
                            retain(*gain.world_fallback_partition);
                        }
                    }
                    const bool has_cloud_probe =
                        result->scene.cloud_probe_gain && result->scene.cloud_probe_gain->world_fallback_partition;
                    const auto cloud_uses_jitter = [has_cloud_probe](const asset::SceneCloudShape &shape) {
                        return shape.optics &&
                            (shape.optics->direct_light || (has_cloud_probe && shape.optics->ambient_occlusion_scale));
                    };
                    const auto &primary_cloud = result->scene.cloud_shape;
                    const auto &weather_clouds = result->scene.weather_clouds;
                    const auto &surface_weather = result->scene.weather;
                    const bool weather_uses_noise =
                        surface_weather && std::ranges::any_of(surface_weather->rows, [](const asset::SceneWeatherRow &row) {
                            return std::ranges::any_of(row.spatial_layers, &asset::SceneWeatherSpatialLayer::author_enabled) ||
                                row.has_prepared_puddles() || row.has_nearest_wetness() ||
                                row.prepared_base_puddles().value_or(0.f) > 0.f ||
                                (row.surface_enabled.value_or(false) &&
                                    std::ranges::any_of(row.regional_rain, [](const auto &rain) {
                                        return rain.nearest_page.has_value();
                                    }));
                        });
                    if (weather_uses_noise || (primary_cloud && cloud_uses_jitter(*primary_cloud)) ||
                        (weather_clouds && std::ranges::any_of(weather_clouds->shapes, cloud_uses_jitter))) {
                        diagnostics::Failure jitter_failure;
                        std::shared_ptr<const ff::PackageGraph> jitter_graph;
                        asset::SceneCloudJitter jitter;
                        if (!read_map_blue_noise(companion_request,
                                *references,
                                ref,
                                image_extract,
                                jitter_graph,
                                jitter,
                                jitter_failure,
                                stop)) {
                            if (!asset::isolatable_content_error(jitter_failure.code) &&
                                jitter_failure.code != "unsupported_image_format" &&
                                !jitter_failure.code.starts_with("dependency_index_")) {
                                operation_failure = std::move(jitter_failure);
                                return false;
                            }
                            result->scene.diagnostics.push_back({jitter_failure.code,
                                localization::Text("FF25 map blue noise: ") + jitter_failure.message});
                        } else {
                            if (!retain_companion(*jitter_graph, jitter.texture.source)) {
                                return false;
                            }
                            result->scene.cloud_jitter = std::move(jitter);
                        }
                    }
                    diagnostics::Failure decal_failure;
                    WorldDecalCodeMask decal_code_mask{companion_request, ref};
                    if (!options.map_overview && options.static_decals &&
                        !read_world_decals(*graph,
                            *record.header,
                            *references,
                            *transients,
                            image_extract,
                            options.image_options.native_max_edge,
                            *result,
                            decal_code_mask,
                            options.select_projection,
                            decal_failure,
                            stop)) {
                        if (!asset::isolatable_content_error(decal_failure.code) &&
                            decal_failure.code != "unsupported_image_format") {
                            operation_failure = std::move(decal_failure);
                            return false;
                        }
                        result->scene.diagnostics.push_back(
                            {decal_failure.code, localization::Text("FF25 map decals: ") + decal_failure.message});
                    }
                    if (decal_code_mask.texture &&
                        !retain_companion(*decal_code_mask.graph, decal_code_mask.texture->source)) {
                        return false;
                    }
                    if (!options.map_overview) {
                        WorldLightingRead lighting{*graph, *references, *transients, *result, stop};
                        diagnostics::Failure lighting_failure;
                        if (!lighting.prepare(*record.header, lighting_failure) &&
                            !lighting.report(lighting_failure, "FF25 world lighting inputs: ", operation_failure)) {
                            return false;
                        }
                        const auto before_partition = [&](std::uint32_t index, diagnostics::Failure &failure) {
                            return lighting.through(index, failure);
                        };
                        diagnostics::Failure probe_failure;
                        std::optional<asset::SceneReflectionProbes> probes;
                        std::array<std::shared_ptr<const ff::PackageGraph>, 3> probe_images;
                        if (!read_world_reflection_probes(*graph,
                                before_partition,
                                *record.header,
                                *transients,
                                companion_request,
                                *references,
                                ref,
                                image_extract,
                                probes,
                                probe_images,
                                result->scene.diagnostics,
                                probe_failure,
                                stop)) {
                            if (!asset::isolatable_content_error(probe_failure.code) &&
                                probe_failure.code != "unsupported_image_format" &&
                                !probe_failure.code.starts_with("dependency_index_")) {
                                operation_failure = std::move(probe_failure);
                                return false;
                            }
                            result->scene.diagnostics.push_back({probe_failure.code,
                                localization::Text("FF25 reflection probes: ") + probe_failure.message});
                        } else if (probes) {
                            if (!retain_companion(*probe_images[0], probes->angular_lut.source) ||
                                !retain_companion(*probe_images[1], probes->roughness_lut.source) ||
                                (probes->environment_brdf &&
                                    !retain_companion(*probe_images[2], probes->environment_brdf->source))) {
                                return false;
                            }
                            for (const auto &partition : probes->partitions) {
                                retain(partition.source);
                            }
                            for (const auto &image : probes->octahedra) {
                                retain(image.source);
                            }
                            result->scene.reflection_probes = std::move(probes);
                        }
                        if (progress) {
                            progress({asset::GeometryReadPhase::map_lighting});
                        }
                        if (!lighting.through(UINT32_MAX, operation_failure)) {
                            return false;
                        }
                    }
                    if (transients && !transients->finish_resolution(operation_failure)) {
                        return false;
                    }
                    companion_request.release_read_graphs();
                }
                const auto &cache = shaders.cache_leases();
                files.insert(files.end(), cache.begin(), cache.end());
            }
        }
        if (!model) {
            appearance_coverage(result->scene.meshes);
        }
        // 只在最终来源合并复用证明，避免后续每个外部分区打开时重复复验取景的全部资源。
        if (result->map_reads.reused_surfaces) {
            const auto &base = *std::get<asset::SceneReadOptions>(requested).map_base;
            const auto state = std::static_pointer_cast<native::WorldSurfaceState>(base.map_state);
            const auto &inputs = state->inputs;
            world_companion_leases.push_back(inputs.lease);
            result->components.insert(result->components.end(), inputs.components.begin(), inputs.components.end());
            result->membership.insert(result->membership.end(), inputs.membership.begin(), inputs.membership.end());
            result->dependencies.insert(
                result->dependencies.end(), inputs.dependencies.begin(), inputs.dependencies.end());
        }
        // 等值发生项都是本次实际消费的定义；沿现有公共依赖发布链逐完整引用复核。
        graph->append_equivalent_dependencies(result->dependencies);
        for (std::size_t z = 1; z < graph->zones().size(); ++z) {
            const auto &parts = graph->zones()[z].source.components;
            result->components.insert(result->components.end(), parts.begin(), parts.end());
        }
        if (streams) {
            const auto local = streams->leases();
            files.insert(files.end(), local.begin(), local.end());
        }
        for (const auto &file : files) {
            result->components.push_back(
                {file->path(), file->opened_observation().size, file->opened_observation().revision_key()});
        }
        auto input_lease = graph->source_lease();
        if (!world_companion_leases.empty()) {
            input_lease =
                std::make_shared<WorldCompanionLease>(std::move(input_lease), std::move(world_companion_leases));
        }
        result->lease = ff::source_lease(
            std::move(files), streams ? streams->bind_lease(std::move(input_lease)) : std::move(input_lease));
        if (!image_streams.bind(*result, operation_failure)) {
            return false;
        }
        if (transients) {
            transients->bind(*result);
            request.report_queries(result->map_reads.dependency_pages, result->map_reads.dependency_hits);
            result->map_reads.partitions = transients->opened();
            result->map_reads.partition_hits = transients->reused();
        }
        std::vector<std::shared_ptr<const asset::ISourceLease>> borrowed;
        native::collect_world_inputs(*result, borrowed);
        if (!borrowed.empty()) {
            result->lease = std::make_shared<WorldCompanionLease>(std::move(result->lease), std::move(borrowed));
        }
        if (progress) {
            progress({asset::GeometryReadPhase::verification});
        }
        if (!native::name_labels(*result, dictionary, operation_failure, stop)) {
            return false;
        }

        if (!result->validate(operation_failure)) {
            return false;
        }

        if (!result->lease->verify(operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (geometry_charge &&
            !graph->memory_budget()->manage(result, geometry_charge.bytes(), geometry_charge, operation_failure)) {
            return false;
        }
        native::publish_world_blocks(*result);
        operation_output = std::shared_ptr<const asset::SourceGeometryPreview>(std::move(result));
        return true;
    }

} // namespace qcodex::asset_readers::ff25::catalog_detail
