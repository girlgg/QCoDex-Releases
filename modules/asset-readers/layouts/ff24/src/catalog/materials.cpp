#include "../native/material_program_inputs.hpp"
#include <qcodex/cache/contracts.hpp>
#include <qcodex/localization/message.hpp>
#include "material_reader.hpp"
#include "types.hpp"
#include "content_lease.hpp"
#include "dependencies.hpp"
#include "../native/material_fields.hpp"
#include "../native/model_export.hpp"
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
                native::preview_inputs::State state;
                diagnostics::Failure failure;
                return native::preview_inputs::state(*technique, state, failure) && state.blend != "opaque" &&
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
        const bool fetch = this->purpose == MaterialReadPurpose::preview && this->options.shaders;
        native::MaterialFields reader(this->dependencies,
            fetch ? &this->programs : nullptr,
            this->options.images || this->options.preview_instance,
            this->cancel);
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
                evidence.source_layout = layout;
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
    bool MaterialReader::sky_inputs(std::shared_ptr<const LoadedSource> owner,
        std::size_t header,
        bool sequence,
        SkyInputs &output,
        diagnostics::Failure &failure) {
        std::uint32_t index;
        if (!read(std::move(owner), header, index, failure)) {
            return false;
        }
        native::preview_inputs::Input input(material_snapshots.at(index));
        if (!input.initialize(failure)) {
            return false;
        }
        const auto *pass = input.technique(24);
        if (!pass ||
            !std::ranges::any_of(pass->shaders,
                [](const auto &shader) {
            return shader && shader->stage == "ps";
        }) ||
            input.table38.empty() || (input.table38.front() & 255u) != 99u) {
            failure = {"unsupported_layout", "FF24 sky requires a pixel stage and radiance at offset 36"};
            return false;
        }
        const auto &constant = input.values.at(input.table38.front() >> 8u);
        std::uint32_t bits, packing;
        if (!native::u32(constant, 0, bits, failure) || !native::u32(constant, 4, packing, failure)) {
            return false;
        }
        SkyInputs result;
        result.radiance = std::bit_cast<float>(bits);
        if (!std::isfinite(result.radiance) || result.radiance < 0) {
            failure = {"invalid_content", "Invalid FF24 sky radiance"};
            return false;
        }
        if (!sequence) {
            if (input.table38.size() != 1 || input.table28.empty() || (input.table28.front() & 255u) != 74u) {
                failure = {"unsupported_layout", "FF24 sky image descriptor missing at offset 52"};
                return false;
            }
            result.image_slot = input.table28.front() >> 8u;
            if (!(packing & 1u)) {
                result.projection = asset::SceneSkyProjection::packed_hemispheres;
            }
        }
        output = result;
        return true;
    }

    bool MaterialReader::prepare(diagnostics::Failure &operation_failure) {
        return prepare_meshes({}, operation_failure, nullptr);
    }
    bool MaterialReader::prepare_meshes(asset::MeshView meshes,
        diagnostics::Failure &failure,
        const material::IProgramInputsResolver *resolver,
        const asset::SceneGeometry *scene) {
        if (!meshes.empty() && !resolver) {
            failure = {"material_config_invalid", "Missing material input resolver"};
            return false;
        }
        std::vector<std::optional<model::BasicMaterialInput>> basic_inputs;
        std::vector<asset::DataDiagnostic> issues;
        if (this->options.images && this->purpose == MaterialReadPurpose::preview) {
            issues.resize(prepared_appearance.materials.size());
            basic_inputs.resize(prepared_appearance.materials.size());
        }
        if (this->options.images) {
            std::vector<bool> masked(prepared_appearance.images.size());
            std::vector<bool> needed(prepared_appearance.images.size(),
                meshes.empty() || this->options.all_images || this->purpose != MaterialReadPurpose::preview);
            for (std::size_t n = 0; n < basic_inputs.size(); ++n) {
                const auto &snapshot = material_snapshots[n];
                const auto &appearance = prepared_appearance.materials[n];
                basic_inputs[n] = native::preview_inputs::basic_preview_input(
                    snapshot, appearance, needed.size(), scene != nullptr, issues[n]);
                if (basic_inputs[n]) {
                    const auto &input = *basic_inputs[n];
                    if (!input.constant_base) {
                        needed[input.color] = true;
                    }
                    if (input.emission) {
                        needed[*input.emission] = true;
                    }
                    if (input.extinction) {
                        for (const auto image : {input.extinction->absorption, input.extinction->thickness}) {
                            if (image) {
                                needed[*image] = true;
                            }
                        }
                    }
                    if (input.diffusion.image) {
                        needed[*input.diffusion.image] = true;
                    }
                    if (input.rgb_weight) {
                        needed[*input.rgb_weight] = true;
                    }
                    for (const auto &layer : input.layers) {
                        for (const auto image : {layer.color,
                                 layer.normal,
                                 layer.weight,
                                 layer.mask,
                                 layer.tint_mask,
                                 layer.diffusion.image}) {
                            if (image) {
                                needed[*image] = true;
                            }
                        }
                    }
                    if (input.coverage) {
                        needed[*input.coverage] = true;
                        if (input.camera_coverage) {
                            masked[*input.coverage] = true;
                            if (!input.constant_base) {
                                masked[input.color] = true;
                            }
                            if (input.diffusion.thickness_gain > 0.f) {
                                masked[*input.diffusion.image] = true;
                            }
                            if (input.normal) {
                                masked[*input.normal] = true;
                            }
                        }
                    }
                    if (input.normal) {
                        needed[*input.normal] = true;
                    }
                }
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
                const bool filtered = masked[index] && !read.mip && !read.native_mips;
                read.stream_progress = this->options.stream_progress;
                asset::ImageData decoded;
                const auto decode = [&](bool chain) {
                    read.native_mips = chain;
                    return read_image(input,
                        this->game,
                        read,
                        this->cdn,
                        this->decoder,
                        this->streams,
                        this->lease,
                        decoded,
                        failure,
                        this->cancel);
                };
                if (!decode(read.native_mips || filtered)) {
                    return false;
                }
                // 预览追加的粗级缺片时仍允许原选中级。显式完整链请求保持原有诊断。
                if (filtered && decoded.diagnostic &&
                    (decoded.diagnostic->code == "missing_stream" || decoded.diagnostic->code == "missing_cdn") &&
                    !decode(false)) {
                    return false;
                }
                const bool missing = decoded.diagnostic &&
                    (decoded.diagnostic->code == "missing_stream" || decoded.diagnostic->code == "missing_cdn");
                decoded.automatic_mip_upgrade = read.prefer_independent_part && !read.mip &&
                    decoded.dimension == asset::ImageDimension::d2 &&
                    (!read.native_max_edge || (std::max)(decoded.width, decoded.height) <= *read.native_max_edge) &&
                    (missing || decoded.selected_mip.value_or(0) > 0);
                image.description = std::move(decoded);
                image.diagnostic = image.description.diagnostic;
            }
        }
        if (this->purpose != MaterialReadPurpose::preview) {
            for (std::size_t n = 0; n < prepared_appearance.materials.size(); ++n) {
                if (this->material_snapshots[n].techset_diagnostic) {
                    const auto &diagnostic = *this->material_snapshots[n].techset_diagnostic;
                    prepared_appearance.materials[n].diagnostics.push_back({diagnostic.code, diagnostic.message});
                }
            }
            return true;
        }
        for (std::uint32_t index = 0; index < prepared_appearance.materials.size(); ++index) {
            if (this->cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            auto &description = prepared_appearance.materials[index];
            asset::MaterialResolution result;
            if (index < basic_inputs.size() && basic_inputs[index]) {
                if (auto preview =
                        model::basic_material_preview(*basic_inputs[index], description, prepared_appearance.images)) {
                    result = std::move(*preview);
                }
            }
            if (!result.instance && this->options.images) {
                result.source_preparation = asset::MaterialSourcePreparation::unavailable;
                result.diagnostic = index < issues.size() && !issues[index].code.empty()
                    ? std::move(issues[index])
                    : asset::DataDiagnostic{"native_slot_unavailable", "FF24 surface images are unavailable"};
                description.diagnostics.push_back(*result.diagnostic);
            }
            auto &adaptation = description.adaptation.emplace();
            adaptation.candidates.push_back(std::move(result));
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
                    const auto *basic = *slot.material < basic_inputs.size() && basic_inputs[*slot.material]
                        ? &*basic_inputs[*slot.material]
                        : nullptr;
                    if (auto vertex = model::basic_material_vertices(mesh,
                            mesh_index,
                            *selected.instance,
                            basic && basic->paired_depth,
                            basic ? basic->read_vertex_inputs : nullptr,
                            basic ? basic->sun_depth : std::nullopt)) {
                        std::string variant;
                        if (!resolver->select_variant(*selected.instance, variant, failure)) {
                            return false;
                        }
                        vertex->variant = variant;
                        slot.vertex_candidates.push_back(std::move(*vertex));
                    }
                }
            }
        }
        return true;
    }
    bool MaterialReader::inspection(std::uint32_t index, std::string &output, diagnostics::Failure &failure) const {
        if (index >= material_snapshots.size() || index >= prepared_appearance.materials.size()) {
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
                {selected.source_preparation == asset::MaterialSourcePreparation::ready ? "source_prepared"
                        : selected.source_preparation == asset::MaterialSourcePreparation::not_requested
                        ? "not_requested"
                        : "unavailable"}},
            output,
            failure);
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
        if (options.native_fields && !native::material_export_fields(result.appearance, operation_failure, cancel)) {
            return false;
        }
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
