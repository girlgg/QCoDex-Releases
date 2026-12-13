#include "../native/model_record.hpp"
#include <qcodex/cache/contracts.hpp>
#include <qcodex/asset_readers/model/assembly.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_asset_layout.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include "models.hpp"
#include <qcodex/serialization/cbor.hpp>
#include <qcodex/serialization/json.hpp>
#include <cmath>
#include "dependencies.hpp"
#include "content_lease.hpp"
#include "material_reader.hpp"
#include "model_physics.hpp"
#include "types.hpp"
#include "../native/model_geometry.hpp"
#include "../native/packed_geometry.hpp"
#include "../native/model_skeleton.hpp"
#include "../native/animation_curve.hpp"
#include "../native/serialization/structured_model_auxiliary.hpp"
#include "../native/serialization/structured_layouts.hpp"
#include "../native/blend_shapes.hpp"
#include "../native/xanim.hpp"
#include "../native/model_export.hpp"
#include "../native/material_record.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <format>
#include <chrono>
#include <iostream>
#include <syncstream>
#include <set>
namespace qcodex::asset_readers::ff24::catalog_detail {
    namespace assembly = ::qcodex::asset_readers::model;
    /// @brief 独立 XModelSurfs 的原生80B头；不合成其所属模型字段。
    struct SurfaceSetSnapshot {
        native::Bytes header;
    };
    /// @brief 一次实际模型读取的分步计时和读取计数，沿用观察日志 schema。
    struct ModelReadObservation {
        std::string schema = "qcodex.model-read-observation/1";
        std::string asset;
        std::uint32_t lod = 0;
        double source_ms = 0, geometry_ms = 0;
        std::uint64_t geometry_stream_reads = 0, geometry_stream_bytes = 0;
        double geometry_stream_ms = 0;
        std::uint64_t dependency_loads = 0, dependency_reused = 0;
        double dependency_query_ms = 0, dependency_load_ms = 0, appearance_ms = 0, verification_ms = 0, total_ms = 0;
    };
    /// @brief ff24.reference-material-request/1 的两个明确请求值，不携带原生 row 或帧字节。
    struct ReferenceMaterialRequest {
        std::string scope, screen_materials;
    };
    /// @brief v2 独立声明不请求外部逐绘制材质替换；不把旧屏幕请求解释为该授权。
    struct SourceLocalMaterialRequest {
        std::string scope, screen_materials, external_materials;
    };
    /// @brief v3 单独请求原生无实例参考材质标量；不携带或生成运行期 row 字节。
    struct UninstancedMaterialRequest {
        std::string scope, screen_materials, external_materials, instance_materials;
    };
    /// @brief v4 独立携带调用方明确指定的 shader-time 秒值，不读取或模拟原生当前时钟。
    struct WorkbenchMaterialRequest {
        std::string scope, screen_materials, external_materials, instance_materials;
        float material_time = 0;
    };
    /// @brief v5 单独请求已证的第二 UV / 法线缺流分支，不携带原生流发布状态。
    struct SecondaryVertexMaterialRequest {
        std::string scope, screen_materials, external_materials, instance_materials;
        float material_time = 0;
        std::string secondary_vertex_materials;
    };
    /// @brief v6 为实际武器参考单独请求已证的初始 +4 flags，不升级旧 height 标量合同。
    struct InitialFlagsMaterialRequest {
        std::string scope, screen_materials, external_materials, instance_materials;
        float material_time = 0;
        std::string secondary_vertex_materials, instance_material_flags;
    };
    namespace {
        using namespace native::model_geometry;
        using Bytes = native::Bytes;
        using Memory = native::serialization::Memory;
        using Clock = std::chrono::steady_clock;
        /** @brief 严格解码实际模型请求的独立材质策略；不从旧版本或其它策略补充授权。
         * @note native_fields 不创建上下文；原生 row、默认字节及帧服务均不由此函数生成。
         */
        bool reference_material_policies(const asset::ModelReadOptions &options,
            std::optional<std::string> &screen_material,
            std::optional<std::string> &external_material,
            std::optional<std::string> &instance_material,
            std::optional<float> &material_time,
            std::optional<std::string> &secondary_vertex_material,
            std::optional<std::string> &instance_material_flags,
            diagnostics::Failure &failure) {
            screen_material.reset();
            external_material.reset();
            instance_material.reset();
            material_time.reset();
            secondary_vertex_material.reset();
            instance_material_flags.reset();
            if (options.native_fields || !options.reference_material_request) {
                return true;
            }
            const auto &payload = *options.reference_material_request;
            if (!options.authored_reference_materials || payload.provider_id != "native" ||
                payload.format != "ff24.reference-material-request" ||
                (payload.version != 1 && payload.version != 2 && payload.version != 3 && payload.version != 4 &&
                    payload.version != 5 && payload.version != 6)) {
                failure = {"invalid_arguments", "Unsupported FF24 reference material request"};
                return false;
            }
            constexpr glz::opts read_options{.format = glz::CBOR,
                .error_on_unknown_keys = true,
                .skip_null_members = false,
                .error_on_missing_keys = true};
            if (payload.version == 1) {
                ReferenceMaterialRequest request;
                const auto error = glz::read<read_options>(request, payload.bytes);
                if (error) {
                    failure = {"invalid_content", glz::format_error(error, payload.bytes)};
                    return false;
                }
                if (error.count != payload.bytes.size() || request.scope != "source_local" ||
                    request.screen_materials != "no_external_screen_materials") {
                    failure = {"invalid_arguments", "Invalid FF24 source-local screen material request"};
                    return false;
                }
                screen_material = "source_local_no_external_screen_materials";
                return true;
            }
            if (payload.version == 2) {
                SourceLocalMaterialRequest request;
                const auto error = glz::read<read_options>(request, payload.bytes);
                if (error) {
                    failure = {"invalid_content", glz::format_error(error, payload.bytes)};
                    return false;
                }
                if (error.count != payload.bytes.size() || request.scope != "source_local" ||
                    request.screen_materials != "no_external_screen_materials" ||
                    request.external_materials != "authored_no_external_material_overrides") {
                    failure = {"invalid_arguments", "Invalid FF24 source-local external material request"};
                    return false;
                }
                screen_material = "source_local_no_external_screen_materials";
                external_material = "authored_no_external_material_overrides";
                return true;
            }
            if (payload.version == 6) {
                InitialFlagsMaterialRequest request;
                const auto error = glz::read<read_options>(request, payload.bytes);
                if (error) {
                    failure = {"invalid_content", glz::format_error(error, payload.bytes)};
                    return false;
                }
                if (error.count != payload.bytes.size() || !options.reference_vertex_material_defaults ||
                    request.scope != "source_local" || request.screen_materials != "no_external_screen_materials" ||
                    request.external_materials != "authored_no_external_material_overrides" ||
                    request.instance_materials != "native_uninstanced_reference_defaults" ||
                    !std::isfinite(request.material_time) ||
                    request.secondary_vertex_materials != "source_absent_secondary_uv_frame_default" ||
                    request.instance_material_flags != "ff24.qcodex.source9-initial-flags-reference/1") {
                    failure = {"invalid_arguments", "Invalid FF24 initial material flags reference request"};
                    return false;
                }
                screen_material = "source_local_no_external_screen_materials";
                external_material = "authored_no_external_material_overrides";
                instance_material = "native_uninstanced_reference_defaults";
                material_time = request.material_time;
                secondary_vertex_material = request.secondary_vertex_materials;
                instance_material_flags = request.instance_material_flags;
                return true;
            }
            if (payload.version == 5) {
                SecondaryVertexMaterialRequest request;
                const auto error = glz::read<read_options>(request, payload.bytes);
                if (error) {
                    failure = {"invalid_content", glz::format_error(error, payload.bytes)};
                    return false;
                }
                if (error.count != payload.bytes.size() || !options.reference_vertex_material_defaults ||
                    request.scope != "source_local" || request.screen_materials != "no_external_screen_materials" ||
                    request.external_materials != "authored_no_external_material_overrides" ||
                    request.instance_materials != "native_uninstanced_reference_defaults" ||
                    !std::isfinite(request.material_time) ||
                    request.secondary_vertex_materials != "source_absent_secondary_uv_frame_default") {
                    failure = {"invalid_arguments", "Invalid FF24 secondary vertex reference request"};
                    return false;
                }
                screen_material = "source_local_no_external_screen_materials";
                external_material = "authored_no_external_material_overrides";
                instance_material = "native_uninstanced_reference_defaults";
                material_time = request.material_time;
                secondary_vertex_material = request.secondary_vertex_materials;
                return true;
            }
            if (payload.version == 4) {
                WorkbenchMaterialRequest request;
                const auto error = glz::read<read_options>(request, payload.bytes);
                if (error) {
                    failure = {"invalid_content", glz::format_error(error, payload.bytes)};
                    return false;
                }
                if (error.count != payload.bytes.size() || request.scope != "source_local" ||
                    request.screen_materials != "no_external_screen_materials" ||
                    request.external_materials != "authored_no_external_material_overrides" ||
                    request.instance_materials != "native_uninstanced_reference_defaults" ||
                    !std::isfinite(request.material_time)) {
                    failure = {"invalid_arguments", "Invalid FF24 explicit workbench material request"};
                    return false;
                }
                screen_material = "source_local_no_external_screen_materials";
                external_material = "authored_no_external_material_overrides";
                instance_material = "native_uninstanced_reference_defaults";
                material_time = request.material_time;
                return true;
            }
            UninstancedMaterialRequest request;
            const auto error = glz::read<read_options>(request, payload.bytes);
            if (error) {
                failure = {"invalid_content", glz::format_error(error, payload.bytes)};
                return false;
            }
            if (error.count != payload.bytes.size() || request.scope != "source_local" ||
                request.screen_materials != "no_external_screen_materials" ||
                request.external_materials != "authored_no_external_material_overrides" ||
                request.instance_materials != "native_uninstanced_reference_defaults") {
                failure = {"invalid_arguments", "Invalid FF24 uninstanced reference material request"};
                return false;
            }
            screen_material = "source_local_no_external_screen_materials";
            external_material = "authored_no_external_material_overrides";
            instance_material = "native_uninstanced_reference_defaults";
            return true;
        }
        bool model_payload(const ModelSnapshot &snapshot,
            asset::ProviderPayload &output,
            diagnostics::Failure &failure,
            bool authored_reference_materials,
            bool reference_vertex_material_defaults,
            const std::optional<std::string> &screen_material,
            const std::optional<std::string> &external_material,
            const std::optional<std::string> &instance_material,
            const std::optional<float> &material_time,
            const std::optional<std::string> &secondary_vertex_material,
            const std::optional<std::string> &instance_material_flags) {
            Bytes wire;
            const auto reference = authored_reference_materials || reference_vertex_material_defaults;
            const auto error = reference
                ? glz::write_cbor(ReferenceModelSnapshot{snapshot,
                                      authored_reference_materials ? "authored_no_instance_overrides" : "unscoped",
                                      reference_vertex_material_defaults
                                          ? std::optional<std::string>{"source_absent_colour_default"}
                                          : std::nullopt,
                                      screen_material,
                                      external_material,
                                      instance_material,
                                      material_time,
                                      secondary_vertex_material,
                                      instance_material_flags},
                      wire)
                : glz::write_cbor(snapshot, wire);
            if (error) {
                failure = diagnostics::Failure{"invalid_content", glz::format_error(error, wire)};
                return false;
            }
            output = {"native", "ff24.model", reference ? 2u : 1u, std::move(wire)};
            return true;
        }
        std::optional<BlendShapeSnapshot> blend_shape_snapshot(const native::ModelBlendShapes &source) {
            if (!source.present) {
                return {};
            }
            return BlendShapeSnapshot{source.header, source.identifier_bytes, source.mapping_bytes};
        }
        std::optional<ScalarChannelSnapshot> scalar_channel_snapshot(const native::ModelScalarChannels &source) {
            if (!source.present) {
                return {};
            }
            return ScalarChannelSnapshot{source.header,
                source.identifier_bytes,
                source.value_bytes,
                source.matrix_bytes,
                source.identifiers_present,
                source.values_present,
                source.matrix_present};
        }
        double milliseconds(Clock::time_point from) {
            return std::chrono::duration<double, std::milli>(Clock::now() - from).count();
        }
        struct ModelReadMetrics {
            std::uint64_t stream_reads = 0, stream_bytes = 0;
            double stream_ms = 0;
        };
        struct DecodedModel {
            asset::ModelGeometry model;
            ResolvedRecord record;
            ModelReadMetrics metrics;
        };
        /** @brief 解析已登记类型的原生引用；外部占位只沿完整原键查询目录。 */
        bool auxiliary_record(const ResolvedRecord &owner,
            std::size_t slot,
            std::uint32_t kind,
            Dependencies &dependencies,
            std::optional<ResolvedRecord> &output,
            diagnostics::Failure &failure) {
            std::optional<std::size_t> local;
            const auto &layout = owner.source->records.root_layout(kind);
            if (!owner.source->records.resolve_asset(slot, kind, layout.size, local, failure)) {
                return false;
            }
            if (!local) {
                output.reset();
                return true;
            }
            native::ByteSpan header;
            std::uint64_t key;
            if (!owner.source->records.bytes(*local, layout.size, header, failure) ||
                !native::u64(header, layout.key_offset.value_or(0), key, failure)) {
                return false;
            }
            ResolvedRecord result{owner.source, *local};
            if ((key >> 63) && !dependencies.resolve(kind, key, result, failure)) {
                return false;
            }
            output = std::move(result);
            return true;
        }

