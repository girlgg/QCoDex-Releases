#include "../native/material_program_inputs.hpp"
#include <qcodex/cache/contracts.hpp>
#include <qcodex/localization/message.hpp>
#include "material_reader.hpp"
#include "types.hpp"
#include "../native/material_vertices.hpp"
#include "content_lease.hpp"
#include "dependencies.hpp"
#include "../native/material_fields.hpp"
#include "../native/material_programs.hpp"
#include "../native/material_instance.hpp"
#include "../native/images.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <format>
#include <set>
#include <qcodex/serialization/cbor.hpp>
#include <qcodex/asset_readers/model/encoding.hpp>
#include <qcodex/asset_readers/model/material_preview.hpp>
namespace qcodex::asset_readers::ff24::catalog_detail::storage {
    /// @brief ff24.material-image/1 保留源图像记录，三个字节容器使用 CBOR byte string。
    struct ImageSnapshot {
        std::string owner_sha256, reader;
        std::uint32_t index = 0;
        qcodex::serialization::Binary header, streams, resident;
        /// @brief 缺省表示沿用 ff24.material-image/1 的旧固定布局。
        std::optional<native::ImageCoordinates> source_layout;
    };
}
template<> struct glz::meta<qcodex::asset_readers::ff24::catalog_detail::storage::ImageSnapshot> {
    static constexpr bool requires_key(std::string_view, bool is_nullable) {
        return !is_nullable;
    }
};
namespace qcodex::asset_readers::ff24::catalog_detail {
    struct MaterialInspectionInputs {
        std::string_view status, scope = "material_instance", shader_compilation = "not_requested",
                                 vertex_inputs = "not_requested";
    };
    /// @brief 仅按实际已读技术集身份归并；未取得定义时保留空值。
    struct MaterialInspectionGrouping {
        std::optional<std::string> techset;
    };
    /** @brief 完整呈现原始材质、实例绑定和各准备边界；shader 正文只呈现保留长度。
     * @note material 是共享检查投影读取的材质记录，material_index 单独保存外观中的局部索引。
     * 原生 ff24.material-fields/1 CBOR 载荷保持原编码，本结构只定义 JSON 检查正文。
     */
    struct MaterialInspection {
        std::string_view provider = "native", format = "ff24.material-fields/2";
        std::uint32_t material_index = 0;
        const qcodex::asset_readers::ff24::native::MaterialSnapshot *material;
        MaterialInspectionGrouping grouping;
        const qcodex::asset_readers::ff24::native::MaterialBindingInspection *instance_binding;
        MaterialInspectionInputs program_inputs;
    };

