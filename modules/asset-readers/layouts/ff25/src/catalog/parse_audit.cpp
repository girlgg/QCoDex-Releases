#include "../native/model_record.hpp"
#include "parse_audit.hpp"
#include "../native/models.hpp"
#include "../native/images.hpp"
#include "../native/materials.hpp"
#include "../native/world.hpp"
#include "../native/xanim.hpp"
#include "../native/audio.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <format>
#include <tuple>
#include <algorithm>
#include <qcodex/localization/message.hpp>

namespace qcodex::asset_readers::ff25::catalog_detail {
    namespace {
        namespace ff = native::fastfile;
        std::string failure(std::string_view code) {
            for (const auto value : {"input_missing",
                     "missing_stream",
                     "missing_source",
                     "missing_input",
                     "missing_dependency",
                     "missing_techset",
                     "missing_material_dependency"}) {
                if (code == value) {
                    return "input_missing";
                }
            }
            for (const auto value : {"unsupported_asset",
                     "unsupported_type",
                     "unsupported_layout",
                     "unsupported_operation",
                     "migration_pending"}) {
                if (code == value) {
                    return "unsupported";
                }
            }
            return "failed";
        }
        void problem(asset::ParseAuditRecord &out, const asset::DataDiagnostic &diagnostic) {
            if (out.diagnostics.size() < 16) {
                out.diagnostics.push_back(diagnostic);
            }
            ++out.values["diagnostic_count"];
            if (out.status == "complete") {
                out.status = "partial";
            }
        }
        void geometry(asset::ParseAuditRecord &out, const asset::ModelGeometry &model) {
            out.values["meshes"] += model.meshes.size();
            for (const auto &mesh : model.meshes) {
                out.values["vertices"] += mesh.positions.size();
                out.values["triangles"] += mesh.triangles.size();
            }
            if (model.skeleton) {
                out.values["bones"] = model.skeleton->bones.size();
            }
            if (model.skeleton_diagnostic) {
                problem(out, *model.skeleton_diagnostic);
            }
        }
    } // namespace
    bool parse_audit(const source::SourceContext &context,
        const std::filesystem::path &path,
        const asset::ParseAuditOptions &options,
        const ff::PackageLoader &packages,
        native::CdnStore &cdn,
        const material::IProgramInputsResolver &programs,
        asset::SourceParseAudit &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const catalog::IReferences *references) {
        ff::PackageRequest request(packages, context, references, stop);
        std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::PackageGraph> graph;
        if (!request.open(path,
                {.mode = ff::zone::Scope::Mode::complete, .isolate_failures = true},
                true,
                graph,
                operation_failure,
                {},
                {})) {
            return false;
        }
        const auto &primary = graph->zones().front();
        const auto &session = *primary.session;
        asset::SourceParseAudit result;
        static_cast<asset::SourceReceipt &>(result) = primary.source;
        result.lease = graph->source_lease();
        auto &audit = result.audit;
        audit.declared = session.directory_records().size();
        audit.walked = session.records().size();
        audit.consumed_bytes = session.consumed_bytes();
        audit.unresolved_bindings = session.storage().unresolved_bindings.size();
        audit.state_gap = session.storage().state_gap.has_value();
        audit.structure_complete =
            session.complete() && !audit.state_gap && !audit.unresolved_bindings && audit.declared == audit.walked;
        audit.records.reserve(audit.declared);
        std::optional<native::Streams> streams;
        std::vector<std::shared_ptr<const io::ReadOnlyFile>> files;
        const auto extract = [&](std::uint64_t key,
                                 std::size_t bytes,
                                 native::StreamData &operation_output,
                                 diagnostics::Failure &operation_failure) -> bool {
            if (!streams) {
                qcodex::asset_readers::ff25::native::Streams read_1;
                if (!native::Streams::open(context, read_1, operation_failure, stop)) {
                    return false;
                }
                streams.emplace(std::move(read_1));
            }
            qcodex::asset_readers::ff25::native::StreamData local_value;
            diagnostics::Failure local_failure;
            const bool local = streams->read(key, bytes, local_value, local_failure, stop);
            if (local) {
                operation_output = std::move(local_value);
                return true;
            }
            if (local_failure.code != "missing_stream") {
                operation_failure = local_failure;
                return false;
            }
            qcodex::asset_readers::ff25::native::CdnData found_input_value;
            if (!cdn.read_available_image(
                    context.asset_root, *streams, key, bytes, found_input_value, operation_failure, stop)) {
                return false;
            }
            auto found = std::move(found_input_value);
            files.insert(files.end(), found.leases.begin(), found.leases.end());
            operation_output = std::move(found.data);
            return true;
        };
        const auto model_stream = [&](std::uint64_t key,
                                      std::size_t bytes,
                                      ff::Bytes &operation_output,
                                      diagnostics::Failure &operation_failure) -> bool {
            qcodex::asset_readers::ff25::native::StreamData data;
            if (!extract(key, bytes, data, operation_failure)) {
                return false;
            }
            operation_output = std::move(data.bytes);
            return true;
        };
        using CacheKey = std::tuple<std::uint32_t, std::uint64_t, std::size_t, std::size_t, std::size_t>;
        std::map<CacheKey, asset::ParseAuditRecord> decoded;
        std::uint64_t attempted = 0;
        for (const auto &record : session.directory_records()) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            asset::ParseAuditRecord row;
            row.ordinal = record.ordinal;
            row.native_key = record.name_key.value_or(record.key);
            row.type_id = std::format("native:25:{:08x}", record.type_hash);
            if (record.ordinal >= audit.walked) {
                row.checker = "not_walked";
                audit.records.push_back(std::move(row));
                continue;
            }
            if (record.diagnostic) {
                row.status = failure(record.diagnostic->code);
                row.checker = "native_structure";
                row.diagnostics.push_back(*record.diagnostic);
                audit.structure_complete = false;
                audit.records.push_back(std::move(row));
                continue;
            }
            if (!record.header) {
                row.status = "structure_only";
                row.structure_verified = true;
                row.checker = "empty_or_alias_directory_record";
                audit.records.push_back(std::move(row));
                continue;
            }
            const auto header = *record.header;
            row.header_bytes = header.size;
            if (diagnostics::Failure structure_failure; ![&]() -> bool {
                if (qcodex::asset_readers::ff25::native::fastfile::ByteSpan validated_bytes;
                    !graph->bytes(header, validated_bytes, structure_failure)) {
                    return false;
                }
                const qcodex::asset_readers::ff25::native::fastfile::LoadedZone *read_1;
                if (!graph->origin(header, read_1, structure_failure)) {
                    return false;
                }
                const auto &storage = (*read_1).session->storage();
                const ff::zone::BindingKey lo{header.allocation, header.offset},
                    hi{header.allocation, header.offset + header.size};
                for (auto at = storage.unresolved_bindings.lower_bound(lo);
                    at != storage.unresolved_bindings.end() && at->first < hi;
                    ++at) {
                    structure_failure = diagnostics::Failure{at->second.code, at->second.message};
                    return false;
                }
                for (auto at = storage.asset_references.lower_bound(lo);
                    at != storage.asset_references.end() && at->first < hi;
                    ++at) {
                    if (at->second.unresolved) {
                        const auto kind = at->second.kind;
                        if ((record.kind == 8 && (kind == 73 || kind == 221)) || (record.kind == 61 && kind == 375)) {
                            std::optional<ff::zone::View> target;
                            const auto offset = at->first.second - header.offset;
                            if (!graph->asset_field(header, offset, kind, target, structure_failure)) {
                                // 单文件检查可以没有完整目录，此时仍按未决引用隔离，不能中断整份报告。
                                const auto &code = structure_failure.code;
                                if (code == "dependency_index_pending" || code == "dependency_index_incomplete" ||
                                    code == "ambiguous_dependency" || code == "ambiguous_asset") {
                                    structure_failure = {"dependency_unresolved", structure_failure.message};
                                }
                                return false;
                            }
                            if (target) {
                                ++row.values[target->owner == header.owner ? "resolved_local_references"
                                                                          : "resolved_external_references"];
                                continue;
                            }
                        }
                        structure_failure =
                            diagnostics::Failure{at->second.unresolved->code, at->second.unresolved->message};
                        return false;
                    }
                }
                row.structure_verified = true;
                row.status = "structure_only";
                row.checker = "native_structure";

                return true;
            }()) {
                const auto &error = structure_failure;
                if (!asset::isolatable_content_error(error.code)) {
                    operation_failure = diagnostics::Failure(error);
                    return false;
                }
                row.status = failure(error.code);
                row.diagnostics.push_back({error.code, error.message});
                audit.structure_complete = false;
                audit.records.push_back(std::move(row));
                continue;
            }
            const bool selected =
                options.types.empty() || std::ranges::find(options.types, row.type_id) != options.types.end();
            if (options.structure_only) {
                row.checker = "native_structure_requested";
                audit.records.push_back(std::move(row));
                continue;
            }
            if (!selected) {
                row.status = "uninspected";
                row.checker = "content_not_selected";
                audit.records.push_back(std::move(row));
                continue;
            }
            const CacheKey key{record.kind, header.owner, header.allocation, header.offset, header.size};
            if (const auto found = decoded.find(key); found != decoded.end()) {
                const auto ordinal = row.ordinal;
                const auto native_key = row.native_key;
                row = found->second;
                row.ordinal = ordinal;
                row.native_key = native_key;
                row.values["reused_alias"] = 1;
                audit.records.push_back(std::move(row));
                continue;
            }
            if (options.asset_limit && attempted >= *options.asset_limit) {
                row.status = "uninspected";
                row.checker = "content_limit_reached";
                audit.records.push_back(std::move(row));
                continue;
            }
            ++attempted;
            if (diagnostics::Failure content_failure; ![&]() -> bool {
                try {
                    row.status = "complete";
                    if (record.kind == 8) {
                        row.checker = "model_all_lods_geometry_skeleton_material_keys";
                        asset::ModelGeometry model;
                        if (!native::read_model(*graph, header, 0, model_stream, model, content_failure, stop)) {
                            return false;
                        }
                        row.values["lods"] = model.lods.size();
                        geometry(row, model);
                        ++row.values["decoded_lods"];
                        for (std::size_t lod = 1; lod < model.lods.size(); ++lod) {
                            if ((stop).stop_requested()) {
                                content_failure = diagnostics::cancellation_failure();
                                return false;
                            }

                            asset::ModelGeometry value;
                            if (!native::read_model(*graph,
                                    header,
                                    static_cast<std::uint32_t>(lod),
                                    model_stream,
                                    value,
                                    content_failure,
                                    stop)) {
                                return false;
                            }
                            geometry(row, value);
                            ++row.values["decoded_lods"];
                        }
                    } else if (record.kind == 10) {
                        row.checker = "material_native_bindings_constants_techset_no_shading";
                        native::MaterialReader reader(*graph, stop, programs);
                        std::uint32_t index;
                        if (!reader.material(header, index, content_failure)) {
                            return false;
                        }
                        auto data = reader.take_native();
                        if (index >= data.materials.size()) {
                            content_failure =
                                diagnostics::Failure{"invalid_content", "Native material index is out of range"};
                            return false;
                        }
                        const auto &value = data.materials[index];
                        row.values["texture_slots"] = value.texture_slots.size();
                        row.values["image_references"] = data.images.size();
                        row.values["native_payload_bytes"] = value.payload.bytes.size();
                        for (const auto &slot : value.texture_slots) {
                            if (slot.diagnostic) {
                                if (slot.diagnostic->code == "null_image") {
                                    ++row.values["null_image_slots"];
                                } else {
                                    problem(row, *slot.diagnostic);
                                }
                            }
                        }
                        for (const auto &diagnostic : value.diagnostics) {
                            if (diagnostic.code.starts_with("invalid_") || diagnostic.code.starts_with("missing_") ||
                                diagnostic.code == "input_missing" || diagnostic.code == "semantic_unknown") {
                                problem(row, diagnostic);
                            }
                        }
                    } else if (record.kind == 14) {
                        row.checker = "image_native_all_declared_mips";
                        asset::ImageReadOptions image_options;
                        image_options.mip = 0;
                        qcodex::asset_readers::ff25::native::ImageInput input;
                        if (!native::image_input(*graph, header, input, content_failure, stop)) {
                            return false;
                        }
                        asset::ImageData image;
                        if (!native::read_image(input, image_options, extract, image, content_failure, stop)) {
                            return false;
                        }
                        row.values["width"] = image.width;
                        row.values["height"] = image.height;
                        row.values["declared_mips"] = image.mip_count;
                        row.values["decoded_mips"] = image.native_mips().size();
                        if (image.diagnostic) {
                            problem(row, *image.diagnostic);
                        }
                        if (image.native_mips().size() != image.mip_count) {
                            problem(row, {"incomplete_mips", "Not all declared image mip payloads were read"});
                        }
                    } else if (record.kind == 6) {
                        row.checker = "animation_curves_events_tracks";
                        asset::AnimationData data;
                        if (!native::read_animation(
                                *graph, header, row.native_key, extract, data, content_failure, stop)) {
                            return false;
                        }
                        if (!data.validate(content_failure)) {
                            return false;
                        }

                        row.values["curves"] = data.animation.curves.size();
                        row.values["events"] = data.animation.events.size();
                        row.values["frames"] = data.animation.numframes;
                        for (const auto &diagnostic : data.animation.diagnostics) {
                            problem(row, diagnostic);
                        }
                        if (!data.animation.capabilities.unsupported.empty()) {
                            problem(row,
                                {"unsupported_animation_channels", "Animation contains undecoded channel classes"});
                        }
                    } else if (record.kind == 186) {
                        row.checker = "audio_native_pcm";
                        native::AudioInput input;
                        if (!native::audio_input(*graph, header, input, content_failure)) {
                            return false;
                        }
                        asset::AudioData data;
                        if (!native::read_audio(input,
                                [&](std::uint64_t k,
                                    std::size_t lo,
                                    std::size_t hi,
                                    bool container,
                                    native::StreamData &operation_output,
                                    diagnostics::Failure &operation_failure) -> bool {
                            if (!streams) {
                                native::Streams opened;
                                if (!native::Streams::open(context, opened, operation_failure, stop)) {
                                    return false;
                                }
                                streams.emplace(std::move(opened));
                            }
                            return streams->read_audio_object(
                                k, lo, hi, container, operation_output, operation_failure, stop);
                        },
                                data,
                                content_failure,
                                stop)) {
                            return false;
                        }
                        if (!asset::validate_audio(data, content_failure)) {
                            return false;
                        }

                        if (const auto *unavailable = std::get_if<asset::AudioUnavailable>(&data)) {
                            row.status = failure(unavailable->code);
                            row.diagnostics.push_back({unavailable->code, unavailable->message});
                        } else {
                            const auto &audio = std::get<asset::AudioDecoded>(data);
                            row.values["pcm_values"] = audio.audio.samples.size();
                            row.values["channels"] = audio.audio.channels;
                            row.values["sample_rate"] = audio.audio.sample_rate;
                            row.values["native_notices"] = audio.diagnostics.size();
                            for (const auto &diagnostic : audio.diagnostics) {
                                if (diagnostic.code == "speaker_roles_unproven" ||
                                    diagnostic.code.starts_with("unsupported_") ||
                                    diagnostic.code.starts_with("invalid_") ||
                                    diagnostic.code.starts_with("missing_") || diagnostic.code == "semantic_unknown") {
                                    problem(row, diagnostic);
                                }
                            }
                        }
                    } else if (record.kind == 41) {
                        row.checker = "map_geometry_static_models_instances_no_shading";
                        native::WorldTransientSources transients(packages, context, graph, row.native_key, stop);
                        asset::GeometryCoverage coverage;
                        asset::AssetRef ref;
                        ref.source_path = primary.source.path;
                        ref.source_revision = primary.source.input_sha256;
                        ref.type_id = row.type_id;
                        ref.ordinal = row.ordinal;
                        asset::SceneGeometry scene;
                        if (!native::read_world_data(*graph,
                                header,
                                model_stream,
                                scene,
                                content_failure,
                                stop,
                                &coverage,
                                &ref,
                                [&](std::uint32_t zone,
                                    std::optional<qcodex::asset_readers::ff25::native::WorldZoneSource>
                                        &operation_output,
                                    diagnostics::Failure &operation_failure) -> bool {
                            return transients.read(zone, operation_output, operation_failure);
                        })) {
                            return false;
                        }
                        row.values["meshes"] = scene.meshes.size();
                        row.values["models"] = scene.models.size();
                        row.values["instances"] = scene.instances.size() + scene.model_instances.size();
                        for (const auto &unit : coverage.units) {
                            if (unit.diagnostic) {
                                ++row.values["unavailable_units"];
                                problem(row, *unit.diagnostic);
                            }
                        }
                        for (const auto &diagnostic : scene.diagnostics) {
                            if (diagnostic.code != "zero_scale_instance") {
                                problem(row, diagnostic);
                            }
                        }
                        transients.bind(result);
                    } else if (record.type_hash == 0x0b58661c || record.type_hash == 0x8569688d ||
                        record.type_hash == 0x74aaf39d || record.type_hash == 0xaca3479b ||
                        record.type_hash == 0x69864dc2 || record.type_hash == 0xe06c7e34) {
                        row.checker = "map_entities_original_structure";
                        const auto &source_table = session.storage().script_table;
                        if (source_table) {
                            row.values["scriptstring_slots"] = source_table->count;
                        }
                        ff::ByteSpan root;
                        if (!graph->bytes(header, root, content_failure)) {
                            return false;
                        }
                        if (record.type_hash == 0x74aaf39d) {
                            const auto *profile = graph->model_layouts(header, content_failure);
                            if (!profile) {
                                return false;
                            }
                            const auto &table = *profile->features.roots.at(record.kind).fallback->child("spawn_table");
                            const auto &rows = *table.element->child("spawns");
                            row.values["spawn_rows_72"] = ff::zone::decode<std::uint16_t>(
                                root.subspan(table.offset + rows.count_offset, rows.count_width));
                        } else if (record.type_hash == 0x8569688d) {
                            const auto *profile = graph->model_layouts(header, content_failure);
                            if (!profile) {
                                return false;
                            }
                            const auto *layout = profile->features.root_for_extent(record.kind, root.size());
                            if (!layout) {
                                content_failure = {"unsupported_layout", "Map entities partition has no source layout"};
                                return false;
                            }
                            const auto &data = *layout->child("data");
                            const auto &rows = *data.element->child("leading_00");
                            row.values["partition_rows_12"] = ff::zone::decode<std::uint32_t>(
                                root.subspan(data.offset + rows.count_offset, rows.count_width));
                        }
                    } else if (record.kind == 63 || record.kind == 64 || record.kind == 65 || record.kind == 71) {
                        row.status = "raw_only";
                        row.checker = "original_payload_not_bytecode_parser";
                        qcodex::asset_readers::ff25::native::fastfile::ByteSpan h;
                        if (!graph->bytes(header, h, content_failure)) {
                            return false;
                        }
                        const auto *layouts = graph->model_layouts(header, content_failure);
                        if (!layouts) {
                            return false;
                        }
                        std::size_t slot;
                        std::uint64_t size = 0;
                        if (record.kind == 71) {
                            const auto *layout = layouts->features.root_for_extent(record.kind, h.size());
                            if (!layout) {
                                content_failure = {"unsupported_layout", "LuaFile has no source layout"};
                                return false;
                            }
                            const auto &bytes = *layout->child("bytes");
                            slot = bytes.offset;
                            size = ff::zone::decode<std::uint32_t>(h.subspan(bytes.count_offset, bytes.count_width));
                        } else if (record.kind == 63) {
                            const auto &layout = layouts->rawfile;
                            slot = layout.at("buffer");
                            std::uint32_t compressed;
                            if (!ff::u32(h, layout.at("packed_length"), compressed, content_failure)) {
                                return false;
                            }
                            if (compressed) {
                                size = compressed;
                            } else {
                                std::uint32_t plain;
                                if (!ff::u32(h, layout.at("plain_length"), plain, content_failure)) {
                                    return false;
                                }
                                size = std::uint64_t(plain) + layouts->rawfile_plain_suffix;
                            }
                        } else {
                            const auto &bytes = layouts->array_roots.at(record.kind).arrays.front();
                            slot = bytes.slot;
                            std::uint32_t count;
                            if (!ff::u32(h, bytes.count_at, count, content_failure)) {
                                return false;
                            }
                            size = std::uint64_t(count) * bytes.stride;
                        }
                        if (size) {
                            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> payload;
                            if (!graph->resolve(header, slot, payload, content_failure)) {
                                return false;
                            }
                            if (!payload) {
                                content_failure =
                                    diagnostics::Failure{"input_missing", "Raw payload reference is unresolved"};
                                return false;
                            }
                            qcodex::asset_readers::ff25::native::fastfile::zone::View read_6;
                            if (!graph->subview(*payload, 0, static_cast<std::size_t>(size), read_6, content_failure)) {
                                return false;
                            }
                            qcodex::asset_readers::ff25::native::fastfile::ByteSpan validation;
                            if (!graph->bytes(std::move(read_6), validation, content_failure)) {
                                return false;
                            }
                        }
                        row.values["payload_bytes"] = size;
                    } else {
                        row.status = "structure_only";
                        row.checker = "native_structure_no_complete_information_checker";
                    }

                    return true;
                } catch (const std::bad_alloc &) {
                    content_failure =
                        diagnostics::Failure{"resource_limit", "Asset decoding exceeded the reader memory budget"};
                    return false;
                }
            }()) {
                const auto &error = content_failure;
                if (error.kind == diagnostics::FailureKind::cancelled || error.code == "source_changed" ||
                    error.code == "io_error") {
                    operation_failure = diagnostics::Failure(error);
                    return false;
                }
                row.status = row.status == "complete" && !row.values.empty() ? "partial" : failure(error.code);
                row.diagnostics.push_back({error.code, error.message});
            }
            decoded.emplace(key, row);
            audit.records.push_back(std::move(row));
        }
        // 字段核验可以按需打开外部定义，收齐实际参与核验的来源。
        for (std::size_t n = 1; n < graph->zones().size(); ++n) {
            const auto &source = graph->zones()[n].source;
            result.components.insert(result.components.end(), source.components.begin(), source.components.end());
            result.membership.insert(result.membership.end(), source.membership.begin(), source.membership.end());
        }
        if (streams) {
            const auto local = streams->leases();
            files.insert(files.end(), local.begin(), local.end());
        }
        for (const auto &file : files) {
            result.components.push_back(
                {file->path(), file->opened_observation().size, file->opened_observation().revision_key()});
        }
        if (streams) {
            result.lease = streams->bind_lease(result.lease);
            result.membership.push_back({context.asset_root, true});
            for (const auto &ancestor : context.ancestor_sources) {
                result.membership.push_back({ancestor.asset_root, true});
            }
        }
        result.lease = ff::source_lease(std::move(files), result.lease);
        if (!graph->verify(operation_failure)) {
            return false;
        }

        if (!result.lease->verify(operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::catalog_detail