        /** @brief 只投影 structured_models 的 typed 槽，不依赖几何、程序或图像准备。 */
        struct ModelReferences {
            struct Declaration {
                std::string field;
                std::uint32_t kind = 0;
                std::optional<std::uint64_t> key;
                std::optional<std::size_t> target;
                std::string diagnostic;
            };
            const Memory &memory;
            diagnostics::Failure &failure;
            std::stop_token stop;
            std::vector<Declaration> declarations;

            bool add(std::size_t slot, std::uint32_t kind, std::string field) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::optional<std::size_t> target;
                const auto &type = memory.root_layout(kind);
                if (!memory.resolve_asset(slot, kind, type.size, target, failure)) {
                    failure.message = localization::Text("FF24 model " + field + ": ") + failure.message;
                    return false;
                }
                if (!target) {
                    return true;
                }
                auto key = type.fixed_key.value_or(0);
                native::ByteSpan bytes;
                if (type.key_offset &&
                    (!memory.bytes(*target, type.size, bytes, failure) ||
                        !native::u64(bytes, *type.key_offset, key, failure))) {
                    return false;
                }
                declarations.push_back({std::move(field), kind, key, target, {}});
                return true;
            }

            /** @brief 缺失的非空数组保存为声明诊断；空的可选单记录不产生虚构子资产。 */
            bool array(std::size_t slot,
                std::size_t count,
                std::size_t stride,
                std::uint32_t kind,
                std::string_view field,
                std::optional<std::size_t> &output) {
                if (count > 100000 || declarations.size() + count > 100000) {
                    failure = {"resource_limit", "FF24 model reference declarations exceed 100000 slots"};
                    return false;
                }
                if (!memory.resolve(slot, count * stride, output, failure)) {
                    return false;
                }
                if (count && !output) {
                    declarations.push_back({std::string(field),
                        kind,
                        {},
                        {},
                        std::format("missing_dependency: Declared FF24 model array is absent ({} rows)", count)});
                }
                return true;
            }

            bool collect(std::size_t header, std::uint32_t kind, std::uint64_t key) {
                if (key >> 63) {
                    declarations.push_back({"registered_key", kind, key, header, {}});
                    return true;
                }
                if (kind == 8) {
                    return true;
                }
                const auto &layouts = memory.model_layouts();
                const auto &layout = layouts.model;
                const auto &lod_layout = layouts.lod;
                const auto &skeletal = layouts.skeletal;
                const auto &collision = memory.physics_asset_layouts().model_collision;
                const auto &image_row = memory.configuration_record("ModelImageRecord");
                const auto &image = *image_row.child("image");
                const auto &material_table = memory.configuration_record("ModelMaterialRows");
                const auto &material_array = *material_table.child("rows");
                const auto &material_row = *material_array.element;
                const auto &material = *material_row.child("material");
                const auto &decal_mask = *material_row.child("decal_mask");
                const auto field_path = [&](std::string_view field) {
                    return std::format("XModel+0x{:x}", layout.at(field));
                };
                native::ByteSpan model;
                std::uint16_t material_count, image_count;
                if (!memory.bytes(header, layout.size, model, failure) ||
                    !u16(model, layout.count_at("materials"), material_count, failure) ||
                    !u16(model, layout.count_at("image_records"), image_count, failure) ||
                    !add(header + layout.at("scriptable"),
                        *layouts.model_child("scriptable").kind,
                        field_path("scriptable")) ||
                    !add(header + layout.at("material_animation"),
                        *layouts.model_child("material_animation").kind,
                        field_path("material_animation"))) {
                    return false;
                }
                std::optional<std::size_t> skeleton, physics, materials, lods, images, material_rows;
                const auto lod_count = model[layout.count_at("lods")];
                if (!memory.resolve(header + layout.at("skeleton"), skeletal.size, skeleton, failure) ||
                    !memory.resolve(header + layout.at("physics"), collision.record.size, physics, failure) ||
                    !array(header + layout.at("materials"),
                        material_count,
                        layouts.model_child("materials").stride,
                        *layouts.model_child("materials").kind,
                        field_path("materials"),
                        materials) ||
                    !array(header + layout.at("lods"),
                        lod_count,
                        lod_layout.size,
                        layouts.lod_surface_kind,
                        field_path("lods"),
                        lods) ||
                    !array(header + layout.at("image_records"),
                        image_count,
                        image_row.layout.size,
                        image.kind,
                        field_path("image_records"),
                        images) ||
                    !memory.resolve(
                        header + layout.at("material_rows"), material_table.layout.size, material_rows, failure)) {
                    return false;
                }
                if (skeleton &&
                    (!add(*skeleton + skeletal.at("record_28"),
                         *layouts.skeleton_child("record_28").kind,
                         std::format("{}.skeletal{}+0x{:x}",
                             field_path("skeleton"),
                             skeletal.size,
                             skeletal.at("record_28"))) ||
                        !add(*skeleton + skeletal.at("record_30"),
                            *layouts.skeleton_child("record_30").kind,
                            std::format("{}.skeletal{}+0x{:x}",
                                field_path("skeleton"),
                                skeletal.size,
                                skeletal.at("record_30"))))) {
                    return false;
                }
                if (physics) {
                    native::ByteSpan fields;
                    if (!memory.bytes(*physics, collision.record.size, fields, failure)) {
                        return false;
                    }
                    const auto physics_path = [&](std::size_t offset) {
                        return std::format("{}.physics{}+0x{:x}", field_path("physics"), collision.record.size, offset);
                    };
                    const auto selector = fields[collision.record.at("selector")];
                    const auto source_slot = collision.record.at("source");
                    if (!add(*physics + source_slot,
                            collision.source_kind(selector),
                            std::format("{};selector={}", physics_path(source_slot), selector))) {
                        return false;
                    }
                    for (std::size_t index = 0; index < collision.references.size(); ++index) {
                        const auto name =
                            iw_fastfile::model_collision_children[iw_fastfile::model_collision_first_reference + index];
                        const auto slot = collision.record.at(name);
                        if (!add(*physics + slot, collision.references[index], physics_path(slot))) {
                            return false;
                        }
                    }
                    std::optional<std::size_t> cloth;
                    const auto count = fields[collision.record.count_at("dependencies")];
                    const auto slot = collision.record.at("dependencies");
                    const auto path = physics_path(slot);
                    if (!array(*physics + slot,
                            count,
                            collision.dependency.size,
                            collision.dependency_kind,
                            path,
                            cloth)) {
                        return false;
                    }
                    if (cloth) {
                        for (std::size_t index = 0; index < count; ++index) {
                            if (!add(*cloth + index * collision.dependency.size + collision.dependency.at("asset"),
                                    collision.dependency_kind,
                                    std::format("{}[{}]", path, index))) {
                                return false;
                            }
                        }
                    }
                }
                if (materials) {
                    for (std::size_t index = 0; index < material_count; ++index) {
                        if (!add(*materials + index * 8, 11, std::format("{}[{}]", field_path("materials"), index))) {
                            return false;
                        }
                    }
                }
                if (lods) {
                    for (std::size_t index = 0; index < lod_count; ++index) {
                        const auto slot = lod_layout.at("surface_set");
                        if (!add(*lods + index * lod_layout.size + slot,
                                8,
                                std::format("{}[{}]+0x{:x}", field_path("lods"), index, slot))) {
                            return false;
                        }
                    }
                }
                if (images) {
                    for (std::size_t index = 0; index < image_count; ++index) {
                        if (!add(*images + index * image_row.layout.size + image.offset,
                                image.kind,
                                std::format("{}[{}]+0x{:x}", field_path("image_records"), index, image.offset))) {
                            return false;
                        }
                    }
                }
                if (material_rows) {
                    native::ByteSpan fields;
                    std::uint32_t count;
                    std::optional<std::size_t> rows;
                    const auto path = std::format("{}.rows", field_path("material_rows"));
                    if (!memory.bytes(*material_rows, material_table.layout.size, fields, failure) ||
                        !native::u32(fields, material_array.count_offset, count, failure) ||
                        !array(*material_rows + material_array.offset,
                            count,
                            material_array.stride,
                            material.kind,
                            path,
                            rows)) {
                        return false;
                    }
                    if (rows) {
                        for (std::size_t index = 0; index < count; ++index) {
                            const auto row = *rows + index * material_array.stride;
                            if (!add(row + material.offset,
                                    material.kind,
                                    std::format("{}[{}]+0x{:x}", path, index, material.offset)) ||
                                !add(row + decal_mask.offset,
                                    decal_mask.kind,
                                    std::format("{}[{}]+0x{:x}", path, index, decal_mask.offset))) {
                                return false;
                            }
                        }
                    }
                }
                return true;
            }
        };

