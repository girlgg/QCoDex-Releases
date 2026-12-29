#include "project_geometry.hpp"
#include "export_inputs.hpp"
#include <qcodex/composition/description.hpp>
#include <qcodex/animation/animation.hpp>
#include <set>
#include <qcodex/asset/display_name.hpp>
#include <qcodex/localization/message.hpp>
#include "model.hpp"
#include "image_attachments.hpp"
#include "codec.hpp"
#include <qcodex/catalog/service.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/export/png.hpp>
#include <qcodex/export/dds.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <map>
#include <format>

/// @brief JSON 数组本身不区分整数宽度和浮点精度，来源字段附带元素类型。
template<> struct glz::meta<qcodex::asset::SourceProperty> {
    using T = qcodex::asset::SourceProperty;
    static constexpr std::string_view types[] = {
        "u8", "u16", "u32", "u64", "f32", "f64", "vec2", "vec3", "vec4", "string"};
    static_assert(std::size(types) == std::variant_size_v<qcodex::asset::SourceValue>);
    static constexpr auto value = glz::object("name", &T::name, "type", [](const T &property) {
        return types[property.value.index()];
    }, "value", &T::value);
};
namespace qcodex::exporting::detail::model_input {
    /// @brief 单个原始 LOD 的来源、字典视图与不透明读取器载荷。
    struct Record {
        wire::Reference asset;
        std::string input_sha256, reader_revision, source_path;
        std::optional<std::string> observation;
        std::vector<wire::Component> components;
        std::uint32_t lod = 0;
        std::optional<wire::Dictionary> name_dictionary;
        wire::ProviderPayload provider_payload;
        /// @brief 仅记录有空层的网格，值按导出层顺序保存原始 UV 层号。
        std::map<std::size_t, std::vector<std::size_t>> uv_source_layers;
    };
}
namespace qcodex::exporting::detail {
    bool ModelExport::verify(diagnostics::Failure &operation_failure) const {
        for (const auto &document : documents) {
            const auto &source = *document;
            if (!source.lease) {
                operation_failure = diagnostics::Failure{"invalid_export",
                    qcodex::localization::message("message.model.model_export_source_has_no_stable_lease")};
                return false;
            }
            if (!source.lease->verify(operation_failure)) {
                return false;
            }
        }
        return true;
    }
    bool ModelExport::inputs(std::string &output, diagnostics::Failure &failure) const {
        std::vector<model_input::Record> records;
        for (const auto &document : documents) {
            const auto &source = *document;
            model_input::Record record;
            if (!reference_record(source.asset, record.asset, failure) ||
                !component_records(source.components, record.components, failure) ||
                !io::encode_path(source.path, record.source_path, failure)) {
                return false;
            }
            record.input_sha256 = source.input_sha256;
            record.reader_revision = source.reader_revision;
            record.observation = source.observation_key;
            record.lod = source.model.selected_lod;
            record.name_dictionary = dictionary_record(source.name_dictionary);
            record.provider_payload = provider_payload_record(source.model.payload);
            for (std::size_t i = 0; i < source.model.meshes.size(); ++i) {
                const auto &layers = source.model.meshes[i].texture_coordinates();
                if (std::ranges::none_of(layers, std::ranges::empty)) {
                    continue;
                }
                auto &indices = record.uv_source_layers[i];
                for (std::size_t layer = 0; layer < layers.size(); ++layer) {
                    if (!layers[layer].empty()) {
                        indices.push_back(layer);
                    }
                }
            }
            records.push_back(std::move(record));
        }
        return encode_json_record(records, output, failure);
    }
    bool prepare_model(const PrepareRequest &input,
        const ModelConfiguration &config,
        ModelExport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto &source_data = input.source;
        const auto &catalog = source_data.catalog;
        const auto &ref = source_data.ref;
        asset::ModelReadOptions options;
        options.lod = config.lod_mode == LodMode::one ? config.lod : 0;
        options.materials = true;
        options.native_fields = true;
        options.dependency_selections = config.dependency_selections;
        options.images = config.textures;

        if (options.images) {
            options.image_options =
                ExportInputs::image_options(config.image, config.texture_format == TextureFormat::dds);
        }
        ModelExport result;
        const auto read_lod = [&](std::uint32_t index) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            options.lod = index;
            std::shared_ptr<const asset::SourceModel> source;
            auto &models = input.inputs.models;
            const auto found = std::ranges::find_if(models, [&](const auto &entry) {
                const auto &prior = entry.first;
                return entry.second->asset == ref && prior.lod == options.lod && prior.images == options.images &&
                    prior.dependency_selections == options.dependency_selections &&
                    (!options.images || ExportInputs::same_image(prior.image_options, options.image_options));
            });
            input.inputs.record(found != models.end());
            if (found != models.end()) {
                source = found->second;
            } else {
                if (!catalog.model_shared(source_data.installation, ref, source, operation_failure, options, stop)) {
                    return false;
                }
                if (source->model.selected_lod != index) {
                    operation_failure = invalid(localization::message(
                        "message.model.the_requested_lod_does_not_exist_silent_substitution_is_not_allowed"));
                    return false;
                }
                if (!require_exportable_model(*source, operation_failure)) {
                    return false;
                }
                models.emplace_back(options, source);
            }
            result.documents.push_back(std::move(source));
            return true;
        };
        const auto first_lod = options.lod;
        if (!read_lod(first_lod)) {
            return false;
        }
        if (config.lod_mode == LodMode::all) {
            for (const auto &level : result.documents.front()->model.lods) {
                if (level.index != first_lod && !read_lod(level.index)) {
                    return false;
                }
            }
        }
        if (!result.verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    void place_vector(std::span<float> value, const asset::BoneTransform &placement, bool position) {
        const auto rotated = animation::rotate(placement.rotation, {value[0], value[1], value[2]});
        for (std::size_t axis = 0; axis < 3; ++axis) {
            value[axis] = rotated[axis] + (position ? placement.translation[axis] : 0.f);
        }
    }
    bool CompositionExport::verify(const catalog::Service &catalog,
        const source::SourceContext &installation,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        const auto &graph = assembly->graph;
        if (!graph->verify(failure) || !ModelExport::verify(failure)) {
            return false;
        }
        catalog::ReadSession session;
        if (!catalog.read_session(installation, session, failure, stop)) {
            return false;
        }
        for (const auto *references : {&graph->roots, &graph->resolved_assets}) {
            for (const auto &ref : *references) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                catalog::CatalogEntry entry;
                if (!session.asset(ref.asset_id, entry, failure)) {
                    return false;
                }
                if (entry.ref != ref) {
                    failure = {"source_changed", "Composition member changed during export"};
                    return false;
                }
            }
        }
        return true;
    }