    namespace {
        bool native_read_only_blend(const native::MaterialSnapshot &source) {
            if (!source.techset || source.techset->techniques.empty()) {
                return false;
            }
            // 完整技术集可能还声明独立的不透明或深度通道。只有每个原始通道都已核验时才发布标记。
            return std::ranges::all_of(source.techset->techniques, [](const auto &technique) {
                if (!technique || technique->shaders.size() != 4 || !technique->shaders[0] || !technique->shaders[3]) {
                    return false;
                }
                native::rules::State state;
                native::rules::RuleFailure failure;
                return native::rules::state(*technique, state, failure) && state.blend != "opaque" &&
                    state.color_mask != 0 && state.depth_test && !state.depth_write;
            });
        }
        std::string reference_header_hex(native::ByteSpan bytes) {
            constexpr char digits[] = "0123456789abcdef";
            std::string result;
            result.reserve(bytes.size() * 2);
            for (const auto value : bytes) {
                result.push_back(digits[value >> 4]);
                result.push_back(digits[value & 15]);
            }
            return result;
        }
        bool prepare_material_references(const LoadedSource &loaded,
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
            native::MaterialReferences declarations;
            if (selected.key >> 63) {
                declarations.assets.push_back({"registered_key",
                    "reference-only root; content belongs to a registered real definition",
                    {},
                    selected.kind,
                    selected.key,
                    header});
            } else if (!native::material_references(
                           loaded.records, header, selected.kind, declarations, failure, stop)) {
                return false;
            }
            asset::ReferenceDiscovery graph;
            graph.reader = root.reader_revision;
            graph.part = "native_material";
            graph.coverage =
                "Original material selector, all declared image slots, decal material image slots and techset mask/compact technique order. Private 168B techniques and 88B shader objects are not asset types. Shader program stream-resource keys and resident-data declarations use separate namespaces. Owned typed records require the same frozen source and original header position; reference-only slots retain all real candidates. No program selection, shader execution or image pixels are requested.";
            graph.nodes.push_back(
                {root.asset_id, root.native_key.value_or(""), "root", root.type_id, {}, {root.ordinal}, root});
            ReferenceCandidates index(loaded, root, catalog, stop);
            std::set<std::string> nodes{root.asset_id};
            for (const auto &reference : declarations.assets) {
                std::vector<const catalog::CatalogEntry *> candidates;
                if (reference.key &&
                    !index.find(reference.kind, *reference.key, reference.target, candidates, failure)) {
                    return false;
                }
                const bool placeholder = reference.key && (*reference.key >> 63);
                const auto resolution = candidates.empty()
                    ? (reference.key && !placeholder ? "owned-local-unregistered" : "missing_dependency")
                    : (placeholder && candidates.size() > 1 ? "ambiguous_dependency"
                                                            : (placeholder ? "reference-only" : "owned"));
                const auto description =
                    std::format("typed{};asset_key={};resolution={};candidate_count={};condition={}",
                        reference.kind,
                        reference.key ? std::format("0x{:016x}", *reference.key) : "unavailable",
                        resolution,
                        candidates.size(),
                        reference.condition);
                if (candidates.empty()) {
                    const auto id = "ff24:material:" + root.asset_id + ":" + reference.field;
                    const auto reason = !reference.diagnostic.empty() ? reference.diagnostic
                        : placeholder ? "No registered real definition matches this declared typed key"
                                      : "Owned source record is not registered as a separate catalog member";
                    graph.nodes.push_back({id,
                        reference.key ? std::format("0x{:016x}", *reference.key) : "absent declared array",
                        std::string(types[reference.kind].name),
                        std::format("native:24:{:08x}", reference.kind),
                        reason,
                        {},
                        {}});
                    graph.edges.push_back({root.asset_id, id, reference.field, description});
                } else {
                    for (const auto *candidate : candidates) {
                        const auto &ref = candidate->ref;
                        if (nodes.insert(ref.asset_id).second) {
                            graph.nodes.push_back({ref.asset_id,
                                candidate->name,
                                std::string(types[reference.kind].name),
                                ref.type_id,
                                placeholder && candidates.size() > 1
                                    ? std::optional<
                                          localization::Text>{"Multiple real sources retained; no source is selected"}
                                    : std::nullopt,
                                {ref.ordinal},
                                ref});
                        }
                        graph.edges.push_back({root.asset_id, ref.asset_id, reference.field, description});
                    }
                }
            }
            for (const auto &technique : declarations.techniques) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto id = "ff24:technique:" + root.asset_id + ":" + std::to_string(technique.compact_index);
                graph.nodes.push_back({id,
                    std::format("mask_bit={};compact_index={}", technique.mask_bit, technique.compact_index),
                    "private-technique",
                    {},
                    technique.diagnostic.empty() ? std::nullopt
                                                 : std::optional<localization::Text>{technique.diagnostic},
                    {},
                    {}});
                graph.edges.push_back({root.asset_id,
                    id,
                    technique.field,
                    std::format("private_record;mask_bit={};compact_index={};loaded_native_header_hex={}",
                        technique.mask_bit,
                        technique.compact_index,
                        reference_header_hex(technique.header))});
                for (const auto &shader : technique.shaders) {
                    const auto shader_id = id + ":" + shader.field;
                    graph.nodes.push_back(
                        {shader_id, shader.name.value_or("private shader"), "private-shader", {}, {}, {}, {}});
                    graph.edges.push_back({id,
                        shader_id,
                        shader.field,
                        "private_record;loaded_native_header_hex=" + reference_header_hex(shader.header)});
                    const bool resident = shader.resident_bytes.has_value();
                    const auto resource_id = resident
                        ? shader_id + ":resident"
                        : std::format(
                              "ff24:shader-stream-resource:{:016x}:{}", shader.data_reference, shader.declared_bytes);
                    if (nodes.insert(resource_id).second) {
                        std::optional<localization::Text> diagnostic;
                        if (resident && !shader.resident_present) {
                            diagnostic = "Declared resident program data is absent";
                        } else if (!resident && !shader.data_reference && !shader.declared_bytes) {
                            diagnostic = "No external shader program is declared";
                        }
                        graph.nodes.push_back({resource_id,
                            resident ? std::format("resident bytes={}", *shader.resident_bytes)
                                     : std::format("0x{:016x}", shader.data_reference),
                            resident ? "resident-program-data" : "shader-stream-resource",
                            {},
                            diagnostic,
                            {},
                            {}});
                    }
                    graph.edges.push_back({shader_id,
                        resource_id,
                        resident ? "shader+0x28;shader+0x30" : "shader+0x30",
                        std::format(
                            "{};raw_data_reference=0x{:016x};declared_program_bytes={};resident_bytes={};program_body=not_requested;not an asset key",
                            resident ? "resident-data namespace" : "stream-resource namespace",
                            shader.data_reference,
                            shader.declared_bytes,
                            resident ? std::to_string(*shader.resident_bytes) : "not_resident")});
                }
            }
            if (graph.nodes.size() > 100000 || graph.edges.size() > 200000) {
                failure = {"resource_limit", "FF24 material reference graph exceeds node or edge limits"};
                return false;
            }
            std::ranges::sort(graph.edges);
            graph.edges.erase(std::unique(graph.edges.begin(), graph.edges.end()), graph.edges.end());
            output = std::move(graph);
            return true;
        }
        template<class T> bool dump_value(const T &value, std::string &output, diagnostics::Failure &failure) {
            std::string encoded;
            if (const auto error = glz::write<qcodex::serialization::JsonWriteOptions{}>(value, encoded)) {
                failure = {"invalid_content", glz::format_error(error, encoded)};
                return false;
            }
            output = std::move(encoded);
            return true;
        }
        bool image_payload(const native::ImageInput &input,
            const asset::SourceReceipt &source,
            std::uint32_t index,
            asset::ProviderPayload &output,
            diagnostics::Failure &failure) {
            const storage::ImageSnapshot snapshot{source.input_sha256,
                source.reader_revision,
                index,
                {input.header},
                {input.streams},
                {input.resident},
                input.source_layout};
            std::string bytes;
            if (const auto error = glz::write_cbor(snapshot, bytes)) {
                failure = {"invalid_image_resource", glz::format_error(error, bytes)};
                return false;
            }
            output = {"native", "ff24.material-image", 1, native::Bytes(bytes.begin(), bytes.end())};
            return true;
        }
        bool image_input(const asset::MaterialImage &image,
            const asset::SourceReceipt &source,
            std::uint32_t index,
            native::ImageInput &operation_output,
            diagnostics::Failure &operation_failure) {
            const auto &p = image.payload;
            if (p.provider_id != "native" || p.format != "ff24.material-image" || p.version != 1) {
                operation_failure = diagnostics::Failure{"invalid_image_resource",
                    qcodex::localization::message("message.materials.iw_ff24_image_snapshot_format_is_invalid")};
                return false;
            }
            storage::ImageSnapshot snapshot;
            constexpr glz::opts options_cbor{.format = glz::CBOR,
                .error_on_unknown_keys = false,
                .skip_null_members = false,
                .error_on_missing_keys = true};
            const auto error = glz::read<options_cbor>(snapshot, p.bytes);
            if (error) {
                operation_failure = {"invalid_image_resource", glz::format_error(error, p.bytes)};
                return false;
            }
            if (error.count != p.bytes.size()) {
                operation_failure = {"invalid_image_resource", "Trailing bytes in native material image snapshot"};
                return false;
            }
            if (snapshot.owner_sha256 != source.input_sha256 || snapshot.reader != source.reader_revision ||
                snapshot.index != index) {
                operation_failure = diagnostics::Failure{"source_changed",
                    qcodex::localization::message(
                        "message.materials.iw_ff24_material_image_belongs_to_a_different_source_snapshot")};
                return false;
            }
            native::ImageInput result{std::move(snapshot.header.bytes),
                std::move(snapshot.streams.bytes),
                std::move(snapshot.resident.bytes),
                std::move(snapshot.source_layout)};
            asset::ImageData image_description;
            if (!native::describe_image(result, image_description, operation_failure)) {
                return false;
            }
            if (std::move(image_description).logical_key != image.description.logical_key) {
                operation_failure = diagnostics::Failure{"source_changed",
                    qcodex::localization::message(
                        "message.materials.iw_ff24_image_snapshot_key_differs_from_its_retained_description")};
                return false;
            }

            operation_output = std::move(result);
            return true;
        }
        bool read_image(const native::ImageInput &input,
            const source::SourceContext &game,
            const asset::ImageReadOptions &options,
            const native::CdnStore &cdn,
            const compression::Oodle &decoder,
            std::shared_ptr<native::Streams> &streams,
            ContentLease &lease,
            asset::ImageData &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            asset::ImageData read_1;
            if (!native::read_image(input,
                    options,
                    [&](std::uint64_t key,
                        std::size_t size,
                        native::StreamData &operation_output,
                        diagnostics::Failure &operation_failure) -> bool {
                if (!streams) {
                    qcodex::asset_readers::ff24::native::Streams value;
                    if (!native::Streams::open(game.dependency_root, value, operation_failure, cancel)) {
                        return false;
                    }
                    streams = std::make_shared<native::Streams>(std::move(value));
                }
                qcodex::asset_readers::ff24::native::StreamData local_value;
                diagnostics::Failure local_failure;
                const bool local = streams->read(key, size, decoder, local_value, local_failure, cancel);
                if (local) {
                    operation_output = std::move(local_value);
                    return true;
                }
                if (local_failure.code != "missing_stream" && local_failure.code != "missing_cdn") {
                    operation_failure = local_failure;
                    return false;
                }
                qcodex::asset_readers::ff24::native::CdnData data_input_value;
                const auto lookup = options.mip ? &native::CdnStore::read : &native::CdnStore::read_available_image;
                if (!(cdn.*lookup)(*streams,
                        game.dependency_root,
                        key,
                        size,
                        decoder,
                        data_input_value,
                        operation_failure,
                        cancel,
                        options.stream_progress)) {
                    return false;
                }
                auto data = std::move(data_input_value);
                if (data.lease) {
                    lease.caches.push_back(data.lease);
                }
                operation_output = std::move(data.data);
                return true;
            },
                    read_1,
                    operation_failure,
                    cancel)) {
                return false;
            }
            operation_output = std::move(read_1);
            return true;
        }

    } // namespace
    bool material_references_available(const asset::AssetRef &ref) {
        Occurrence parsed;
        diagnostics::Failure failure;
        return occurrence(ref, parsed, failure) && (parsed.kind == 11 || parsed.kind == 20 || parsed.kind == 131);
    }
    bool material_references(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &context,
        const asset::AssetRef &ref,
        asset::SourceReceipt &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const catalog::IReferences *references) {
        if (!material_references_available(ref) || !references) {
            failure = {"unsupported_asset",
                "FF24 material declaration discovery requires a supported root and frozen catalog"};
            return false;
        }
        Occurrence selected;
        compression::Oodle decoder;
        std::shared_ptr<const LoadedSource> loaded;
        std::size_t header;
        if (!occurrence(ref, selected, failure) || !compression::Oodle::open(decoder, failure, stop) ||
            !load_records(cpu_cache, context, ref, decoder, loaded, failure, stop, selected.ordinal) ||
            !loaded->header(ref, header, failure)) {
            return false;
        }
        asset::ReferenceDiscovery graph;
        if (!prepare_material_references(*loaded, ref, header, *references, graph, failure, stop)) {
            return false;
        }
        asset::SourceReceipt result = loaded->receipt;
        loaded.reset();
        if (!result.lease || !result.lease->verify(failure)) {
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        result.reference_discovery = std::move(graph);
        output = std::move(result);
        return true;
    }
    bool material_available(const asset::AssetRef &ref) {
        qcodex::asset_readers::ff24::catalog_detail::Occurrence parsed_value;
        diagnostics::Failure parsed_failure;
        const bool parsed = occurrence(ref, parsed_value, parsed_failure);
        return parsed && parsed_value.kind == 11;
    }
    MaterialReader::MaterialReader(const source::SourceContext &game,
        const asset::SourceReceipt &parent,
        asset::MaterialReadOptions options,
        const native::CdnStore &cdn,
        const compression::Oodle &decoder,
        std::shared_ptr<native::Streams> &streams,
        ContentLease &lease,
        Dependencies &dependencies,
        native::ShaderPrograms &programs,
        std::stop_token cancel,
        asset::ImageReadOptions image_options,
        MaterialReadPurpose purpose,
        std::optional<native::WorldMaterialReference> world_reference)
        : game(game), parent(parent), options(std::move(options)), cdn(cdn), decoder(decoder), streams(streams),
          lease(lease), dependencies(dependencies), programs(programs), cancel(cancel),
          image_options(std::move(image_options)), purpose(purpose),
          world_reference(purpose == MaterialReadPurpose::preview ? std::move(world_reference) : std::nullopt) {}
    bool MaterialReader::read(std::shared_ptr<const LoadedSource> source,
        std::size_t at,
        std::uint32_t &operation_output,
        diagnostics::Failure &operation_failure) {
        if ((this->cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        qcodex::asset_readers::ff24::native::ByteSpan read_1;
        if (!source->records.bytes(at, 8, read_1, operation_failure)) {
            return false;
        }
        std::uint64_t key;
        if (!native::u64(std::move(read_1), 0, key, operation_failure)) {
            return false;
        }
        if (key >> 63) {
            qcodex::asset_readers::ff24::catalog_detail::ResolvedRecord external;
            if (!this->dependencies.resolve(11, key, external, operation_failure)) {
                return false;
            }
            source = external.source;
            at = external.header;
            qcodex::asset_readers::ff24::native::ByteSpan read_2;
            if (!source->records.bytes(at, 8, read_2, operation_failure)) {
                return false;
            }
            std::uint64_t read_3;
            if (!native::u64(std::move(read_2), 0, read_3, operation_failure)) {
                return false;
            }
            key = read_3;
        }
        const auto logical = std::format("{:016x}", key & 0x7fffffffffffffff);
        const auto found = std::ranges::find(prepared_appearance.materials, logical, &asset::MaterialData::logical_key);
        if (found != prepared_appearance.materials.end()) {
            operation_output = static_cast<std::uint32_t>(found - prepared_appearance.materials.begin());
            return true;
        }
        const bool inspect_shader_body = this->purpose == MaterialReadPurpose::preview && this->options.shaders &&
            !this->options.images && !this->options.preview_instance;
        native::MaterialFields reader(this->dependencies, inspect_shader_body ? &this->programs : nullptr, this->cancel);
        native::MaterialSnapshot fields;
        if (!reader.read(source->records, at, fields, operation_failure)) {
            return false;
        }
        const auto &material = source->records.material_layout();
        native::ByteSpan header;
        if (!source->records.bytes(at, material.root.size, header, operation_failure)) {
            return false;
        }
        asset::MaterialData description;
        std::uint64_t read_4;
        if (!native::u64(header, material.root.at("registered_asset_key"), read_4, operation_failure)) {
            return false;
        }
        description.logical_key = std::format("{:016x}", read_4 & 0x7fffffffffffffff);
        const auto count = header[material.root.count_at("images")];
        std::optional<std::size_t> table;
        if (count) {
            std::optional<std::size_t> value;
            if (!source->records.resolve(at + material.root.at("images"),
                    std::size_t(count) * material.image.size,
                    value,
                    operation_failure)) {
                return false;
            }
            table = value;
        }
        for (std::uint32_t slot = 0; slot < count; ++slot) {
            if ((this->cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            native::MaterialImageEvidence evidence;
            asset::MaterialTextureSlot texture_slot{slot, {}, {}};
            diagnostics::Failure image_failure;
            const auto read_slot = [&]() -> bool {
                std::optional<std::size_t> image;
                if (table) {
                    std::optional<std::size_t> value;
                    if (!source->records.resolve_asset(*table + slot * material.image.size + material.image.at("asset"),
                            21,
                            source->records.root_layout(21).size,
                            value,
                            image_failure)) {
                        return false;
                    }
                    image = value;
                }
                if (!image) {
                    image_failure = diagnostics::Failure{"missing_dependency",
                        qcodex::localization::message(
                            "message.materials.declared_iw_ff24_material_image_reference_is_null")};
                    return false;
                }
                auto image_source = source;
                auto image_at = *image;
                native::ByteSpan key_bytes;
                if (!source->records.bytes(
                        image_at + source->records.image_layout().coordinates.asset_key, 8, key_bytes, image_failure)) {
                    return false;
                }
                std::uint64_t image_key_word;
                if (!native::u64(key_bytes, 0, image_key_word, image_failure)) {
                    return false;
                }
                evidence.header.assign(key_bytes.begin(), key_bytes.end());
                if (image_key_word >> 63) {
                    evidence.import_header = evidence.header;
                    qcodex::asset_readers::ff24::catalog_detail::ResolvedRecord external;
                    if (!this->dependencies.resolve(21, image_key_word, external, image_failure)) {
                        return false;
                    }
                    image_source = external.source;
                    image_at = external.header;
                }
                const auto &layout = image_source->records.image_layout().coordinates;
                native::ByteSpan image_header;
                if (!image_source->records.bytes(image_at, layout.root_size, image_header, image_failure)) {
                    return false;
                }
                std::vector<native::MaterialByteArray> stream_rows;
                const auto stream_count = image_header[layout.stream_count];
                if (stream_count) {
                    const auto row_bytes = std::size_t(stream_count) * layout.stream_stride;
                    std::optional<std::size_t> array;
                    if (!image_source->records.resolve(
                            image_at + layout.source_slots[1], row_bytes, array, image_failure)) {
                        return false;
                    }
                    if (!array) {
                        image_failure = diagnostics::Failure{"missing_dependency",
                            qcodex::localization::message(
                                "message.materials.iw_ff24_material_image_row_array_is_null")};
                        return false;
                    }
                    native::ByteSpan bytes;
                    if (!image_source->records.bytes(*array, row_bytes, bytes, image_failure)) {
                        return false;
                    }
                    stream_rows.reserve(stream_count);
                    for (std::size_t n = 0; n < stream_count; ++n) {
                        const auto row = bytes.subspan(n * layout.stream_stride, layout.stream_stride);
                        stream_rows.emplace_back(row.begin(), row.end());
                    }
                }
                evidence.header.assign(image_header.begin(), image_header.end());
                evidence.stream_rows = std::move(stream_rows);
                if (layout != native::legacy_image_coordinates()) {
                    evidence.source_layout = layout;
                }
                qcodex::asset_readers::ff24::native::ImageInput input;
                if (!native::image_input(image_source->records, image_at, input, image_failure)) {
                    return false;
                }
                asset::ImageData read_6;
                if (!native::describe_image(input, read_6, image_failure)) {
                    return false;
                }
                const auto image_key = std::move(read_6).logical_key;
                const auto existing =
                    std::ranges::find(prepared_appearance.images, image_key, [](const asset::MaterialImage &value) {
                    return value.description.logical_key;
                });
                const auto index = static_cast<std::uint32_t>(existing - prepared_appearance.images.begin());
                if (existing == prepared_appearance.images.end()) {
                    asset::MaterialImage value;
                    if (!image_payload(input, this->parent, index, value.payload, image_failure)) {
                        return false;
                    }
                    asset::ImageData read_7;
                    if (!native::describe_image(input, read_7, image_failure)) {
                        return false;
                    }
                    value.description = std::move(read_7);
                    value.diagnostic = value.description.diagnostic;
                    prepared_appearance.images.push_back(std::move(value));
                }
                texture_slot.image = index;
                return true;
            };
            if (!read_slot()) {
                // 图像依赖不可用不撤销已核验的材质身份；原始声明和每个图像槽独立保留。
                if (this->purpose == MaterialReadPurpose::export_fields ||
                    (image_failure.code != "ambiguous_dependency" && image_failure.code != "semantic_unknown" &&
                        image_failure.code != "missing_dependency" &&
                        image_failure.code != "dependency_index_pending" &&
                        image_failure.code != "dependency_index_incomplete" &&
                        image_failure.code != "dependency_index_stale")) {
                    operation_failure = image_failure;
                    return false;
                }
                texture_slot.diagnostic = asset::DataDiagnostic{
                    image_failure.code, std::format("FF24 image kind 21 slot {}: ", slot) + image_failure.message};
            }
            fields.images.push_back(std::move(evidence));
            description.texture_slots.push_back(std::move(texture_slot));
        }
        if (this->purpose == MaterialReadPurpose::preview) {
            description.native_read_only_blend = native_read_only_blend(fields);
            fields.world_reference = this->world_reference;
            native::MaterialAdmission read_8;
            if (!native::material_program_admission(
                    fields, this->options.shaders || this->options.images, read_8, operation_failure)) {
                return false;
            }
            fields.rule_admission = std::move(read_8);
            if ((native::native_primary_light_material(fields) ||
                    native::native_layered_transmission_material(fields) ||
                    native::native_absorption_film_material(fields)) &&
                !prepare_native_light(NativeLightImage::brdf_energy, operation_failure)) {
                return false;
            }
            if ((native::native_height_thin_film_material(fields) ||
                    native::native_layered_transmission_film_material(fields) ||
                    native::native_absorption_film_sampling_material(fields) ||
                    native::native_weapon_pair_film_material(fields) ||
                    native::native_weapon_optical_film_material(fields)) &&
                !prepare_native_light(NativeLightImage::thin_film, operation_failure)) {
                return false;
            }
            if ((native::native_eye_primary_material(fields) || native::native_compact_eye_primary_material(fields) ||
                    fields.rule_admission.program == "world_d591_reference") &&
                !prepare_native_light(NativeLightImage::eye_irradiance, operation_failure)) {
                return false;
            }
        } else {
            fields.rule_admission.form = native::MaterialAdmission::Form::export_fields;
            fields.rule_admission.detail = localization::render(
                localization::message(
                    "message.materials.native_export_consumes_original_fields_independently_of_mother_material_adaptation"),
                "en");
        }
        if (purpose == MaterialReadPurpose::preview &&
            (fields.rule_admission.program == "world_2b24_reference" ||
                fields.rule_admission.program == "world_d2d_masked_reference" ||
                fields.rule_admission.program == "world_fe11_reference" ||
                fields.rule_admission.program == "world_d591_reference") &&
            !prepare_native_light(NativeLightImage::source37_noise, operation_failure)) {
            return false;
        }
        if (!native::retain_material_snapshot(fields, description.payload, operation_failure)) {
            return false;
        }
        const auto index = static_cast<std::uint32_t>(prepared_appearance.materials.size());
        prepared_appearance.materials.push_back(std::move(description));
        this->material_snapshots.push_back(std::move(fields));
        operation_output = index;
        return true;
    }
    bool MaterialReader::prepare_native_light(NativeLightImage requested_image, diagnostics::Failure &failure) {
        const bool noise = requested_image == NativeLightImage::source37_noise;
        const bool eye = requested_image == NativeLightImage::eye_irradiance;
        const bool film = requested_image == NativeLightImage::thin_film;
        auto &requested = noise ? source37_noise_requested
            : film              ? film_light_requested
            : eye               ? eye_light_requested
                                : native_light_requested;
        auto &diagnostic = noise ? native_light.source37_diagnostic
            : film               ? native_light.film_diagnostic
            : eye                ? native_light.eye_diagnostic
                                 : native_light.diagnostic;
        auto &output_image = noise ? native_light.source37_noise
            : film                 ? native_light.film_lut
            : eye                  ? native_light.eye_irradiance
                                   : native_light.energy_lut;
        const auto image_key = noise ? 0x5a1b2c31bb3f5b2bull
            : film                   ? 0x4d8094f355ea14beull
            : eye                    ? 0x0c44c823e5d6e09eull
                                     : 0x7b69f2f477f6be11ull;
        const auto label = noise ? "FF24 source37" : film ? "FF24 source34" : eye ? "FF24 source80" : "FF24 source33";
        if (requested) {
            return true;
        }
        requested = true;
        // 三个 cod23 literal 分别沿 native hash/image+0x10 发布到 SourceInput+2270+source*4。
        ResolvedRecord record;
        if (!dependencies.resolve(21, image_key, record, failure)) {
            if (failure.code != "ambiguous_dependency" && failure.code != "semantic_unknown" &&
                failure.code != "missing_dependency" && failure.code != "dependency_index_pending" &&
                failure.code != "dependency_index_incomplete" && failure.code != "dependency_index_stale") {
                return false;
            }
            diagnostic = asset::DataDiagnostic{failure.code, failure.message};
            failure = {};
            return true;
        }
        native::ImageInput input;
        asset::ImageData description;
        if (!native::image_input(record.source->records, record.header, input, failure) ||
            !native::describe_image(input, description, failure)) {
            return false;
        }
        if (description.logical_key != std::format("{:016x}", image_key) ||
            description.width !=
                (noise ? 256u
                        : eye ? 128u
                              : 64u) ||
            description.height != (noise ? 256u : 64u) || description.depth != (eye ? 128u : 1u) ||
            description.array_layers != 1 || description.mip_count != (film ? 7u : 1u) ||
            description.dimension != (eye ? asset::ImageDimension::d3 : asset::ImageDimension::d2) ||
            description.dxgi_format !=
                (film ? 99u
                        : eye ? 54u
                              : 28u) ||
            description.srgb != film) {
            diagnostic = asset::DataDiagnostic{"invalid_image_resource",
                noise      ? "FF24 source37 requires its own256x256 single-mip linear RGBA8_UNORM image"
                    : film ? "FF24 source34 requires its own native 64x64 seven-mip BC7_SRGB thin-film LUT"
                    : eye  ? "FF24 source80 requires its native 128x64x128 single-mip linear R16_FLOAT volume"
                           : "FF24 source33 requires its native 64x64 single-mip linear RGBA8_UNORM LUT"};
            return true;
        }
        const auto existing = std::ranges::find(
            prepared_appearance.images, description.logical_key, [](const asset::MaterialImage &image) {
            return image.description.logical_key;
        });
        const auto index = static_cast<std::uint32_t>(existing - prepared_appearance.images.begin());
        if (existing != prepared_appearance.images.end()) {
            native::ImageInput retained;
            if (!image_input(*existing, parent, index, retained, failure)) {
                return false;
            }
            if (retained.layout() != input.layout() || retained.header != input.header ||
                retained.streams != input.streams || retained.resident != input.resident) {
                diagnostic = asset::DataDiagnostic{"ambiguous_dependency",
                    std::format("{} key collides with a different retained native image definition", label)};
                return true;
            }
        } else {
            asset::MaterialImage image;
            if (!image_payload(input, parent, index, image.payload, failure)) {
                return false;
            }
            image.description = std::move(description);
            image.diagnostic = image.description.diagnostic;
            prepared_appearance.images.push_back(std::move(image));
        }
        output_image = index;
        if (film) {
            // 55A40F2 只证 bias 注册默认 +0；573C956 实读动态对象+28。
            // 七 mip 的 SRV 范围和该 s2 bias 未由本次来源请求供应，不能借 source33 的单 mip 资格。
            diagnostic = asset::DataDiagnostic{"native_runtime_input_unavailable",
                "FF24 source34 asset and dependency are retained, but its native SRV mip/sRGB view and dynamic s2 mip bias are not supplied by this source request. Explicit LOD0 still honors sampler bias; no single-mip or zero-bias substitution is made"};
        }
        return true;
    }
    bool MaterialReader::world_auxiliary_only(std::uint32_t material) const {
        const auto &source = material_snapshots.at(material);
        if (!source.techset || source.techset->key != "1180525e679b2484" || source.techset->techniques.size() != 1 ||
            !source.techset->techniques.front() || !source.table_28.empty() || !source.table_38.empty() ||
            !source.values.empty() || !source.images.empty()) {
            return false;
        }
        const auto &technique = *source.techset->techniques.front();
        // 原 waterbody.hlsl 仅向 RG 辅助目标写入打包后的法线和 UV。
        return technique.kind == 17 && technique.shaders.size() == 4 && technique.shaders[0] &&
            technique.shaders[0]->stage == "vs" && !technique.shaders[1] && !technique.shaders[2] &&
            technique.shaders[3] && technique.shaders[3]->stage == "ps";
    }
    bool MaterialReader::sky_program(std::shared_ptr<const LoadedSource> owner,
        std::size_t header,
        bool sequence,
        SkyProgram &output,
        diagnostics::Failure &failure) {
        std::uint32_t index;
        if (!read(std::move(owner), header, index, failure)) {
            return false;
        }
        constexpr std::string_view sequence_techset = "2286020ac9842fb1";
        constexpr std::array<std::string_view, 2> material_techsets{"64d975d53aac7c37", "7c011bef25792651"};
        const auto &snapshot = material_snapshots.at(index);
        native::rules::Input input(snapshot);
        const auto *technique = input.technique(24);
        // 两个 lib/sky.hlsl 程序在普通色彩分支使用同一主图和增益。第二个程序的附加图只参与 cb3[19].w
        // 低两位选中的分支，普通色彩分支在此值为零时输出主图的 RGB。
        const bool atlas_program = snapshot.techset && technique &&
            (sequence ? snapshot.techset->key == sequence_techset
                      : std::ranges::contains(material_techsets, snapshot.techset->key)) &&
            std::ranges::any_of(technique->shaders, [](const auto &shader) {
                return shader && shader->stage == "ps";
            });
        if (!atlas_program) {
            failure = {"unsupported_material", "FF24 collision map sky does not declare a verified atlas techset"};
            return false;
        }
        if (!input.initialize(failure)) {
            return false;
        }
        native::rules::Block constant;
        native::rules::RuleFailure issue;
        if (!input.constant(99, 36, constant, issue)) {
            if (const auto *source_issue = std::get_if<diagnostics::Failure>(&issue)) {
                failure = *source_issue;
            } else {
                failure = {"unsupported_layout", std::get<native::rules::Issue>(issue).detail};
            }
            return false;
        }
        std::uint32_t bits;
        if (!native::u32(constant, 0, bits, failure)) {
            return false;
        }
        const auto gain = std::bit_cast<float>(bits);
        if (!std::isfinite(gain) || gain < 0) {
            failure = {"invalid_content", "FF24 sky material radiance value is negative or nonfinite"};
            return false;
        }
        SkyProgram result;
        result.radiance = gain;
        if (!sequence) {
            // lib/sky.hlsl 的 PS24 读取 t0 字节 40 的 bit0 和字节 52 的图像描述符。
            std::uint32_t packing, image_slot;
            if (!native::u32(constant, 4, packing, failure)) {
                return false;
            }
            if (!input.texture(74, 52, image_slot, issue)) {
                if (const auto *source_issue = std::get_if<diagnostics::Failure>(&issue)) {
                    failure = *source_issue;
                } else {
                    failure = {"unsupported_layout", std::get<native::rules::Issue>(issue).detail};
                }
                return false;
            }
            result.image_slot = image_slot;
            if ((packing & 1u) == 0) {
                result.projection = asset::SceneSkyProjection::packed_hemispheres;
            }
        }
        output = result;
        return true;
    }
    namespace {
        namespace iw_model = qcodex::asset_readers::model;

        /** @brief 从已核验的 95E World 程序取 R0/R4 和静态主 UV 参数。 */
        std::optional<iw_model::BasicMaterialInput> basic_world_slot_input(const native::MaterialSnapshot &fields,
            const asset::MaterialData &source,
            std::size_t image_count) {
            const auto &admission = fields.rule_admission;
            if (!fields.world_reference ||
                fields.world_reference->policy != native::world_material_reference_policy ||
                admission.gate != "native_world95e_reference_inputs" || fields.table_28.size() != 32u ||
                fields.table_38.size() != 30u) {
                return {};
            }
            native::rules::Input native_input{fields};
            diagnostics::Failure failure;
            if (!native_input.initialize(failure)) {
                return {};
            }
            const auto *color = native_input.technique(24u);
            const auto *depth = native_input.technique(0u);
            if (!color || !depth) {
                return {};
            }
            const std::array stage_keys{native::rules::native_stage_key(*color, "ps"),
                native::rules::native_stage_key(*color, "vs"),
                native::rules::native_stage_key(*depth, "ps"),
                native::rules::native_stage_key(*depth, "vs")};
            constexpr std::array<std::uint64_t, 4> world_stages{
                0x2dc688766dca36dfull, 0x41e3fba6d846ce41ull, 0x7d42a120b1b2ec75ull, 0x19d2c010d6db266full};
            if (stage_keys != world_stages) {
                return {};
            }
            native::rules::RuleFailure issue;
            native::rules::State state;
            if (!native::rules::state(*color, state, issue) || state.blend != "opaque") {
                return {};
            }
            native::rules::State depth_state;
            std::uint32_t packet_bytes;
            if (!fields.descriptor_word(packet_bytes, failure) || packet_bytes != 644u ||
                !native::rules::state(*depth, depth_state, issue) || !depth_state.depth_write ||
                depth_state.color_mask != 1u) {
                return {};
            }
            const auto words = [&](std::uint8_t resource, std::size_t offset, auto &out) {
                native::rules::Block block;
                if (!native_input.constant(resource, offset, block, issue)) {
                    return false;
                }
                for (std::size_t lane = 0; lane < out.size(); ++lane) {
                    if (!native::u32(block, lane * 4u, out[lane], failure)) {
                        return false;
                    }
                }
                return true;
            };
            std::array<std::uint32_t, 4> control{}, coefficients{}, tint{}, uv{};
            if (!words(0u, 36u, control) || !words(4u, 100u, coefficients) || !words(12u, 228u, tint) ||
                !words(16u, 292u, uv) || control[1] != 0u || (coefficients[0] & 0xffff0000u) != 0x01010000u ||
                (uv[1] >> 16u) != 0u || uv[2] != 0u || uv[3] != 0x3c003c00u) {
                return {};
            }
            // 95E 色通道的起始层使用主 UV、R0/R4；角向和后续层有各自的计算分支。
            if ((control[0] & ~0x206000u) != 0x01c00830u) {
                return {};
            }
            const auto image = [&](std::uint8_t resource, std::size_t offset) -> std::optional<std::uint32_t> {
                std::uint32_t slot;
                if (!native_input.texture(resource, offset, slot, issue) || slot >= source.texture_slots.size()) {
                    return {};
                }
                const auto index = source.texture_slots[slot].image;
                return index && *index < image_count ? index : std::nullopt;
            };
            const auto start = 36u + 16u * fields.table_38.size();
            const auto color_image = image(0u, start);
            if (!color_image) {
                return {};
            }
            const auto half = [](std::uint32_t value) {
                return iw_model::half_float(static_cast<std::uint16_t>(value));
            };
            iw_model::BasicMaterialInput input;
            input.color = *color_image;
            input.two_sided = state.two_sided;
            input.normal_expected = true;
            input.normal = image(4u, start + 16u);
            input.scale = {half((control[2] << 4u) & 32752u), half((control[2] >> 7u) & 32752u)};
            input.angle = half((control[2] >> 22u) << 5u);
            input.offset = {half(control[3]), half(control[3] >> 16u)};
            for (std::size_t lane = 0; lane < input.tint.size(); ++lane) {
                const auto channel = float((tint[0] >> (lane * 8u)) & 255u) / 255.0f;
                input.tint[lane] = channel * channel;
            }
            input.reflectance_word = coefficients[0];
            input.normal_word = coefficients[1];
            input.issues.push_back({material::IssueSeverity::warning,
                "algorithm",
                "native_slot_world95e_layers_omitted",
                "world_surface",
                "The World95e preview uses the original base layer; later layer blending, angular response and native environment consumers are omitted"});
            return input;
        }
    }

    bool MaterialReader::prepare(diagnostics::Failure &operation_failure, const asset::ModelGeometry *model) {
        return prepare_meshes(
            model ? std::span<const asset::MeshData>(model->meshes) : std::span<const asset::MeshData>{},
            operation_failure,
            model);
    }
    bool MaterialReader::prepare_meshes(std::span<const asset::MeshData> meshes,
        diagnostics::Failure &failure,
        const asset::ModelGeometry *model,
        const asset::SceneGeometry *scene) {
        std::vector<std::optional<iw_model::BasicMaterialInput>> basic_inputs;
        if (this->options.images && (model || scene) && this->purpose == MaterialReadPurpose::preview) {
            basic_inputs.resize(prepared_appearance.materials.size());
        }
        if (this->options.images) {
            std::vector<bool> needed(prepared_appearance.images.size(),
                meshes.empty() || this->options.all_images || this->purpose == MaterialReadPurpose::export_fields);
            for (std::size_t n = 0; n < basic_inputs.size(); ++n) {
                const auto &snapshot = material_snapshots[n];
                const auto &appearance = prepared_appearance.materials[n];
                basic_inputs[n] = scene ? basic_world_slot_input(snapshot, appearance, needed.size())
                                        : native::rules::basic_model_preview_input(snapshot, appearance, needed.size());
                if (basic_inputs[n]) {
                    const auto &input = *basic_inputs[n];
                    needed[input.color] = true;
                    if (input.normal) {
                        needed[*input.normal] = true;
                    }
                }
            }
            if (!meshes.empty() && this->purpose == MaterialReadPurpose::preview) {
                for (std::size_t n = 0; n < prepared_appearance.materials.size(); ++n) {
                    for (const auto &slot : prepared_appearance.materials[n].texture_slots) {
                        bool required = false;
                        if (slot.image &&
                            !native::material_needs_image(this->material_snapshots[n], slot.index, required, failure)) {
                            return false;
                        }
                        if (slot.image && required) {
                            if (*slot.image >= needed.size()) {
                                failure = {"invalid_content", "Material image reference is out of range"};
                                return false;
                            }
                            needed[*slot.image] = true;
                        }
                    }
                }
            }
            if (native_light.source37_noise) {
                needed[*native_light.source37_noise] = true;
            }
            if (native_light.energy_lut) {
                needed[*native_light.energy_lut] = true;
            }
            if (native_light.eye_irradiance) {
                needed[*native_light.eye_irradiance] = true;
            }
            if (native_light.film_lut) {
                needed[*native_light.film_lut] = true;
            }
            for (std::uint32_t index = 0; index < prepared_appearance.images.size(); ++index) {
                if (!needed[index]) {
                    continue;
                }
                if (this->cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                auto &image = prepared_appearance.images[index];
                native::ImageInput input;
                if (!image_input(image, this->parent, index, input, failure)) {
                    return false;
                }
                auto read = this->image_options;

                if (native_light.energy_lut == index || native_light.eye_irradiance == index ||
                    native_light.film_lut == index || native_light.source37_noise == index) {
                    // 保留真实 mip0 输入；film 的七 mip 描述及完整原生 ImageInput 不折叠成单 mip 资格。
                    read.mip = 0;
                    read.native_max_edge.reset();
                    read.max_edge = 0;
                    read.tone_map = false;
                }
                read.stream_progress = this->options.stream_progress;
                asset::ImageData decoded;
                if (!read_image(input,
                        this->game,
                        read,
                        this->cdn,
                        this->decoder,
                        this->streams,
                        this->lease,
                        decoded,
                        failure,
                        this->cancel)) {
                    return false;
                }
                image.description = std::move(decoded);
                image.diagnostic = image.description.diagnostic;
            }
        }
        if (this->purpose == MaterialReadPurpose::export_fields) {
            for (std::size_t n = 0; n < prepared_appearance.materials.size(); ++n) {
                if (this->material_snapshots[n].techset_diagnostic) {
                    const auto &diagnostic = *this->material_snapshots[n].techset_diagnostic;
                    prepared_appearance.materials[n].diagnostics.push_back({diagnostic.code, diagnostic.message});
                }
            }
            return true;
        }
        bindings.clear();
        bindings.reserve(prepared_appearance.materials.size());
        for (std::uint32_t index = 0; index < prepared_appearance.materials.size(); ++index) {
            if (this->cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            auto &description = prepared_appearance.materials[index];
            const auto &fields = this->material_snapshots[index];
            const auto &admission = fields.rule_admission;
            native::MaterialInstanceBinding binding;
            if (model) {
                const native::ModelMaterialSource source{*model, prepared_appearance.model_slots, index};
                if (!native::material_instance(fields,
                        description,
                        prepared_appearance.images,
                        this->game.identity,
                        binding,
                        failure,
                        &source,
                        &native_light)) {
                    return false;
                }
            } else if (!native::material_instance(fields,
                           description,
                           prepared_appearance.images,
                           this->game.identity,
                           binding,
                           failure,
                           nullptr,
                           &native_light)) {
                return false;
            }
            if (admission.state == "candidate") {
                if (binding.resolution.diagnostic) {
                    description.diagnostics.push_back(*binding.resolution.diagnostic);
                }
            } else if (admission.state == "not_requested") {
                description.diagnostics.push_back({"not_requested", admission.detail});
            } else {
                if (binding.resolution.diagnostic) {
                    description.diagnostics.push_back(*binding.resolution.diagnostic);
                }
            }
            if (fields.techset_diagnostic) {
                const auto &diagnostic = *fields.techset_diagnostic;
                description.diagnostics.push_back({diagnostic.code, diagnostic.message});
            }
            asset::MaterialAdaptation adaptation;
            adaptation.candidates.push_back(std::move(binding.resolution));
            if (index < basic_inputs.size() && basic_inputs[index] &&
                adaptation.candidates.front().source_preparation != asset::MaterialSourcePreparation::ready) {
                if (auto basic = iw_model::basic_material_preview(
                        *basic_inputs[index], description, prepared_appearance.images, adaptation.candidates.front())) {
                    adaptation.selected = adaptation.candidates.size();
                    adaptation.candidates.push_back(std::move(*basic));
                }
            }
            description.adaptation = std::move(adaptation);
            bindings.push_back(std::move(binding.inspection));
        }
        if (!meshes.empty()) {
            for (auto &slot : prepared_appearance.model_slots) {
                if (!slot.material) {
                    continue;
                }
                if (*slot.material >= prepared_appearance.materials.size() ||
                    *slot.material >= this->material_snapshots.size()) {
                    failure = {"invalid_content", "Material slot reference is out of range"};
                    return false;
                }
                const auto &data = prepared_appearance.materials[*slot.material];
                if (!data.adaptation || data.adaptation->selected >= data.adaptation->candidates.size()) {
                    failure = {"invalid_content", "Material adaptation reference is out of range"};
                    return false;
                }
                const auto &selected = data.adaptation->candidates[data.adaptation->selected];
                if (!selected.instance || selected.source_preparation != asset::MaterialSourcePreparation::ready) {
                    continue;
                }
                for (std::uint32_t mesh_index = 0; mesh_index < meshes.size(); ++mesh_index) {
                    const auto &mesh = meshes[mesh_index];
                    if (mesh.material_slot != slot.slot) {
                        continue;
                    }
                    if (this->cancel.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (selected.instance->algorithm == iw_model::basic_material_algorithm) {
                        if (auto vertex = iw_model::basic_material_vertices(mesh, mesh_index, *selected.instance)) {
                            slot.vertex_candidates.push_back(std::move(*vertex));
                        }
                        continue;
                    }
                    asset::MaterialVertexPreparation vertex;
                    vertex.mesh_index = mesh_index;
                    vertex.selected = true;
                    vertex.algorithm = selected.instance->algorithm;
                    vertex.program = selected.instance->program;
                    vertex.rule_id = selected.instance->matched ? selected.instance->matched->rule_id : "";
                    material::VertexMaterialInputs inputs;
                    diagnostics::Failure input_failure;
                    bool prepared = native::material_vertices(this->material_snapshots[*slot.material].rule_admission,
                        mesh,
                        inputs,
                        input_failure,
                        this->world_reference ? &*this->world_reference : nullptr);
                    if (prepared && vertex.program == "world_d591_reference") {
                        asset::MaterialInstancePreparations instances;
                        prepared = native::worldd591_material_instances(this->material_snapshots[*slot.material],
                            mesh,
                            scene,
                            mesh_index,
                            instances,
                            input_failure);
                        if (prepared) {
                            vertex.instance_channels = 2;
                            vertex.instances =
                                std::make_shared<const asset::MaterialInstancePreparations>(std::move(instances));
                        }
                    }
                    if (prepared) {
                        vertex.inputs = material::retain_vertex_inputs(std::move(inputs));
                    } else {
                        vertex.diagnostic = asset::DataDiagnostic{input_failure.code, input_failure.message};
                    }
                    slot.vertex_candidates.push_back(std::move(vertex));
                }
            }
        }
        return true;
    }
    bool MaterialReader::inspection(std::uint32_t index, std::string &output, diagnostics::Failure &failure) const {
        if (index >= this->material_snapshots.size() || index >= prepared_appearance.materials.size() ||
            index >= bindings.size()) {
            failure = {"invalid_content", "Material inspection index is out of range"};
            return false;
        }
        const auto &adaptation = prepared_appearance.materials[index].adaptation;
        if (!adaptation || adaptation->candidates.empty()) {
            failure = {"invalid_content", "Material inspection has no adaptation"};
            return false;
        }
        const auto &selected = adaptation->candidates[0];
        const auto &fields = this->material_snapshots[index];
        return dump_value(
            MaterialInspection{"native",
                "ff24.material-fields/2",
                index,
                &fields,
                {fields.techset ? std::optional{fields.techset->key} : std::nullopt},
                &bindings[index],
                {selected.source_preparation == asset::MaterialSourcePreparation::ready ? "source_prepared"
                        : fields.rule_admission.state == "not_requested"                ? "not_requested"
                                                                                        : "unavailable"}},
            output,
            failure);
    }

    std::vector<std::uint32_t> MaterialReader::projected_weather_receivers() const {
        // 原公共表面技法集的 technique 22/23 消费投影深度和表面天气。
        constexpr std::string_view receiver_techset = "49629deeb5c9ce2a";
        std::vector<std::uint32_t> receivers;
        for (std::uint32_t i = 0; i < material_snapshots.size(); ++i) {
            const auto &snapshot = material_snapshots[i];
            if (snapshot.techset && snapshot.techset->key == receiver_techset &&
                std::ranges::any_of(snapshot.techset->techniques, [](const auto &technique) {
                    return technique && (technique->kind == 22 || technique->kind == 23) &&
                        std::ranges::any_of(technique->shaders, [](const auto &shader) {
                            return shader && shader->stage == "ps";
                        });
                })) {
                receivers.push_back(i);
            }
        }
        return receivers;
    }

    bool MaterialReader::take(
        asset::AppearanceData &operation_output, diagnostics::Failure &operation_failure, bool inspect) {
        if (inspect) {
            for (std::uint32_t n = 0; n < prepared_appearance.materials.size(); ++n) {
                if ((this->cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                std::string read_1;
                if (!inspection(n, read_1, operation_failure)) {
                    return false;
                }
                prepared_appearance.materials[n].inspection_json = std::move(read_1);
            }
        }
        operation_output = std::move(prepared_appearance);
        return true;
    }
    bool material(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &game,
        const asset::AssetRef &ref,
        const asset::MaterialReadOptions &options,
        const native::CdnStore &cdn,
        asset::SourceMaterial &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const catalog::IReferences *references) try {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        qcodex::asset_readers::ff24::catalog_detail::Occurrence selected;
        if (!occurrence(ref, selected, operation_failure)) {
            return false;
        }
        if (selected.kind != 11) {
            operation_failure = diagnostics::Failure{"unsupported_asset",
                qcodex::localization::message("message.materials.iw_ff24_occurrence_is_not_a_material")};
            return false;
        }
        qcodex::compression::Oodle decoder;
        if (!compression::Oodle::open(decoder, operation_failure, cancel)) {
            return false;
        }
        std::shared_ptr<const qcodex::asset_readers::ff24::catalog_detail::LoadedSource> root;
        if (!load_records(cpu_cache, game, ref, decoder, root, operation_failure, cancel, selected.ordinal)) {
            return false;
        }
        asset::SourceMaterial result;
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
                if (!native::Streams::open(game.dependency_root, read_1, operation_failure, cancel)) {
                    return false;
                }
                streams = std::make_shared<native::Streams>(std::move(read_1));
            }
            qcodex::asset_readers::ff24::native::StreamData read_2;
            if (!streams->read(key, size, decoder, read_2, operation_failure, cancel)) {
                return false;
            }
            operation_output = std::move(read_2);
            return true;
        },
            cancel);
        Dependencies dependencies(cpu_cache, game, references, decoder, cancel);
        MaterialReader reader(game,
            result,
            options,
            cdn,
            decoder,
            streams,
            *lease,
            dependencies,
            programs,
            cancel,
            options.image_options,
            options.native_fields ? MaterialReadPurpose::export_fields : MaterialReadPurpose::preview);
        std::size_t read_1;
        if (!root->header(ref, read_1, operation_failure)) {
            return false;
        }
        std::uint32_t read_2;
        if (!reader.read(root, read_1, read_2, operation_failure)) {
            return false;
        }

        result.material = std::move(read_2);
        if (!reader.prepare(operation_failure)) {
            return false;
        }

        if (!options.native_fields) {
            std::string read_3_input_value;
            if (!reader.inspection(result.material, read_3_input_value, operation_failure)) {
                return false;
            }
            auto read_3 = std::move(read_3_input_value);
            result.inspection_json = std::move(read_3);
        }
        asset::AppearanceData read_4_input_value;
        if (!reader.take(read_4_input_value, operation_failure)) {
            return false;
        }
        auto read_4 = std::move(read_4_input_value);
        result.appearance = std::move(read_4);
        root.reset();
        for (const auto &[id, observation] : dependencies.observations()) {
            result.dependencies.push_back(observation.ref);
            if (!source_components(result, observation.receipt, operation_failure)) {
                return false;
            }

            lease->sources.push_back(observation.receipt.lease);
        }
        lease->streams = streams;
        if (!stream_components(result, *lease, operation_failure)) {
            return false;
        }

        result.lease = lease;
        if (!lease->verify(operation_failure)) {
            return false;
        }

        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;

    } catch (const std::system_error &e) {
        operation_failure = diagnostics::Failure{"io_error", io::error_message(e.code())};
        return false;

    } catch (const std::bad_alloc &) {
        operation_failure = diagnostics::Failure{
            "resource_limit", qcodex::localization::message("message.materials.iw_ff24_material_allocation_failed")};
        return false;
    }
    bool material_image(const source::SourceContext &game,
        const asset::SourceReceipt &source,
        const asset::MaterialImage &image,
        std::uint32_t index,
        const asset::ImageReadOptions &options,
        const native::CdnStore &cdn,
        asset::SourceMaterialImage &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) try {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!source.lease) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.materials.iw_ff24_image_source_lease_is_absent")};
            return false;
        }
        if (!source.lease->verify(operation_failure)) {
            return false;
        }

        native::ImageInput input;
        if (!image_input(image, source, index, input, operation_failure)) {
            return false;
        }
        qcodex::compression::Oodle decoder;
        if (!compression::Oodle::open(decoder, operation_failure, cancel)) {
            return false;
        }
        asset::SourceMaterialImage result;
        static_cast<asset::SourceReceipt &>(result) = source;
        result.image_index = index;
        result.image = image;
        auto lease = std::make_shared<ContentLease>();
        lease->sources.push_back(source.lease);
        std::shared_ptr<native::Streams> streams;
        asset::ImageData read_1;
        if (!read_image(input, game, options, cdn, decoder, streams, *lease, read_1, operation_failure, cancel)) {
            return false;
        }
        result.image.description = std::move(read_1);
        result.image.diagnostic = result.image.description.diagnostic;
        lease->streams = streams;
        if (!stream_components(result, *lease, operation_failure)) {
            return false;
        }

        result.lease = lease;
        if (!lease->verify(operation_failure)) {
            return false;
        }

        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;

    } catch (const std::system_error &e) {
        operation_failure = diagnostics::Failure{"io_error", io::error_message(e.code())};
        return false;

    } catch (const std::bad_alloc &) {
        operation_failure = diagnostics::Failure{"resource_limit",
            qcodex::localization::message("message.materials.iw_ff24_image_resource_allocation_failed")};
        return false;
    }
} // namespace qcodex::asset_readers::ff24::catalog_detail