        /** @brief 冻结目录只用于匹配声明身份；本地拥有指针不借用其它来源同键记录。 */
        bool prepare_model_references(const LoadedSource &loaded,
            const asset::AssetRef &root,
            std::size_t header,
            const catalog::IReferences &catalog,
            asset::ReferenceDiscovery &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            Occurrence selected;
            if (!occurrence(root, selected, failure)) {
                return false;
            }
            ModelReferences references{loaded.records, failure, stop, {}};
            if (!references.collect(header, selected.kind, selected.key)) {
                return false;
            }
            asset::ReferenceDiscovery graph;
            graph.reader = root.reader_revision;
            graph.part = "native_model";
            graph.coverage =
                "Original typed model declarations across all LODs and material slots, skeletal auxiliary records, physics/cloth, images and auxiliary material rows. Owned records match the same source and original header position; reference-only records retain all registered real candidates. Geometry, deformation execution, material/image preparation and runtime selection are not required or implied. XModelSurfs has no typed child asset declarations in its verified layout.";
            graph.nodes.push_back(
                {root.asset_id, root.native_key.value_or(""), "root", root.type_id, {}, {root.ordinal}, root});
            std::set<std::string> nodes{root.asset_id};
            ReferenceCandidates index(loaded, root, catalog, stop);
            for (const auto &reference : references.declarations) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const bool placeholder = reference.key && (*reference.key >> 63);
                std::vector<const catalog::CatalogEntry *> candidates;
                if (reference.key &&
                    !index.find(reference.kind, *reference.key, reference.target, candidates, failure)) {
                    return false;
                }
                std::string resolution = placeholder ? "reference-only" : "owned";
                std::string reason = reference.diagnostic;
                if (candidates.empty()) {
                    resolution = reference.key && !placeholder ? "owned-local-unregistered" : "missing_dependency";
                    if (reason.empty()) {
                        reason = placeholder ? "missing_dependency: No registered real body matches the declared key"
                                             : "Owned source record is not registered as a separate catalog member";
                    }
                    const auto id = "ff24:model:" + root.asset_id + ":" + reference.field;
                    graph.nodes.push_back({id,
                        reference.key ? std::format("0x{:016x}", *reference.key) : "absent declared array",
                        std::string(types[reference.kind].name),
                        std::format("native:24:{:08x}", reference.kind),
                        reason,
                        {},
                        {}});
                    graph.edges.push_back({root.asset_id,
                        id,
                        reference.field,
                        std::format("typed{};resolution={};{}", reference.kind, resolution, reason)});
                } else {
                    if (placeholder && candidates.size() > 1) {
                        resolution = "ambiguous_dependency";
                        reason = "Multiple real sources retained; no dependency source is selected";
                    }
                    for (const auto *candidate : candidates) {
                        const auto &ref = candidate->ref;
                        if (nodes.insert(ref.asset_id).second) {
                            graph.nodes.push_back({ref.asset_id,
                                candidate->name,
                                std::string(types[reference.kind].name),
                                ref.type_id,
                                reason.empty() ? std::nullopt : std::optional<localization::Text>{reason},
                                {ref.ordinal},
                                ref});
                        }
                        graph.edges.push_back({root.asset_id,
                            ref.asset_id,
                            reference.field,
                            std::format("typed{};asset_key=0x{:016x};resolution={};candidate_count={}",
                                reference.kind,
                                *reference.key,
                                resolution,
                                candidates.size())});
                    }
                }
                if (graph.nodes.size() > 100000 || graph.edges.size() > 200000) {
                    failure = {"resource_limit", "FF24 model reference graph exceeds node or edge limits"};
                    return false;
                }
            }
            std::ranges::sort(graph.edges);
            graph.edges.erase(std::unique(graph.edges.begin(), graph.edges.end()), graph.edges.end());
            output = std::move(graph);
            return true;
        }

        /** @brief 读取模型原生102/103/106/110引用和完整原始数组，不执行骨骼或顶点程序。 */
        bool read_skeleton_auxiliary(const ResolvedRecord &model,
            asset::SkeletonData &skeleton,
            Dependencies &dependencies,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            native::ReferenceSkeletonSnapshot snapshot;
            if (!native::decode_reference_skeleton(skeleton.payload.bytes, snapshot, failure)) {
                return false;
            }
            const auto &layouts = model.source->records.model_layouts();
            std::optional<std::size_t> nested;
            if (!model.source->records.resolve(
                    model.header + layouts.model.at("skeleton"), layouts.skeletal.size, nested, failure)) {
                return false;
            }
            if (!nested) {
                failure = {"invalid_content", "FF24 skeleton declaration disappeared during deformation inspection"};
                return false;
            }
            for (const auto [offset, kind] : {std::pair{layouts.skeletal.at("record_28"), 102u},
                     std::pair{layouts.skeletal.at("record_30"), 103u}}) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::optional<ResolvedRecord> auxiliary;
                if (!auxiliary_record(model, *nested + offset, kind, dependencies, auxiliary, failure)) {
                    return false;
                }
                if (!auxiliary) {
                    continue;
                }
                const auto &memory = auxiliary->source->records;
                native::AuxiliaryBoneSnapshot saved;
                if (kind == 102) {
                    native::ProceduralBones program;
                    if (!native::read_procedural_bones(memory, auxiliary->header, program, failure, stop, &saved)) {
                        return false;
                    }
                } else {
                    if (!native::read_dynamic_bone_source(memory, auxiliary->header, saved, failure)) {
                        return false;
                    }
                    const auto &rows = *memory.root_layout(kind).structured->child("rows");
                    const auto &curve_slots = native::serialization::dynamic_bone_curve_slots;
                    const auto row_count = saved.arrays.front().size() / rows.stride;
                    std::optional<std::size_t> dynamic_rows;
                    if (!memory.resolve(
                            auxiliary->header + rows.offset, saved.arrays.front().size(), dynamic_rows, failure)) {
                        return false;
                    }
                    if (row_count && !dynamic_rows) {
                        failure = {"invalid_content", "FF24 dynamic bone array does not match its declared count"};
                        return false;
                    }
                    for (std::uint32_t row = 0; row < row_count; ++row) {
                        for (std::uint32_t axis = 0; axis < std::size(curve_slots); ++axis) {
                            if (stop.stop_requested()) {
                                failure = diagnostics::cancellation_failure();
                                return false;
                            }
                            const auto &field = *rows.element->child(curve_slots[axis]);
                            const auto slot = *dynamic_rows + std::size_t(row) * rows.stride + field.offset;
                            std::optional<ResolvedRecord> curve;
                            if (!auxiliary_record(*auxiliary, slot, field.kind, dependencies, curve, failure)) {
                                return false;
                            }
                            if (!curve) {
                                continue;
                            }
                            const auto &curve_memory = curve->source->records;
                            const auto &type = curve_memory.root_layout(field.kind);
                            native::AnimationCurveSource curve_view;
                            std::uint64_t curve_key;
                            native::ByteSpan curve_header;
                            if (!curve_memory.bytes(curve->header, type.size, curve_header, failure) ||
                                !native::u64(curve_header, type.key_offset.value_or(0), curve_key, failure)) {
                                return false;
                            }
                            const auto curve_id = std::format("{:016x}", curve_key);
                            if (!saved.curve_references) {
                                saved.curve_references.emplace();
                            }
                            saved.curve_references->push_back({row, axis, curve_id});
                            if (std::ranges::any_of(snapshot.auxiliary, [&](const auto &value) {
                                return value.kind == field.kind && value.key == curve_id;
                            })) {
                                continue;
                            }
                            native::AuxiliaryBoneSnapshot curve_source;
                            curve_source.kind = field.kind;
                            curve_source.key = curve_id;
                            if (!native::read_animation_curve_source(
                                    curve_memory, curve->header, curve_view, failure)) {
                                if (failure.code == "invalid_animation_curve") {
                                    failure = {
                                        "invalid_content", "FF24 dynamics noise curve has a negative point count"};
                                }
                                return false;
                            }
                            curve_source.header.assign(curve_view.header.begin(), curve_view.header.end());
                            curve_source.arrays.emplace_back(curve_view.points.begin(), curve_view.points.end());
                            snapshot.auxiliary.push_back(std::move(curve_source));
                        }
                    }
                }
                snapshot.auxiliary.push_back(std::move(saved));
            }
            const auto &collision = model.source->records.physics_asset_layouts().model_collision;
            std::optional<std::size_t> physics;
            if (!model.source->records.resolve(
                    model.header + layouts.model.at("physics"), collision.record.size, physics, failure)) {
                return false;
            }
            if (physics) {
                native::ByteSpan physics_header;
                if (!model.source->records.bytes(*physics, collision.record.size, physics_header, failure)) {
                    return false;
                }
                const auto cloth_count = std::size_t(physics_header[collision.record.count_at("dependencies")]);
                std::optional<std::size_t> cloth_slots;
                if (!model.source->records.resolve(*physics + collision.record.at("dependencies"),
                        cloth_count * collision.dependency.size,
                        cloth_slots,
                        failure)) {
                    return false;
                }
                if (cloth_count && !cloth_slots) {
                    failure = {"missing_dependency", "FF24 model physics declares an absent cloth reference array"};
                    return false;
                }
                for (std::size_t index = 0; index < cloth_count; ++index) {
                    std::optional<ResolvedRecord> cloth;
                    const auto slot =
                        *cloth_slots + index * collision.dependency.size + collision.dependency.at("asset");
                    if (!auxiliary_record(model, slot, collision.dependency_kind, dependencies, cloth, failure)) {
                        return false;
                    }
                    if (!cloth) {
                        continue;
                    }
                    native::AuxiliaryBoneSnapshot saved;
                    if (!native::read_cloth_source(cloth->source->records, cloth->header, saved, failure, stop)) {
                        return false;
                    }
                    snapshot.auxiliary.push_back(std::move(saved));
                }
            }
            std::string wire;
            if (const auto error = glz::write_cbor(snapshot, wire)) {
                failure = {"invalid_content", glz::format_error(error, wire)};
                return false;
            }
            skeleton.payload.bytes.assign(wire.begin(), wire.end());
            return true;
        }
        /** @brief XModel 与独立 XModelSurfs 共用的几何、流范围及原始成员读取链。 */
        bool read_surfaces(std::shared_ptr<const LoadedSource> surface_set_source,
            std::size_t surface_set_header_offset,
            Dependencies &dependencies,
            std::shared_ptr<native::Streams> &streams,
            const source::SourceContext &installation,
            const compression::Oodle &decoder,
            asset::ModelGeometry &result,
            ModelReadMetrics &metrics,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            bool retain_packed_positions = false,
            bool retain_packed_frames = false,
            bool read_subdivision_geometry = false) {
            const auto &lod = result.lods.at(result.selected_lod);
            const auto *layout = &surface_set_source->records.model_layouts().surface_set;
            qcodex::asset_readers::ff24::native::ByteSpan surface_set_header_bytes;
            if (!surface_set_source->records.bytes(
                    surface_set_header_offset, layout->size, surface_set_header_bytes, operation_failure)) {
                return false;
            }
            std::uint16_t surface_count;
            if (!u16(surface_set_header_bytes, layout->count_at("surfaces"), surface_count, operation_failure)) {
                return false;
            }
            if (surface_count != lod.surface_count) {
                std::uint64_t surface_set_key = 0;
                if (!surface_count &&
                    !native::u64(surface_set_header_bytes,
                        layout->at("registered_asset_key"),
                        surface_set_key,
                        operation_failure)) {
                    return false;
                }
                if (!surface_count && (surface_set_key >> 63)) {
                    qcodex::asset_readers::ff24::catalog_detail::ResolvedRecord external;
                    if (!dependencies.resolve(8, surface_set_key, external, operation_failure)) {
                        return false;
                    }
                    surface_set_source = external.source;
                    layout = &surface_set_source->records.model_layouts().surface_set;
                    surface_set_header_offset = external.header;
                    qcodex::asset_readers::ff24::native::ByteSpan surface_set_header;
                    if (!surface_set_source->records.bytes(
                            surface_set_header_offset, layout->size, surface_set_header, operation_failure)) {
                        return false;
                    }
                    surface_set_header_bytes = std::move(surface_set_header);
                    std::uint16_t resolved_surface_count;
                    if (!u16(surface_set_header_bytes,
                            layout->count_at("surfaces"),
                            resolved_surface_count,
                            operation_failure)) {
                        return false;
                    }
                    surface_count = resolved_surface_count;
                    if (surface_count != lod.surface_count) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message(
                                "message.models.iw_ff24_real_surface_count_differs_from_selected_lod")};
                        return false;
                    }
                } else {
                    operation_failure = diagnostics::Failure{"semantic_unknown",
                        qcodex::localization::message(
                            "message.models.iw_ff24_lod_declares_surfaces_referenced_record_declares",
                            {result.selected_lod, lod.surface_count, surface_count})};
                    return false;
                }
            }
            std::uint64_t surface_key;
            if (!native::u64(
                    surface_set_header_bytes, layout->at("registered_asset_key"), surface_key, operation_failure)) {
                return false;
            }
            const auto &records = surface_set_source->records;
            const auto &model_layouts = records.model_layouts();
            const auto clusters =
                native::triangle_cluster_layout(records.configuration_record("PackedTriangleCluster").layout,
                    records.configuration_record("PackedTriangleLookup").layout);
            const auto &surface_layout = model_layouts.surface;
            const auto &buffer_layout = model_layouts.buffer;
            std::optional<std::size_t> surface_array;
            if (!records.resolve(surface_set_header_offset + layout->at("surfaces"),
                    std::size_t(surface_count) * surface_layout.size,
                    surface_array,
                    operation_failure)) {
                return false;
            }
            if (!surface_array) {
                operation_failure = diagnostics::Failure{
                    "invalid_content", qcodex::localization::message("message.models.iw_ff24_surface_array_is_absent")};
                return false;
            }
            std::optional<std::size_t> shared_buffer;
            if (!records.resolve(surface_set_header_offset + layout->at("shared_buffer"),
                    buffer_layout.size,
                    shared_buffer,
                    operation_failure)) {
                return false;
            }
            result.meshes.reserve(surface_count);
            // All surface_array may refer to one complete native buffer. Reuse only within
            // this read; the source lease still verifies the complete input on return.
            std::map<std::pair<std::uint64_t, std::size_t>, native::StreamData> geometry_streams;
            std::map<std::tuple<bool, std::uint64_t, std::size_t>, std::string> buffer_digests;
            for (std::uint32_t i = 0; i < surface_count; ++i) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto surface_at = *surface_array + std::size_t(i) * surface_layout.size;
                qcodex::asset_readers::ff24::native::ByteSpan surface_header;
                if (!records.bytes(surface_at, surface_layout.size, surface_header, operation_failure)) {
                    return false;
                }
                qcodex::asset_readers::ff24::native::Bytes rigid;
                if (!native::material_array(records,
                        surface_at + surface_layout.at("rigid_groups"),
                        std::size_t(surface_header[surface_layout.count_at("rigid_groups")]) * model_layouts.rigid.size,
                        rigid,
                        operation_failure)) {
                    return false;
                }
                std::optional<std::size_t> direct;
                if (!records.resolve(surface_at + surface_layout.at("shared_buffer"),
                        buffer_layout.size,
                        direct,
                        operation_failure)) {
                    return false;
                }
                const auto buffer_info_offset = direct ? direct : shared_buffer;
                if (!buffer_info_offset) {
                    operation_failure = diagnostics::Failure{"missing_dependency",
                        qcodex::localization::message("message.models.iw_ff24_surface_has_no_meshbufferinfo")};
                    return false;
                }
                qcodex::asset_readers::ff24::native::ByteSpan buffer_info;
                if (!records.bytes(*buffer_info_offset, buffer_layout.size, buffer_info, operation_failure)) {
                    return false;
                }
                std::uint32_t buffer_size;
                if (!native::u32(buffer_info, buffer_layout.count_at("inline_data"), buffer_size, operation_failure)) {
                    return false;
                }
                if (!buffer_size || buffer_size > 512u * 1024 * 1024) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.models.iw_ff24_geometry_buffer_size_exceeds_recovered_format")};
                    return false;
                }
                native::ByteSpan geometry_buffer;
                native::model_geometry::SurfaceLocation location;
                std::uint64_t buffer_key = 0;
                const bool streamed = buffer_info[buffer_layout.at("flags")] & model_layouts.shared_external_mask;
                {
                    QCODEX_MEASURE_SCOPE(Model::GeometryIO);
                    if (streamed) {
                        qcodex::asset_readers::ff24::native::ByteSpan stream_key_bytes;
                        if (!records.bytes(surface_set_header_offset + layout->at("geometry_stream_key"),
                                8,
                                stream_key_bytes,
                                operation_failure)) {
                            return false;
                        }
                        std::uint64_t stream_key;
                        if (!native::u64(stream_key_bytes, 0, stream_key, operation_failure)) {
                            return false;
                        }
                        buffer_key = stream_key;
                        const auto identity = std::pair{buffer_key, std::size_t(buffer_size)};
                        auto found = geometry_streams.find(identity);
                        if (found == geometry_streams.end()) {
                            const auto reading = Clock::now();
                            if (!streams) {
                                qcodex::asset_readers::ff24::native::Streams opened_streams;
                                if (!native::Streams::open(
                                        installation.dependency_root, opened_streams, operation_failure, stop)) {
                                    return false;
                                }
                                streams = std::make_shared<native::Streams>(std::move(opened_streams));
                            }
                            qcodex::asset_readers::ff24::native::StreamData data;
                            if (!streams->read(buffer_key, buffer_size, decoder, data, operation_failure, stop)) {
                                return false;
                            }
                            ++metrics.stream_reads;
                            metrics.stream_bytes += data.bytes.size();
                            metrics.stream_ms += milliseconds(reading);
                            found = geometry_streams.emplace(identity, std::move(data)).first;
                        }
                        geometry_buffer = found->second.bytes;
                        location = {"local_stream", std::format("{:016x}", buffer_key), found->second.source};
                    } else {
                        std::optional<std::size_t> buffer;
                        if (!records.resolve(*buffer_info_offset + buffer_layout.at("inline_data"),
                                buffer_size,
                                buffer,
                                operation_failure)) {
                            return false;
                        }
                        if (!buffer) {
                            operation_failure = diagnostics::Failure{"missing_dependency",
                                qcodex::localization::message(
                                    "message.models.iw_ff24_resident_geometry_buffer_is_absent")};
                            return false;
                        }
                        qcodex::asset_readers::ff24::native::ByteSpan resident_bytes;
                        if (!records.bytes(*buffer, buffer_size, resident_bytes, operation_failure)) {
                            return false;
                        }
                        geometry_buffer = resident_bytes;
                        buffer_key = *buffer;
                        location = {"resident", {}, {}};
                    }
                }
                const auto digest_key = std::tuple{streamed, buffer_key, std::size_t(buffer_size)};
                auto digest = buffer_digests.find(digest_key);
                if (digest == buffer_digests.end()) {
                    std::string buffer_digest;
                    if (!crypto::sha256(std::as_bytes(geometry_buffer), buffer_digest, operation_failure, stop)) {
                        return false;
                    }
                    digest = buffer_digests.emplace(digest_key, std::move(buffer_digest)).first;
                }
                const auto bones =
                    result.skeleton ? std::optional<std::size_t>{result.skeleton->bones.size()} : std::nullopt;
                native::SurfaceBlendShapes blend_shapes;
                if (!native::read_surface_blend_shapes(records, surface_at, blend_shapes, operation_failure, stop)) {
                    return false;
                }
                native::ByteSpan subdivision;
                if (read_subdivision_geometry && (surface_header[surface_layout.at("flags")] & 0x10) &&
                    surface_header[surface_layout.count_at("subdivision")] == 1) {
                    std::optional<std::size_t> at;
                    if (!records.resolve(surface_at + surface_layout.at("subdivision"),
                            model_layouts.subdivision.size,
                            at,
                            operation_failure) ||
                        (at && !records.bytes(*at, model_layouts.subdivision.size, subdivision, operation_failure))) {
                        return false;
                    }
                }
                asset::MeshData decoded_surface;
                if (!decode_surface(surface_header,
                        model_layouts,
                        clusters,
                        geometry_buffer,
                        rigid,
                        bones,
                        buffer_info,
                        surface_key,
                        location,
                        digest->second,
                        i,
                        lod.surface_start + i,
                        decoded_surface,
                        operation_failure,
                        stop,
                        &blend_shapes,
                        retain_packed_positions,
                        retain_packed_frames,
                        subdivision)) {
                    return false;
                }
                if (!assembly::append_surface(result, std::move(decoded_surface), i, operation_failure)) {
                    return false;
                }
            }
            return true;
        }
        bool read_model(std::shared_ptr<const LoadedSource> source,
            std::size_t model_offset,
            std::uint32_t selected_lod,
            Dependencies &dependencies,
            std::shared_ptr<native::Streams> &streams,
            const source::SourceContext &installation,
            const compression::Oodle &decoder,
            DecodedModel &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            bool declaration_only = false,
            bool authored_reference_materials = false,
            bool reference_vertex_material_defaults = false,
            const std::optional<std::string> &screen_material = std::nullopt,
            const std::optional<std::string> &external_material = std::nullopt,
            const std::optional<std::string> &instance_material = std::nullopt,
            const std::optional<float> &material_time = std::nullopt,
            const std::optional<std::string> &secondary_vertex_material = std::nullopt,
            const std::optional<std::string> &instance_material_flags = std::nullopt,
            bool retain_packed_positions = false,
            bool retain_packed_frames = false) {
            QCODEX_MEASURE_SCOPE(Model::Assemble);
            native::ByteSpan key_bytes;
            if (!source->records.bytes(model_offset, 8, key_bytes, operation_failure)) {
                return false;
            }
            std::uint64_t logical_key;
            if (!native::u64(key_bytes, 0, logical_key, operation_failure)) {
                return false;
            }
            if (logical_key >> 63) {
                ResolvedRecord resolved;
                if (!dependencies.resolve(9, logical_key, resolved, operation_failure)) {
                    return false;
                }
                return read_model(resolved.source,
                    resolved.header,
                    selected_lod,
                    dependencies,
                    streams,
                    installation,
                    decoder,
                    operation_output,
                    operation_failure,
                    stop,
                    declaration_only,
                    authored_reference_materials,
                    reference_vertex_material_defaults,
                    screen_material,
                    external_material,
                    instance_material,
                    material_time,
                    secondary_vertex_material,
                    instance_material_flags,
                    retain_packed_positions,
                    retain_packed_frames);
            }
            const auto &memory = source->records;
            const auto &layouts = memory.model_layouts();
            const auto &layout = layouts.model;
            const auto &lod_layout = layouts.lod;
            qcodex::asset_readers::ff24::native::ByteSpan model_header;
            if (!memory.bytes(model_offset, layout.size, model_header, operation_failure)) {
                return false;
            }
            std::uint16_t material_count;
            if (!u16(model_header, layout.count_at("materials"), material_count, operation_failure)) {
                return false;
            }
            const auto lod_count = std::size_t(model_header[layout.count_at("lods")]);
            if (lod_count > 16 || (lod_count && selected_lod >= lod_count) || (!lod_count && selected_lod)) {
                operation_failure = diagnostics::Failure{"geometry_unavailable",
                    qcodex::localization::message("message.models.iw_ff24_model_has_no_requested_lod")};
                return false;
            }
            asset::ModelGeometry result;
            // Native CoD coordinates are inches; see docs/preview-capture.md (source scale).
            result.source_units_per_meter = 1.f / .0254f;
            result.logical_key = std::format("{:016x}", logical_key);
            if (!native::material_name(memory, model_offset + layout.at("name"), result.name, operation_failure)) {
                return false;
            }
            result.selected_lod = selected_lod;
            native::ModelBlendShapes blend_shapes;
            native::ModelScalarChannels scalar_channels;
            if (!declaration_only &&
                (!native::read_model_blend_shapes(memory, model_offset, blend_shapes, operation_failure, stop) ||
                    !native::read_model_scalar_channels(
                        memory, model_offset, scalar_channels, operation_failure, stop))) {
                return false;
            }
            if (!material_count) {
                result.selected_lod = 0;
                if (declaration_only) {
                    for (std::uint32_t i = 0; i < std::max(lod_count, std::size_t(1)); ++i) {
                        result.lods.push_back({i, 0, 0, "no_geometry_declared"});
                    }
                    operation_output = {std::move(result), {std::move(source), model_offset}, {}};
                    return true;
                }
                std::optional<asset::SkeletonData> skeleton_data;
                if (!native::model_skeleton(memory, model_offset, skeleton_data, operation_failure, stop)) {
                    return false;
                }
                result.skeleton = std::move(skeleton_data);
                if (result.skeleton &&
                    !read_skeleton_auxiliary(
                        {source, model_offset}, *result.skeleton, dependencies, operation_failure, stop)) {
                    return false;
                }
                if (!bind_reference(result, operation_failure, stop)) {
                    return false;
                }
                for (std::uint32_t i = 0; i < std::max(lod_count, std::size_t(1)); ++i) {
                    result.lods.push_back({i, 0, 0, "no_geometry_declared"});
                }
                if (!model_payload({Bytes(model_header.begin(), model_header.end()),
                                       {},
                                       std::nullopt,
                                       blend_shape_snapshot(blend_shapes),
                                       scalar_channel_snapshot(scalar_channels)},
                        result.payload,
                        operation_failure,
                        authored_reference_materials,
                        reference_vertex_material_defaults,
                        screen_material,
                        external_material,
                        instance_material,
                        material_time,
                        secondary_vertex_material,
                        instance_material_flags)) {
                    return false;
                }
                DecodedModel decoded;
                if (!assembly::publish(std::move(result), true, decoded.model, operation_failure, stop)) {
                    return false;
                }
                decoded.record = {std::move(source), model_offset};
                operation_output = std::move(decoded);
                return true;
            }
            if (!lod_count) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.models.iw_ff24_nonempty_model_has_no_lods")};
                return false;
            }
            std::optional<std::size_t> lod_array;
            if (!memory.resolve(
                    model_offset + layout.at("lods"), lod_count * lod_layout.size, lod_array, operation_failure)) {
                return false;
            }
            if (!lod_array) {
                operation_failure = diagnostics::Failure{
                    "invalid_content", qcodex::localization::message("message.models.iw_ff24_lod_array_is_absent")};
                return false;
            }
            std::vector<assembly::LodDeclaration> declarations;
            declarations.reserve(lod_count);
            for (std::uint32_t lod_index = 0; lod_index < lod_count; ++lod_index) {
                native::ByteSpan lod_header;
                if (!memory.bytes(
                        *lod_array + lod_index * lod_layout.size, lod_layout.size, lod_header, operation_failure)) {
                    return false;
                }
                std::uint16_t surface_count, surface_start;
                if (!u16(lod_header, lod_layout.at("surface_count"), surface_count, operation_failure) ||
                    !u16(lod_header, lod_layout.at("surface_start"), surface_start, operation_failure)) {
                    return false;
                }
                declarations.push_back({surface_start, surface_count});
            }
            if (!assembly::read_lods(declarations, material_count, false, result.lods, operation_failure)) {
                return false;
            }
            const auto &material_rule = layouts.model_child("materials");
            std::optional<std::size_t> material_array;
            if (!memory.resolve(model_offset + layout.at("materials"),
                    std::size_t(material_count) * material_rule.stride,
                    material_array,
                    operation_failure)) {
                return false;
            }
            result.material_keys.resize(material_count);
            {
                QCODEX_MEASURE_SCOPE(Model::MaterialReferences);
                for (std::size_t i = 0; i < material_count; ++i) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    if (diagnostics::Failure material_failure; ![&]() -> bool {
                        if (material_array) {
                            std::optional<std::size_t> material_header;
                            if (!memory.resolve_asset(*material_array + i * material_rule.stride,
                                    *material_rule.kind,
                                    memory.root_layout(*material_rule.kind).size,
                                    material_header,
                                    material_failure)) {
                                return false;
                            }
                            if (const auto material_offset = std::move(material_header)) {
                                qcodex::asset_readers::ff24::native::ByteSpan material_key_bytes;
                                if (!memory.bytes(*material_offset, 8, material_key_bytes, material_failure)) {
                                    return false;
                                }
                                std::uint64_t material_key;
                                if (!native::u64(material_key_bytes, 0, material_key, material_failure)) {
                                    return false;
                                }
                                result.material_keys[i] = std::format("{:016x}", material_key & 0x7fffffffffffffff);
                            }
                        }
                        return true;
                    }()) {
                        const auto &e = material_failure;
                        if (e.code != "semantic_unknown" && e.code != "missing_dependency") {
                            operation_failure = diagnostics::Failure(e);
                            return false;
                        }
                    }
                }
            }
            if (declaration_only) {
                operation_output = {std::move(result), {std::move(source), model_offset}, {}};
                return true;
            }
            if (diagnostics::Failure skeleton_failure; ![&]() -> bool {
                std::optional<asset::SkeletonData> skeleton_data;
                if (!native::model_skeleton(memory, model_offset, skeleton_data, skeleton_failure, stop)) {
                    return false;
                }
                result.skeleton = std::move(skeleton_data);
                return true;
            }()) {
                const auto &e = skeleton_failure;
                if (e.code != "semantic_unknown" && e.code != "missing_dependency") {
                    operation_failure = diagnostics::Failure(e);
                    return false;
                }
                result.skeleton_diagnostic = asset::DataDiagnostic{e.code, e.message};
            }

            if (result.skeleton &&
                !read_skeleton_auxiliary(
                    {source, model_offset}, *result.skeleton, dependencies, operation_failure, stop)) {
                return false;
            }

            std::optional<std::size_t> surface_set_offset;
            if (!memory.resolve_asset(
                    *lod_array + std::size_t(selected_lod) * lod_layout.size + lod_layout.at("surface_set"),
                    8,
                    layouts.surface_set.size,
                    surface_set_offset,
                    operation_failure)) {
                return false;
            }
            if (!surface_set_offset) {
                operation_failure = diagnostics::Failure{"geometry_unavailable",
                    qcodex::localization::message("message.models.iw_ff24_lod_has_no_xmodelsurfs")};
                return false;
            }
            ModelReadMetrics metrics;
            if (!read_surfaces(source,
                    *surface_set_offset,
                    dependencies,
                    streams,
                    installation,
                    decoder,
                    result,
                    metrics,
                    operation_failure,
                    stop,
                    retain_packed_positions,
                    retain_packed_frames)) {
                return false;
            }
            if (diagnostics::Failure binding_failure; ![&]() -> bool {
                QCODEX_MEASURE_SCOPE(Model::BindReference);
                if (!bind_reference(result, binding_failure, stop)) {
                    return false;
                }

                return true;
            }()) {
                const auto &e = binding_failure;
                if (e.code != "semantic_unknown") {
                    operation_failure = diagnostics::Failure(e);
                    return false;
                }
                if (!result.skeleton_diagnostic) {
                    result.skeleton_diagnostic = asset::DataDiagnostic{e.code, e.message};
                }
            }

            native::ByteSpan material_handles;
            if (material_array) {
                qcodex::asset_readers::ff24::native::ByteSpan handles;
                if (!memory.bytes(*material_array, std::size_t(material_count) * 8, handles, operation_failure)) {
                    return false;
                }
                material_handles = handles;
            }
            qcodex::asset_readers::ff24::native::ByteSpan lod_headers;
            if (!memory.bytes(*lod_array, lod_count * lod_layout.size, lod_headers, operation_failure)) {
                return false;
            }
            if (!model_payload({Bytes(model_header.begin(), model_header.end()),
                                   Bytes(lod_headers.begin(), lod_headers.end()),
                                   Bytes(material_handles.begin(), material_handles.end()),
                                   blend_shape_snapshot(blend_shapes),
                                   scalar_channel_snapshot(scalar_channels)},
                    result.payload,
                    operation_failure,
                    authored_reference_materials,
                    reference_vertex_material_defaults,
                    screen_material,
                    external_material,
                    instance_material,
                    material_time,
                    secondary_vertex_material,
                    instance_material_flags)) {
                return false;
            }
            DecodedModel decoded;
            if (!assembly::publish(std::move(result), true, decoded.model, operation_failure, stop)) {
                return false;
            }
            decoded.record = {std::move(source), model_offset};
            decoded.metrics = metrics;
            operation_output = std::move(decoded);
            return true;
        }
        /** @brief 独立表面集只投影实际几何与成员原字段，不合成所属模型的骨架和材质。 */
        bool read_surface_set(const ResolvedRecord &input,
            std::uint32_t selected_lod,
            Dependencies &dependencies,
            std::shared_ptr<native::Streams> &streams,
            const source::SourceContext &installation,
            const compression::Oodle &decoder,
            DecodedModel &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (selected_lod) {
                failure = {"invalid_arguments", "An independent FF24 XModelSurfs has no owning XModel LOD selection"};
                return false;
            }
            auto record = input;
            auto read_set_header = [&](native::ByteSpan &header, std::uint64_t &key) {
                const auto &layout = record.source->records.model_layouts().surface_set;
                return record.source->records.bytes(record.header, layout.size, header, failure) &&
                    native::u64(header, layout.at("registered_asset_key"), key, failure);
            };
            native::ByteSpan header;
            std::uint64_t key;
            if (!read_set_header(header, key)) {
                return false;
            }
            if (key >> 63) {
                if (!dependencies.resolve(8, key, record, failure) || !read_set_header(header, key)) {
                    return false;
                }
            }
            std::uint16_t count;
            const auto &layout = record.source->records.model_layouts().surface_set;
            if (!u16(header, layout.count_at("surfaces"), count, failure)) {
                return false;
            }
            if (!count) {
                failure = {"geometry_unavailable", "FF24 XModelSurfs declares no surfaces"};
                return false;
            }
            asset::ModelGeometry model;
            model.source_units_per_meter = 1.f / .0254f;
            model.logical_key = std::format("{:016x}", key);
            model.lods.push_back({0, 0, count, {}});
            model.material_keys.resize(count);
            ModelReadMetrics metrics;
            if (!read_surfaces(record.source,
                    record.header,
                    dependencies,
                    streams,
                    installation,
                    decoder,
                    model,
                    metrics,
                    failure,
                    stop,
                    false,
                    false,
                    true)) {
                return false;
            }
            std::string wire;
            const SurfaceSetSnapshot snapshot{Bytes(header.begin(), header.end())};
            if (const auto error = glz::write_cbor(snapshot, wire)) {
                failure = {"invalid_content", glz::format_error(error, wire)};
                return false;
            }
            model.payload = {"native", "ff24.xmodelsurfs", 1, Bytes(wire.begin(), wire.end())};
            model.skeleton_diagnostic = asset::DataDiagnostic{"owner_model_required",
                "FF24 XModelSurfs preserves geometry and raw membership; an explicit owning XModel is required "
                "to bind its skeleton, original material slots and deformation program"};
            DecodedModel result;
            if (!assembly::publish(std::move(model), true, result.model, failure, stop)) {
                return false;
            }
            result.record = std::move(record);
            result.metrics = metrics;
            output = std::move(result);
            return true;
        }
        /** @brief 普通模型与普查共用原始材质句柄绑定；selected_lod 缺省时消费全部声明槽。 */
        bool bind_material_slots(const asset::ModelGeometry &model,
            const ResolvedRecord &record,
            MaterialReader &reader,
            const asset::ModelLod *selected_lod,
            std::uint32_t slot_offset,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            bool strict = false) {
            const auto &memory = record.source->records;
            const auto &layouts = memory.model_layouts();
            const auto &material_rule = layouts.model_child("materials");
            const auto count = model.material_keys.size();
            std::optional<std::size_t> table;
            if (count) {
                std::optional<std::size_t> value;
                if (!memory.resolve(record.header + layouts.model.at("materials"),
                        count * material_rule.stride,
                        value,
                        operation_failure)) {
                    return false;
                }
                table = value;
            }
            for (std::uint32_t slot = 0; slot < count; ++slot) {
                asset::ModelMaterialBinding binding;
                binding.slot = slot_offset + slot;
                if (!selected_lod ||
                    (slot >= selected_lod->surface_start &&
                        slot < selected_lod->surface_start + selected_lod->surface_count)) {
                    if (diagnostics::Failure attempt_1_failure; ![&]() -> bool {
                        if ((stop).stop_requested()) {
                            attempt_1_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        std::optional<std::size_t> material;
                        if (table) {
                            std::optional<std::size_t> value;
                            if (!memory.resolve_asset(*table + std::size_t(slot) * material_rule.stride,
                                    *material_rule.kind,
                                    memory.root_layout(*material_rule.kind).size,
                                    value,
                                    attempt_1_failure)) {
                                return false;
                            }
                            material = value;
                        }
                        if (!material) {
                            attempt_1_failure = diagnostics::Failure{"missing_dependency",
                                qcodex::localization::message(
                                    "message.models.iw_ff24_selected_material_handle_has_no_local_record")};
                            return false;
                        }
                        std::uint32_t read_1;
                        if (!reader.read(record.source, *material, read_1, attempt_1_failure)) {
                            return false;
                        }
                        binding.material = read_1;
                        return true;
                    }()) {
                        const auto &e = attempt_1_failure;
                        if (strict ||
                            (e.code != "ambiguous_dependency" && e.code != "semantic_unknown" &&
                                e.code != "missing_dependency" && e.code != "dependency_index_pending" &&
                                e.code != "dependency_index_incomplete" && e.code != "dependency_index_stale")) {
                            operation_failure = diagnostics::Failure(e);
                            return false;
                        }
                        binding.diagnostic = asset::DataDiagnostic{e.code, e.message};
                    }
                }
                reader.appearance().model_slots.push_back(std::move(binding));
            }
            return true;
        }
        /** @brief 物理 FF 的顺序材质普查会话；原生结构与依赖缓存跨逻辑批次复用。 */
        class ModelMaterialsReader final : public asset::IModelMaterialsReader {
        public:
            ModelMaterialsReader(std::shared_ptr<cache::ICache> cpu_cache,
                const source::SourceContext &installation,
                const native::CdnStore &cdn,
                std::stop_token stop)
                : cpu_cache(std::move(cpu_cache)), installation(installation), cdn(cdn), stop(stop) {}

            bool initialize(
                const asset::AssetRef &ref, const catalog::IReferences *references, diagnostics::Failure &failure) {
                Occurrence selected;
                if (!occurrence(ref, selected, failure)) {
                    return false;
                }
                if (selected.kind != 9) {
                    failure = {"unsupported_asset", "FF24 material census requires an XModel"};
                    return false;
                }
                source_ref = ref;
                if (!compression::Oodle::open(decoder, failure, stop)) {
                    return false;
                }
                programs = std::make_unique<native::ShaderPrograms>(
                    [this](std::uint64_t key,
                        std::size_t size,
                        native::StreamData &output,
                        diagnostics::Failure &failure) {
                    if (!streams) {
                        native::Streams opened;
                        if (!native::Streams::open(installation.dependency_root, opened, failure, stop)) {
                            return false;
                        }
                        streams = std::make_shared<native::Streams>(std::move(opened));
                    }
                    return streams->read(key, size, decoder, output, failure, stop);
                },
                    stop);
                dependencies = std::make_unique<Dependencies>(cpu_cache, installation, references, decoder, stop);
                return true;
            }

            bool read(std::span<const asset::AssetRef> refs,
                asset::ModelMaterialBatch &output,
                diagnostics::Failure &failure,
                std::stop_token cancel) override {
                if (refs.empty()) {
                    failure = {"invalid_arguments", "FF24 material census batch is empty"};
                    return false;
                }
                std::size_t last_ordinal = 0;
                for (const auto &ref : refs) {
                    Occurrence selected;
                    if (!occurrence(ref, selected, failure)) {
                        return false;
                    }
                    if (selected.kind != 9 || ref.identity != source_ref.identity ||
                        ref.adapter_revision != source_ref.adapter_revision ||
                        ref.reader_revision != source_ref.reader_revision || ref.catalog_id != source_ref.catalog_id ||
                        ref.source_id != source_ref.source_id ||
                        ref.source_generation != source_ref.source_generation ||
                        ref.source_path != source_ref.source_path ||
                        ref.source_revision != source_ref.source_revision ||
                        ref.source_observation != source_ref.source_observation) {
                        failure = {"source_changed", "FF24 material batch differs from its frozen source"};
                        return false;
                    }
                    last_ordinal = std::max(last_ordinal, selected.ordinal);
                }
                if (!root || last_ordinal > loaded_ordinal) {
                    if (!load_records(
                            cpu_cache, installation, refs.front(), decoder, root, failure, stop, last_ordinal)) {
                        return false;
                    }
                    loaded_ordinal = last_ordinal;
                }
                asset::ModelMaterialBatch result;
                static_cast<asset::SourceReceipt &>(result) = root->receipt;
                auto lease = std::make_shared<ContentLease>();
                lease->sources.push_back(root->receipt.lease);
                asset::MaterialReadOptions options;
                options.shaders = true;
                options.images = false;
                MaterialReader reader(
                    installation, result, options, cdn, decoder, streams, *lease, *dependencies, *programs, stop);
                std::uint32_t first_slot = 0;
                for (const auto &ref : refs) {
                    if (cancel.stop_requested() || stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    asset::ModelMaterialDeclaration declaration;
                    declaration.asset = ref;
                    declaration.first_slot = first_slot;
                    if (ref.type_id != "native:24:00000009") {
                        failure = {"invalid_arguments", "FF24 material batch contains a non-model record"};
                        return false;
                    }
                    std::size_t header;
                    DecodedModel decoded;
                    diagnostics::Failure model_failure;
                    if (!root->header(ref, header, model_failure) ||
                        !read_model(root,
                            header,
                            0,
                            *dependencies,
                            streams,
                            installation,
                            decoder,
                            decoded,
                            model_failure,
                            stop,
                            true)) {
                        // 完整冻结来源及原始记录身份变化时拒绝整批，不发布部分成功。
                        if (model_failure.code == "source_changed" ||
                            model_failure.kind == diagnostics::FailureKind::cancelled || stop.stop_requested()) {
                            failure = model_failure;
                            return false;
                        }
                        declaration.error = asset::DataDiagnostic{model_failure.code, model_failure.message};
                        result.models.push_back(std::move(declaration));
                        continue;
                    }
                    declaration.lods = decoded.model.lods;
                    if (decoded.model.material_keys.size() > UINT32_MAX - first_slot) {
                        failure = {"resource_limit", "FF24 material batch slot count overflows"};
                        return false;
                    }
                    declaration.slot_count = static_cast<std::uint32_t>(decoded.model.material_keys.size());
                    if (!bind_material_slots(
                            decoded.model, decoded.record, reader, nullptr, first_slot, failure, stop)) {
                        return false;
                    }
                    first_slot += declaration.slot_count;
                    result.models.push_back(std::move(declaration));
                }
                // 模型顶点派生输入没有在普查中验收；由同一材质准备链明确报告缺失。
                if (!reader.prepare(failure) || !reader.take(result.appearance, failure, false)) {
                    return false;
                }
                for (const auto &[id, observed] : dependencies->observations()) {
                    result.dependencies.push_back(observed.ref);
                    if (!source_components(result, observed.receipt, failure)) {
                        return false;
                    }
                    lease->sources.push_back(observed.receipt.lease);
                }
                lease->streams = streams;
                if (!stream_components(result, *lease, failure) || !lease->verify(failure)) {
                    return false;
                }
                if (cancel.stop_requested() || stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                result.lease = std::move(lease);
                output = std::move(result);
                return true;
            }

        private:
            std::shared_ptr<cache::ICache> cpu_cache;
            const source::SourceContext &installation;
            const native::CdnStore &cdn;
            std::stop_token stop;
            compression::Oodle decoder;
            asset::AssetRef source_ref;
            std::size_t loaded_ordinal = 0;
            std::shared_ptr<const LoadedSource> root;
            std::shared_ptr<native::Streams> streams;
            std::unique_ptr<native::ShaderPrograms> programs;
            std::unique_ptr<Dependencies> dependencies;
        };
    } // namespace
    bool skeleton(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceSkeleton &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const catalog::IReferences *references) try {
        Occurrence selected;
        if (!occurrence(ref, selected, failure)) {
            return false;
        }
        if (selected.kind != 9) {
            failure = {"unsupported_asset", "FF24 skeleton content requires an XModel"};
            return false;
        }
        compression::Oodle decoder;
        if (!compression::Oodle::open(decoder, failure, stop)) {
            return false;
        }
        std::shared_ptr<const LoadedSource> root;
        if (!load_records(cpu_cache, installation, ref, decoder, root, failure, stop, selected.ordinal)) {
            return false;
        }
        std::size_t header;
        if (!root->header(ref, header, failure)) {
            return false;
        }
        Dependencies dependencies(cpu_cache, installation, references, decoder, stop);
        ResolvedRecord record{root, header};
        native::ByteSpan key_bytes;
        std::uint64_t key;
        if (!root->records.bytes(header, 8, key_bytes, failure) || !native::u64(key_bytes, 0, key, failure)) {
            return false;
        }
        if ((key >> 63) && !dependencies.resolve(9, key, record, failure)) {
            return false;
        }
        asset::ModelGeometry binding;
        if (!native::model_skeleton(record.source->records, record.header, binding.skeleton, failure, stop)) {
            return false;
        }
        if (!binding.skeleton) {
            failure = {"missing_dependency", "FF24 XModel declares no skeleton128 reference"};
            return false;
        }
        if (!read_skeleton_auxiliary(record, *binding.skeleton, dependencies, failure, stop) ||
            !native::model_geometry::bind_reference(binding, failure, stop)) {
            return false;
        }
        asset::SourceSkeleton result;
        static_cast<asset::SourceReceipt &>(result) = root->receipt;
        result.asset = ref;
        result.skeleton = std::move(*binding.skeleton);
        auto lease = std::make_shared<ContentLease>();
        lease->sources.push_back(root->receipt.lease);
        for (const auto &[id, observed] : dependencies.observations()) {
            result.dependencies.push_back(observed.ref);
            if (!source_components(result, observed.receipt, failure)) {
                return false;
            }
            lease->sources.push_back(observed.receipt.lease);
        }
        result.lease = std::move(lease);
        if (!result.lease->verify(failure)) {
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        output = std::move(result);
        return true;
    } catch (const std::system_error &error) {
        failure = {"io_error", io::error_message(error.code())};
        return false;
    } catch (const std::bad_alloc &) {
        failure = {"resource_limit", "FF24 skeleton content allocation failed"};
        return false;
    }
    bool open_model_materials(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &installation,
        const asset::AssetRef &ref,
        std::unique_ptr<asset::IModelMaterialsReader> &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const catalog::IReferences *references,
        const native::CdnStore &cdn) {
        auto reader = std::make_unique<ModelMaterialsReader>(cpu_cache, installation, cdn, stop);
        if (!reader->initialize(ref, references, failure)) {
            return false;
        }
        output = std::move(reader);
        return true;
    }
    bool scene_model(std::shared_ptr<const LoadedSource> source,
        std::size_t at,
        std::uint32_t lod,
        Dependencies &dependencies,
        std::shared_ptr<native::Streams> &streams,
        const source::SourceContext &installation,
        const compression::Oodle &decoder,
        asset::ModelGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool retain_packed_positions,
        bool retain_packed_frames) {
        DecodedModel read_1;
        if (!read_model(std::move(source),
                at,
                lod,
                dependencies,
                streams,
                installation,
                decoder,
                read_1,
                operation_failure,
                stop,
                false,
                false,
                false,
                std::nullopt,
                std::nullopt,
                std::nullopt,
                std::nullopt,
                std::nullopt,
                std::nullopt,
                retain_packed_positions,
                retain_packed_frames)) {
            return false;
        }
        operation_output = std::move(read_1).model;
        return true;
    }
    bool source_local_material_request(
        float material_time, asset::ProviderPayload &output, diagnostics::Failure &failure) {
        if (!std::isfinite(material_time)) {
            failure = {"invalid_arguments", "FF24 workbench material time must be a finite f32 seconds value"};
            return false;
        }
        native::Bytes bytes;
        if (const auto error = glz::write_cbor(SecondaryVertexMaterialRequest{"source_local",
                                                   "no_external_screen_materials",
                                                   "authored_no_external_material_overrides",
                                                   "native_uninstanced_reference_defaults",
                                                   material_time,
                                                   "source_absent_secondary_uv_frame_default"},
                bytes)) {
            failure = {"invalid_content", glz::format_error(error, bytes)};
            return false;
        }
        output = {"native", "ff24.reference-material-request", 5, std::move(bytes)};
        return true;
    }
    bool weapon_source_local_material_request(
        float material_time, asset::ProviderPayload &output, diagnostics::Failure &failure) {
        if (!std::isfinite(material_time)) {
            failure = {"invalid_arguments", "FF24 workbench material time must be a finite f32 seconds value"};
            return false;
        }
        native::Bytes bytes;
        if (const auto error = glz::write_cbor(InitialFlagsMaterialRequest{"source_local",
                                                   "no_external_screen_materials",
                                                   "authored_no_external_material_overrides",
                                                   "native_uninstanced_reference_defaults",
                                                   material_time,
                                                   "source_absent_secondary_uv_frame_default",
                                                   "ff24.qcodex.source9-initial-flags-reference/1"},
                bytes)) {
            failure = {"invalid_content", glz::format_error(error, bytes)};
            return false;
        }
        output = {"native", "ff24.reference-material-request", 6, std::move(bytes)};
        return true;
    }
    bool model_available(const asset::AssetRef &ref) {
        qcodex::asset_readers::ff24::catalog_detail::Occurrence parsed_value;
        diagnostics::Failure parsed_failure;
        const bool parsed = occurrence(ref, parsed_value, parsed_failure);
        return parsed && (parsed_value.kind == 8 || parsed_value.kind == 9);
    }
    bool model_references(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceReceipt &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const catalog::IReferences *references) {
        if (!model_available(ref) || !references) {
            failure = {"unsupported_asset",
                "FF24 model reference discovery requires an XModel/XModelSurfs and frozen catalog"};
            return false;
        }
        Occurrence selected;
        compression::Oodle decoder;
        std::shared_ptr<const LoadedSource> loaded;
        std::size_t header;
        if (!occurrence(ref, selected, failure) || !compression::Oodle::open(decoder, failure, stop) ||
            !load_records(cpu_cache, installation, ref, decoder, loaded, failure, stop, selected.ordinal) ||
            !loaded->header(ref, header, failure)) {
            return false;
        }
        asset::ReferenceDiscovery graph;
        if (!prepare_model_references(*loaded, ref, header, *references, graph, failure, stop) ||
            !loaded->receipt.lease || !loaded->receipt.lease->verify(failure)) {
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        asset::SourceReceipt result = loaded->receipt;
        result.reference_discovery = std::move(graph);
        output = std::move(result);
        return true;
    }
    bool model(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &installation,
        const asset::AssetRef &ref,
        const asset::ModelReadOptions &options,
        asset::SourceModel &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const catalog::IReferences *references,
        const native::CdnStore &cdn) try {
        const auto started = Clock::now();
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        qcodex::asset_readers::ff24::catalog_detail::Occurrence selected;
        if (!occurrence(ref, selected, operation_failure)) {
            return false;
        }
        if (selected.kind != 8 && selected.kind != 9) {
            operation_failure = diagnostics::Failure{"unsupported_asset",
                qcodex::localization::message("message.models.iw_ff24_occurrence_is_not_an_xmodel")};
            return false;
        }
        qcodex::compression::Oodle decoder;
        if (!compression::Oodle::open(decoder, operation_failure, stop)) {
            return false;
        }
        std::shared_ptr<const qcodex::asset_readers::ff24::catalog_detail::LoadedSource> root;
        if (!load_records(cpu_cache, installation, ref, decoder, root, operation_failure, stop, selected.ordinal)) {
            return false;
        }
        const auto source_ms = milliseconds(started);
        const auto geometry_started = Clock::now();
        std::optional<std::string> screen_material, external_material, instance_material, secondary_vertex_material,
            instance_material_flags;
        std::optional<float> material_time;
        if (!reference_material_policies(options,
                screen_material,
                external_material,
                instance_material,
                material_time,
                secondary_vertex_material,
                instance_material_flags,
                operation_failure)) {
            return false;
        }
        asset::SourceModel result;
        static_cast<asset::SourceReceipt &>(result) = root->receipt;
        result.asset = ref;
        auto lease = std::make_shared<ContentLease>();
        lease->sources.push_back(root->receipt.lease);
        std::shared_ptr<native::Streams> streams;
        native::ShaderPrograms programs(
            [&](std::uint64_t key,
                std::size_t size,
                native::StreamData &operation_output,
                diagnostics::Failure &operation_failure) -> bool {
            if (!streams) {
                qcodex::asset_readers::ff24::native::Streams read_1;
                if (!native::Streams::open(installation.dependency_root, read_1, operation_failure, stop)) {
                    return false;
                }
                streams = std::make_shared<native::Streams>(std::move(read_1));
            }
            qcodex::asset_readers::ff24::native::StreamData read_2;
            if (!streams->read(key, size, decoder, read_2, operation_failure, stop)) {
                return false;
            }
            operation_output = std::move(read_2);
            return true;
        },
            stop);
        Dependencies dependencies(cpu_cache, installation, references, decoder, stop);
        if (!dependencies.set_selections(options.dependency_selections, operation_failure)) {
            return false;
        }
        std::size_t read_1;
        if (!root->header(ref, read_1, operation_failure)) {
            return false;
        }
        DecodedModel decoded;
        const bool geometry_read = selected.kind == 8
            ? read_surface_set({root, read_1},
                  options.lod,
                  dependencies,
                  streams,
                  installation,
                  decoder,
                  decoded,
                  operation_failure,
                  stop)
            : read_model(root,
                  read_1,
                  options.lod,
                  dependencies,
                  streams,
                  installation,
                  decoder,
                  decoded,
                  operation_failure,
                  stop,
                  false,
                  options.authored_reference_materials && !options.native_fields,
                  options.reference_vertex_material_defaults && !options.native_fields,
                  screen_material,
                  external_material,
                  instance_material,
                  material_time,
                  secondary_vertex_material,
                  instance_material_flags);
        if (!geometry_read) {
            return false;
        }
        result.model = std::move(decoded.model);
        if (options.reference_vertex_material_defaults && !options.native_fields &&
            !native::model_geometry::retain_reference_vertex_materials(
                result.model, operation_failure, secondary_vertex_material)) {
            return false;
        }
        const auto geometry_ms = milliseconds(geometry_started);
        const auto appearance_started = Clock::now();
        if (selected.kind == 8 && options.native_fields) {
            operation_failure = {"owner_model_required",
                "Independent FF24 XModelSurfs standard export requires an explicitly bound owning XModel; "
                "original extraction retains its complete native source"};
            return false;
        }
        if (selected.kind == 9 && (options.materials || options.native_fields || options.inspect_materials)) {
            asset::MaterialReadOptions read;
            read.shaders = !options.native_fields;
            read.images = options.images;

            read.stream_progress = options.stream_progress;
            read.all_images = options.all_images;
            MaterialReader reader(installation,
                result,
                read,
                cdn,
                decoder,
                streams,
                *lease,
                dependencies,
                programs,
                stop,
                options.image_options,
                options.native_fields ? MaterialReadPurpose::export_fields : MaterialReadPurpose::preview);
            const auto &selected_lod = result.model.lods.at(result.model.selected_lod);
            if (!bind_material_slots(result.model,
                    decoded.record,
                    reader,
                    &selected_lod,
                    0,
                    operation_failure,
                    stop,
                    options.native_fields)) {
                return false;
            }
            if (!reader.prepare(operation_failure, &result.model)) {
                return false;
            }

            asset::AppearanceData read_2;
            if (!reader.take(read_2, operation_failure, options.inspect_materials && !options.native_fields)) {
                return false;
            }
            result.appearance = std::move(read_2);
            if (options.native_fields) {
                asset::ModelSourceData read_3;
                if (!native::model_export_source(decoded.record.source->records,
                        decoded.record.header,
                        result.model,
                        *result.appearance,
                        read_3,
                        operation_failure,
                        stop)) {
                    return false;
                }
                result.native_export = std::move(read_3);
            }
        }
        const auto appearance_ms = milliseconds(appearance_started);
        const auto verifying = Clock::now();
        if (options.discover_references) {
            if (!references) {
                operation_failure = {
                    "dependency_index_pending", "FF24 model reference discovery requires a frozen catalog"};
                return false;
            }
            asset::ReferenceDiscovery graph;
            if (!prepare_model_references(*root, ref, read_1, *references, graph, operation_failure, stop)) {
                return false;
            }
            result.reference_discovery = std::move(graph);
        }
        if (selected.kind == 9 && references && !options.native_fields) {
            Dependencies collision_dependencies(cpu_cache, installation, references, decoder, stop);
            diagnostics::Failure collision_failure;
            if (!model_physics(decoded.record,
                    ref,
                    *references,
                    collision_dependencies,
                    result.physics,
                    collision_failure,
                    stop)) {
                if (collision_failure.kind == diagnostics::FailureKind::cancelled ||
                    collision_failure.code == "source_changed") {
                    operation_failure = std::move(collision_failure);
                    return false;
                }
                result.physics_diagnostic = {collision_failure.code, collision_failure.message};
            }
            if (result.physics) {
                result.dependencies.push_back(result.physics->source);
                for (const auto &[id, observed] : collision_dependencies.observations()) {
                    if (!source_components(result, observed.receipt, operation_failure)) {
                        return false;
                    }
                    lease->sources.push_back(observed.receipt.lease);
                }
                for (const auto &[id, definition] : collision_dependencies.definitions()) {
                    if (std::ranges::find(result.dependencies, definition) == result.dependencies.end()) {
                        result.dependencies.push_back(definition);
                    }
                }
            }
        }
        root.reset();
        for (const auto &[id, observed] : dependencies.observations()) {
            if (!source_components(result, observed.receipt, operation_failure)) {
                return false;
            }

            lease->sources.push_back(observed.receipt.lease);
        }
        for (const auto &[id, definition] : dependencies.definitions()) {
            if (std::ranges::find(result.dependencies, definition) == result.dependencies.end()) {
                result.dependencies.push_back(definition);
            }
        }
        lease->streams = streams;
        if (!stream_components(result, *lease, operation_failure)) {
            return false;
        }

        result.lease = lease;
        if (!lease->verify(operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const auto &dependency_stats = dependencies.statistics();
        const ModelReadObservation observation{"qcodex.model-read-observation/1",
            ref.asset_id,
            options.lod,
            source_ms,
            geometry_ms,
            decoded.metrics.stream_reads,
            decoded.metrics.stream_bytes,
            decoded.metrics.stream_ms,
            dependency_stats.loads,
            dependency_stats.reused,
            dependency_stats.query_ms,
            dependency_stats.load_ms,
            appearance_ms,
            milliseconds(verifying),
            milliseconds(started)};
        std::string observation_text;
        if (const auto error = glz::write<qcodex::serialization::JsonWriteOptions{}>(observation, observation_text)) {
            operation_failure = diagnostics::Failure{"invalid_content", glz::format_error(error, observation_text)};
            return false;
        }
        std::osyncstream(std::clog) << observation_text << '\n';
        operation_output = std::move(result);
        return true;

    } catch (const std::system_error &e) {
        operation_failure = diagnostics::Failure{"io_error", io::error_message(e.code())};
        return false;

    } catch (const std::bad_alloc &) {
        operation_failure = diagnostics::Failure{
            "resource_limit", qcodex::localization::message("message.models.iw_ff24_model_allocation_failed")};
        return false;
    }
} // namespace qcodex::asset_readers::ff24::catalog_detail