    bool prepare_composition(const PrepareRequest &input,
        const ModelConfiguration &config,
        CompositionExport &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const auto &graph = input.assembly;
        if (!graph || graph->roots.empty() || graph->roots.front() != input.source.ref ||
            graph->character_skeleton.has_value() == graph->weapon_skeleton.has_value()) {
            failure = {"incomplete_composition",
                "A composition requires one verified assembly skeleton and its definition root"};
            return false;
        }
        CompositionExport result;
        auto &assembly = result.assembly.emplace();
        assembly.graph = graph;
        auto selection = config;
        if (selection.lod_mode == LodMode::all) {
            selection.lod_mode = LodMode::highest;
        }
        const auto read = [&](const asset::AssetRef &member, const composition::GraphNode &node) {
            SourceData data{
                input.source.catalog, input.source.installation, member, node.name.value_or(node.reference)};
            ModelExport part;
            if (!prepare_model({data, input.target, input.inputs}, selection, part, failure, stop)) {
                return false;
            }
            result.documents.push_back(std::move(part.documents.front()));
            return true;
        };
        const auto &rig = graph->character_skeleton ? *graph->character_skeleton : *graph->weapon_skeleton;
        assembly.skeleton.bones = rig.bones;
        assembly.skeleton.ordinary_bone_count = rig.ordinary_bone_count;
        assembly.skeleton.root_count = rig.root_count;
        assembly.skeleton.attachment_frames = rig.attachment_frames;
        if (!assembly.skeleton.validate(failure) ||
            !result.verify(input.source.catalog, input.source.installation, failure, stop)) {
            return false;
        }
        std::set<std::uint32_t> nodes;
        for (const auto &node : graph->nodes) {
            if (!nodes.insert(node.id).second) {
                failure = {"invalid_composition", "Duplicate composition node ID"};
                return false;
            }
            if (node.role == composition::GraphRole::definition) {
                continue;
            }
            if (node.status != composition::ComponentStatus::resolved || !node.asset_id || !node.placement) {
                failure = node.diagnostic
                    ? diagnostics::Failure{node.diagnostic->code, node.diagnostic->message}
                    : diagnostics::Failure{"incomplete_composition", "Missing resolved part or reference placement"};
                return false;
            }
            if (!node.placement->validate(failure)) {
                return false;
            }
            const auto member = std::ranges::find(graph->resolved_assets, *node.asset_id, &asset::AssetRef::asset_id);
            if (member == graph->resolved_assets.end() || std::ranges::any_of(node.bone_map, [&](auto bone) {
                return bone >= rig.bones.size() || bone > UINT16_MAX;
            })) {
                failure = {"invalid_composition", "Invalid component reference or assembly bone index"};
                return false;
            }
            if (node.role == composition::GraphRole::skeleton_anchor) {
                continue;
            }
            const auto found = std::ranges::find_if(result.documents, [&](const auto &doc) {
                return doc->asset == *member;
            });
            const auto index = static_cast<std::size_t>(found - result.documents.begin());
            if (found == result.documents.end()) {
                if (!read(*member, node)) {
                    return false;
                }
                assembly.instances.emplace_back();
            }
            assembly.instances[index].push_back(&node);
            const auto *model = result.documents[index].get();
            const auto &bones = model->model.skeleton;
            const auto &basis = result.documents.front()->model;
            if (basis.source_up_axis != model->model.source_up_axis ||
                basis.source_units_per_meter != model->model.source_units_per_meter) {
                failure = {"invalid_composition", "Composition members have inconsistent coordinate systems"};
                return false;
            }
            if (node.bone_map.size() != (bones ? bones->bones.size() : 0)) {
                failure = {"invalid_bone_map", "Composition map does not cover the original skeleton"};
                return false;
            }
        }
        for (const auto &edge : graph->edges) {
            if (!nodes.contains(edge.from) || !nodes.contains(edge.to)) {
                failure = {"invalid_composition", "Composition edge refers to an absent node"};
                return false;
            }
        }
        if (result.documents.empty()) {
            failure = {"incomplete_composition", "The assembly contains no geometry"};
            return false;
        }
        if (config.lod_mode == LodMode::all) {
            std::map<std::uint32_t, std::size_t> available;
            for (const auto &source : result.documents) {
                for (const auto &level : source->model.lods) {
                    available[level.index] += !level.unavailable_reason;
                }
            }
            selection.lod_mode = LodMode::one;
            for (const auto &[lod, count] : available) {
                if (!lod) {
                    continue;
                }
                if (count != result.parts()) {
                    result.warnings.emplace_back(std::format(
                        "Skipped LOD {}: available on {} of {} assembly parts", lod, count, result.parts()));
                    continue;
                }
                selection.lod = lod;
                for (std::size_t i = 0; i < result.parts(); ++i) {
                    const auto first = result.documents[i];
                    if (!read(first->asset, *assembly.instances[i].front())) {
                        return false;
                    }
                    const auto &base = first->model;
                    const auto &next = result.documents.back()->model;
                    if (base.source_up_axis != next.source_up_axis ||
                        base.source_units_per_meter != next.source_units_per_meter ||
                        base.skeleton.has_value() != next.skeleton.has_value() ||
                        (base.skeleton &&
                            !std::ranges::equal(
                                base.skeleton->bones, next.skeleton->bones, [](const auto &a, const auto &b) {
                        return a.identifier == b.identifier && a.parent == b.parent &&
                            a.reference_world.translation == b.reference_world.translation &&
                            a.reference_world.rotation == b.reference_world.rotation;
                    }))) {
                        failure = {
                            "invalid_composition", "LOD coordinate system or skeleton differs from the mapped part"};
                        return false;
                    }
                }
            }
        }
        output = std::move(result);
        return true;
    }
    static bool check_skin(ModelExport &result,
        const ModelConfiguration &config,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        for (const auto &source : result.documents) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            for (const auto &mesh : source->model.meshes) {
                const auto restriction = mesh.skin ? skin_export_restriction(*mesh.skin) : std::nullopt;
                if (!restriction) {
                    continue;
                }
                if (!config.allow_reference_pose) {
                    operation_failure = {restriction->reason, restriction->message};
                    return false;
                }
                auto warning =
                    localization::message("message.model.exported_mesh_as_reference_pose", {restriction->message});
                if (std::ranges::find(result.warnings, warning) == result.warnings.end()) {
                    result.warnings.push_back(std::move(warning));
                }
            }
        }
        return true;
    }
    bool prepare_supported_model(const PrepareRequest &input,
        const ModelConfiguration &config,
        ModelExport &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        ModelExport result;
        if (!prepare_model(input, config, result, failure, stop) || !check_skin(result, config, failure, stop)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool prepare_supported_composition(const PrepareRequest &input,
        const ModelConfiguration &config,
        CompositionExport &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        CompositionExport result;
        if (!prepare_composition(input, config, result, failure, stop) || !check_skin(result, config, failure, stop)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    /// @brief 文本块按实际 JSON 内容复用。普通文件交付仍写入独立事务。
    static bool text_block(Transaction &transaction,
        const std::filesystem::path &file,
        std::string_view role,
        std::string_view text,
        diagnostics::Failure &failure) {
        std::string key;
        std::filesystem::path path;
        bool reused = false;
        std::unique_ptr<NewFile> output;
        return (!transaction.live() || crypto::sha256(std::as_bytes(std::span(text)), key, failure)) &&
            transaction.block(file, key, path, reused, failure) &&
            (reused ||
                (NewFile::open(path, output, failure) && output->write(text, failure) && output->sync(failure) &&
                    output->close(failure))) &&
            transaction.record(file, role, failure);
    }
    bool record_composition(const ModelExport &prepared, Transaction &transaction, diagnostics::Failure &failure) {
        if (!prepared.assembly) {
            return true;
        }
        std::string description;
        std::filesystem::path relation;
        return composition::encode_graph(*prepared.assembly->graph, description, failure) &&
            transaction.primary("json", relation, failure, ".composition") &&
            text_block(transaction, relation, "composition", description, failure);
    }
    /// @brief 对大数组直接摘要，区分缺省通道与空通道，不序列化未变的逐顶点蒙皮。
    static bool binding_key(
        const asset::ModelGeometry &model, std::string &key, diagnostics::Failure &failure, std::stop_token stop) {
        crypto::Sha256 hash;
        if (!crypto::Sha256::open(hash, failure)) {
            return false;
        }
        const auto append = [&](const auto &values) {
            const auto bytes = std::as_bytes(std::span(values));
            const std::uint64_t length = bytes.size();
            return hash.append(std::as_bytes(std::span(&length, 1)), failure, stop) &&
                hash.append(bytes, failure, stop);
        };
        if (!append(std::string_view("bindings/2"))) {
            return false;
        }
        for (const auto &mesh : model.meshes) {
            std::string header;
            if (!encode_json_record(glz::arr{mesh.surface_index,
                                        mesh.material_slot,
                                        &mesh.source_properties,
                                        &mesh.payload,
                                        &mesh.subdivision,
                                        mesh.skin.has_value()},
                    header,
                    failure) ||
                !append(header)) {
                return false;
            }
            if (!mesh.skin) {
                continue;
            }
            const auto &skin = *mesh.skin;
            const auto restriction = skin_export_restriction(skin);
            if (!encode_json_record(glz::arr{skin.dual_quaternion,
                                        skin.weight_blend.has_value(),
                                        skin.frame_rebuild.has_value(),
                                        skin.frame_factors.has_value(),
                                        restriction ? restriction->reason : std::string{}},
                    header,
                    failure) ||
                !append(header) || !append(skin.joints) || !append(skin.weights) ||
                !append(skin.grouped_influence_counts) ||
                (skin.weight_blend && (!append(skin.weight_blend->blend) || !append(skin.weight_blend->frames))) ||
                (skin.frame_rebuild &&
                    (!append(skin.frame_rebuild->offsets) || !append(skin.frame_rebuild->triangles))) ||
                (skin.frame_factors &&
                    (!append(skin.frame_factors->coefficients) || !append(skin.frame_factors->influence_counts)))) {
                return false;
            }
        }
        return hash.finish(key, failure, stop);
    }
    /// @brief 通用模型及工程目标需要的原生通道按来源和 LOD 写一次。只借用 Assets，逐部件编码以限制临时内存。
    static bool record_sources(const ModelExport &prepared,
        const ModelImages &images,
        float scale,
        Transaction &transaction,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::filesystem::path file, path;
        std::unique_ptr<NewFile> output;
        if (!transaction.live() &&
            (!transaction.primary("json", file, failure, ".sources") || !transaction.reserve(file, path, failure) ||
                !NewFile::open(path, output, failure) || !output->write("[", failure))) {
            return false;
        }
        for (std::size_t n = 0; n < prepared.documents.size(); ++n) {
            const auto &document = *prepared.documents[n];
            const auto &model = document.model;
            const auto &appearance = *document.appearance;
            std::vector<glz::raw_json> meshes, materials, slots;
            const auto prefix = std::to_string(n);
            const std::filesystem::path binding = prefix + ".bindings";
            bool reused = false;
            if (transaction.live()) {
                std::string key;
                if (!binding_key(model, key, failure, stop) ||
                    !transaction.block(binding, key, path, reused, failure)) {
                    return false;
                }
            }
            if (!reused) {
                for (const auto &mesh : model.meshes) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    glz::raw_json skin{"null"};
                    if (mesh.skin) {
                        const auto &data = *mesh.skin;
                        const auto restriction = skin_export_restriction(data);
                        if (!encode_json_record(glz::obj{"joints",
                                                    &data.joints,
                                                    "weights",
                                                    &data.weights,
                                                    "grouped_influence_counts",
                                                    &data.grouped_influence_counts,
                                                    "dual_quaternion",
                                                    data.dual_quaternion,
                                                    "weight_blend",
                                                    &data.weight_blend,
                                                    "frame_rebuild",
                                                    &data.frame_rebuild,
                                                    "frame_factors",
                                                    &data.frame_factors,
                                                    "reference_pose_reason",
                                                    restriction ? restriction->reason : std::string{}},
                                skin.str,
                                failure)) {
                            return false;
                        }
                    }
                    if (!encode_json_record(glz::obj{"surface_index",
                                                mesh.surface_index,
                                                "material_slot",
                                                mesh.material_slot,
                                                "source_properties",
                                                &mesh.source_properties,
                                                "payload",
                                                &mesh.payload,
                                                "subdivision",
                                                &mesh.subdivision,
                                                "skin",
                                                std::move(skin)},
                            meshes.emplace_back().str,
                            failure)) {
                        return false;
                    }
                }
                if (transaction.live()) {
                    std::string text;
                    std::unique_ptr<NewFile> data;
                    if (!encode_json_record(meshes, text, failure) || !NewFile::open(path, data, failure) ||
                        !data->write(text, failure) || !data->close(failure)) {
                        return false;
                    }
                    meshes.clear();
                }
            }
            if (transaction.live() && !transaction.record(binding, "bindings", failure)) {
                return false;
            }
            for (const auto &slot : appearance.model_slots) {
                if (!encode_json_record(glz::obj{"slot", slot.slot, "material", slot.material, "source", &slot.source},
                        slots.emplace_back().str,
                        failure)) {
                    return false;
                }
            }
            for (const auto &material : appearance.materials) {
                std::map<std::uint32_t, std::optional<std::uint32_t>> textures;
                for (const auto &slot : material.texture_slots) {
                    textures.emplace(slot.index, slot.image);
                }
                if (!encode_json_record(glz::obj{"logical_key",
                                            material.logical_key,
                                            "name",
                                            material.name,
                                            "texture_slots",
                                            textures,
                                            "base_color",
                                            material.base_color,
                                            "native_fields",
                                            &material.native_fields},
                        materials.emplace_back().str,
                        failure)) {
                    return false;
                }
            }
            std::vector<std::string> keys;
            for (const auto &image : appearance.images) {
                keys.push_back(image.description.logical_key);
            }
            std::vector<std::uint32_t> node_ids;
            if (prepared.assembly) {
                for (const auto *instance : prepared.instances(n)) {
                    node_ids.push_back(instance->id);
                }
            }
            std::string record;
            if (!encode_json_record(glz::obj{"asset_id",
                                        document.asset.asset_id,
                                        "node_ids",
                                        &node_ids,
                                        "logical_key",
                                        model.logical_key,
                                        "name",
                                        model.name,
                                        "payload",
                                        &model.payload,
                                        "lod",
                                        model.selected_lod,
                                        "scale",
                                        scale,
                                        "units_per_meter",
                                        model.source_units_per_meter,
                                        "source_up_axis",
                                        model.source_up_axis,
                                        "source_properties",
                                        &model.source_properties,
                                        "skeleton",
                                        &model.skeleton,
                                        "material_keys",
                                        &model.material_keys,
                                        "model_slots",
                                        &slots,
                                        "materials",
                                        &materials,
                                        "image_keys",
                                        &keys,
                                        "image_paths",
                                        &images[n],
                                        "meshes",
                                        &meshes},
                    record,
                    failure)) {
                return false;
            }
            if (transaction.live()) {
                if (!text_block(transaction, prefix + ".source", "source", record, failure)) {
                    return false;
                }
            } else if ((n && !output->write(",", failure)) || !output->write(record, failure)) {
                return false;
            }
        }
        return transaction.live() ||
            (output->write("]", failure) && output->sync(failure) && output->close(failure) &&
                transaction.record(file, "sources", failure));
    }
    void report_linear_skinning(ModelExport &prepared) {
        for (const auto &document : prepared.documents) {
            const auto &source = *document;
            for (const auto &mesh : source.model.meshes) {
                const auto restriction = mesh.skin ? skin_export_restriction(*mesh.skin) : std::nullopt;
                if (restriction || mesh.subdivision) {
                    const auto reason = mesh.subdivision
                        ? localization::Text{"Native dual-quaternion skinning and post-skin surface subdivision"}
                        : restriction->message;
                    prepared.warnings.push_back(
                        localization::message("message.model.cast_linear_skinning_approximation",
                            {source.model.selected_lod, mesh.surface_index, mesh.positions.size(), reason}));
                }
            }
        }
    }
    bool prepare_model_attachments(ModelExport &prepared,
        const ModelConfiguration &config,
        Transaction &transaction,
        ModelImages &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool include_sources) {
        std::map<std::string, std::string> written;
        ModelImages images;
        for (const auto &document : prepared.documents) {
            const auto &source = *document;
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            std::vector<std::optional<std::string>> paths;
            if (!encode_images(source,
                    source.asset,
                    *source.appearance,
                    config.textures,
                    config.texture_format,
                    config.allow_missing_textures,
                    transaction,
                    written,
                    prepared.warnings,
                    paths,
                    operation_failure,
                    stop)) {
                return false;
            }
            images.push_back(std::move(paths));
        }
        if ((prepared.assembly || include_sources) &&
            !record_sources(prepared, images, config.scale, transaction, operation_failure, stop)) {
            return false;
        }
        operation_output = std::move(images);
        return true;
    }
    bool prepare_project(ModelExport &prepared,
        const ModelConfiguration &config,
        Transaction &transaction,
        const std::filesystem::path &path,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        report_linear_skinning(prepared);
        ModelImages images;
        if (!prepare_model_attachments(prepared, config, transaction, images, failure, stop, true) ||
            !record_composition(prepared, transaction, failure)) {
            return false;
        }
        std::unique_ptr<NewFile> output;
        if (!transaction.live() && !NewFile::open(path, output, failure)) {
            return false;
        }
        for (std::size_t i = 0; i < prepared.documents.size(); ++i) {
            const auto &doc = prepared.documents[i];
            const auto visit = [&](const auto &emit) {
                for (const auto &mesh : doc->model.meshes) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (!emit_project_mesh(mesh, emit)) {
                        return false;
                    }
                }
                return true;
            };
            const auto write = [&](std::string_view bytes) {
                return output->write(bytes, failure);
            };
            if (!transaction.live()) {
                if (!visit(write)) {
                    return false;
                }
                continue;
            }
            std::string key;
            crypto::Sha256 hash;
            const std::filesystem::path file = std::to_string(i) + ".qcgeo";
            std::filesystem::path staged;
            bool reused = false;
            if (!crypto::Sha256::open(hash, failure) || !visit([&](std::string_view bytes) {
                return hash.append(std::as_bytes(std::span(bytes)), failure, stop);
            }) ||
                !hash.finish(key, failure, stop) || !transaction.block(file, key, staged, reused, failure) ||
                (!reused && (!NewFile::open(staged, output, failure) || !visit(write) || !output->close(failure))) ||
                !transaction.record(file, "geometry", failure)) {
                return false;
            }
        }
        return transaction.live() || output->close(failure);
    }
    bool record_model_lods(const ModelExport &prepared,
        float scale,
        Transaction &transaction,
        const std::filesystem::path &file,
        diagnostics::Failure &operation_failure) {
        std::vector<std::uint32_t> lods;
        for (std::size_t i = 0; i < prepared.documents.size(); i += prepared.parts()) {
            lods.push_back(prepared.documents[i]->model.selected_lod);
        }
        if (prepared.assembly) {
            if (!record_composition(prepared, transaction, operation_failure)) {
                return false;
            }
            if (lods.size() == 1) {
                return transaction.record(file,
                    "primary",
                    operation_failure,
                    glz::obj{"lod", lods.front(), "scale", scale, "parts", prepared.parts()});
            }
            return transaction.record(
                file, "primary", operation_failure, glz::obj{"lods", lods, "scale", scale, "parts", prepared.parts()});
        }
        return transaction.record(file, "primary", operation_failure, glz::obj{"lods", std::move(lods)});
    }
} // namespace qcodex::exporting::detail
