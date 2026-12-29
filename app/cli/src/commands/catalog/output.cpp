#include <qcodex/application/catalog.hpp>
#include <qcodex/preview/window_previewer.hpp>
#include "output.hpp"
#include <qcodex/cli/commands.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <format>
#include <array>
#include "commands/names/presentation.hpp"

template<> struct glz::meta<qcodex::catalog::CatalogStatus> {
    using T = qcodex::catalog::CatalogStatus;
    static constexpr auto value = glz::object("assets",
        &T::assets,
        "catalog_id",
        &T::catalog_id,
        "complete",
        &T::complete,
        "freshness",
        &T::freshness,
        "full_scan",
        &T::full_scan,
        "generation",
        &T::generation,
        "identity_pending_sources",
        &T::identity_pending_sources,
        "objects",
        &T::objects,
        "query_indexes_ready",
        &T::query_indexes_ready,
        "scope",
        &T::scope,
        "source_errors",
        &T::source_errors,
        "sources",
        &T::sources);
};
namespace qcodex::cli::catalog_output {
    using Vec2 = std::array<double, 2>;
    using Vec3 = std::array<double, 3>;
    using Vec4 = std::array<double, 4>;
    /// @brief 旧输出在 float 运算结束后提升为 double；报告保留该数值，不按较短 float 文本重舍入。
    template<class T> struct ReportNumbers {
        using Type = T;
        static Type read(const T &value) {
            return value;
        }
    };
    template<std::floating_point T> struct ReportNumbers<T> {
        using Type = double;
        static Type read(T value) {
            return value;
        }
    };
    template<class T, std::size_t N> struct ReportNumbers<std::array<T, N>> {
        using Type = std::array<typename ReportNumbers<T>::Type, N>;
        static Type read(const std::array<T, N> &value) {
            Type result;
            for (std::size_t n = 0; n < N; ++n) {
                result[n] = ReportNumbers<T>::read(value[n]);
            }
            return result;
        }
    };
    template<class T> struct ReportNumbers<std::vector<T>> {
        using Type = std::vector<typename ReportNumbers<T>::Type>;
        static Type read(const std::vector<T> &value) {
            Type result;
            result.reserve(value.size());
            for (const auto &item : value) {
                result.push_back(ReportNumbers<T>::read(item));
            }
            return result;
        }
    };
    template<class T> struct ReportNumbers<std::optional<T>> {
        using Type = std::optional<typename ReportNumbers<T>::Type>;
        static Type read(const std::optional<T> &value) {
            return value ? Type{ReportNumbers<T>::read(*value)} : std::nullopt;
        }
    };
    template<class T> auto numbers(const T &value) {
        return ReportNumbers<T>::read(value);
    }
    struct Identity {
        std::string provider, game, build;
    };
    struct Payload {
        std::string provider, format;
        std::uint32_t version = 0;
        std::string hex;
    };
    using Reference = application::AssetReferenceDescription;
    struct Dictionary {
        std::string repository, branch;
        std::uint64_t generation = 0;
        bool ready = false;
        std::optional<DiagnosticPresentation> error;
    };
    struct Restriction {
        std::string reason, message;
    };
    struct Skin {
        const std::vector<std::array<std::uint16_t, 8>> *joints;
        std::vector<std::array<double, 8>> weights;
        std::optional<Restriction> reference_pose_only;
        const asset::WeightBlend *weight_blend = nullptr;
        bool dual_quaternion = false;
        bool frame_rebuild = false;
        bool frame_factors = false;
    };
    struct SubdivisionSummary {
        std::size_t vertices, triangles, face_points;
    };
    struct Mesh {
        std::uint32_t surface_index = 0, material_slot = 0;
        std::vector<Vec3> positions;
        std::optional<std::vector<Vec3>> normals;
        std::optional<std::vector<Vec4>> tangents;
        std::optional<std::vector<Vec2>> uvs;
        const std::vector<std::array<std::uint32_t, 3>> *triangles;
        std::optional<Skin> skin;
        Payload payload;
        std::optional<SubdivisionSummary> subdivision;
    };
    struct Parameter {
        std::string type;
        std::variant<std::vector<double>, std::vector<std::uint32_t>, std::vector<std::int32_t>> values;
    };
    struct Sampler {
        std::optional<std::string> address_u, address_v, address_w, filter;
    };
    struct Texture {
        std::uint32_t image = 0;
        std::optional<std::string> view;
        Sampler sampler;
    };
    struct StencilFace {
        int compare = 0, fail = 0, depth_fail = 0, pass = 0;
    };
    struct Stencil {
        std::uint32_t read_mask = 0, write_mask = 0;
        StencilFace front, back;
    };
    struct DepthStencil {
        bool depth_test = false, depth_write = false;
        int compare = 0;
        std::optional<Stencil> stencil;
    };
    struct State {
        std::optional<std::string> blend, depth;
        std::optional<bool> two_sided;
        std::optional<double> alpha_cutoff;
        std::optional<std::uint32_t> stencil_reference;
        std::optional<DepthStencil> depth_stencil;
    };
    struct Matched {
        std::string adapter, profile, rule_id, status;
        std::vector<std::string> evidence, notes;
    };
    struct MaterialSource {
        std::string provider, game, build, adapter_revision, format;
        std::uint32_t version = 0;
        std::string status, reason;
    };
    struct PreviewBasis {
        Vec2 point;
        Vec3 axis_signs;
        const std::vector<material::PreviewBasisFields> *outputs;
        bool paired_caps = false, duplicate_single = false;
        std::string note;
    };
    /// @brief 材质实例的声明输入与覆盖状态，保留原生类型而不运行预览规则。
    struct MaterialInstance {
        std::string algorithm, program, label;
        std::map<std::string, Parameter> params;
        std::map<std::string, Texture> textures;
        State state;
        std::optional<Matched> matched;
        std::optional<MaterialSource> source_record;
        std::vector<PreviewBasis> preview_geometry;
    };
    struct ConstantColors {
        Vec4 constant;
    };
    struct VertexColors {
        std::vector<Vec4> per_vertex;
    };
    struct VertexInputs {
        std::variant<ConstantColors, VertexColors> colors;
        std::vector<std::vector<Vec2>> texcoords;
        std::vector<std::vector<Vec4>> normal_transforms, material_values;
    };
    struct InstanceInputs {
        std::vector<Vec4> values;
    };
    struct InstancePreparation {
        std::string source;
        std::optional<std::uint32_t> placement;
        std::optional<InstanceInputs> inputs;
        std::optional<DiagnosticPresentation> diagnostic;
    };
    struct VertexCandidate {
        std::uint32_t mesh_index = 0;
        std::string rule_id, algorithm, program, variant;
        bool selected = false;
        std::optional<VertexInputs> inputs;
        std::optional<DiagnosticPresentation> diagnostic;
        std::uint32_t instance_channels = 0;
        std::vector<InstancePreparation> instances;
    };
    struct MaterialSlot {
        std::uint32_t slot = 0;
        std::optional<std::uint32_t> material;
        std::optional<DiagnosticPresentation> diagnostic;
        std::vector<VertexCandidate> vertex_candidates;
    };
    struct TextureSlot {
        std::uint32_t index = 0;
        std::optional<std::uint32_t> image;
        std::optional<DiagnosticPresentation> diagnostic;
    };
    struct MaterialCandidate {
        std::optional<std::uint32_t> technique;
        std::optional<MaterialInstance> instance;
        std::string source_preparation;
        std::optional<DiagnosticPresentation> diagnostic;
    };
    struct Adaptation {
        std::size_t selected = 0;
        std::vector<MaterialCandidate> candidates;
    };
    struct MaterialData {
        std::string logical_key;
        std::optional<std::string> name;
        std::vector<TextureSlot> texture_slots;
        std::vector<DiagnosticPresentation> diagnostics;
        Payload payload;
        std::optional<Adaptation> adaptation;
    };
    struct Image {
        std::string logical_key;
        std::optional<std::string> name;
        std::uint32_t width = 0, height = 0, depth = 0, layers = 0, mips = 0, dxgi_format = 0;
        std::string dimension;
        bool srgb = false;
        std::string source, source_sha256;
        std::optional<std::uint32_t> selected_mip;
        std::size_t native_bytes = 0, native_mips = 0;
        std::uint32_t pixel_width = 0, pixel_height = 0;
        std::size_t rgba_bytes = 0;
        std::optional<DiagnosticPresentation> diagnostic;
        Payload payload;
    };
    struct Appearance {
        std::vector<MaterialSlot> model_slots;
        std::vector<MaterialData> materials;
        std::vector<Image> images;
    };
    struct SourceState {
        std::string id, name, path;
        std::uint64_t generation = 0;
        std::string state;
        std::uint64_t declared = 0, walked = 0, objects = 0;
        std::string error_code, error_message;
        std::optional<std::string> observation;
    };
    struct CatalogType {
        std::string type_id, native_id;
        std::optional<std::string> native_name;
        std::string display_name;
        std::uint64_t declared_slots = 0;
    };
    struct Location {
        std::string path;
        std::uint64_t offset = 0, stored_size = 0, logical_offset = 0, logical_size = 0;
        std::string content_token, metadata, native_key, type_id;
    };
    struct Entry {
        Reference ref;
        std::vector<Location> locations, unit_locations;
        std::optional<std::uint64_t> unit_ordinal;
        std::string name;
        std::optional<DisplayNamesPresentation> display_names;
        bool name_ambiguous = false;
        std::vector<NameEvidencePresentation> name_evidence;
        std::optional<NormalizedNamePresentation> normalized_name_key;
        std::optional<SharedNamePresentation> shared_name;
        std::string type_name, source_name, state;
        bool record_available = false, text_available = false, image_available = false, model_available = false,
             scene_available = false, material_available = false;
    };
    struct SourceReference {
        Identity identity;
        std::string adapter_revision, reader_revision, catalog_id, source_id;
        std::uint64_t generation = 0;
        std::string path, revision, format;
        std::optional<std::string> observation;
    };
    struct SourceEntry {
        SourceReference source;
        std::optional<asset::SourceObject> object;
        std::string physical_name, state;
        std::uint64_t assets = 0;
    };
    struct CatalogObject {
        std::string id, source_id, source_name, source_path;
        std::uint64_t source_generation = 0;
        std::string source_revision, reader_revision, state, key;
        std::uint64_t ordinal = 0, offset = 0, size = 0;
        std::string format;
        bool remote_only = false;
        std::optional<asset::SourceObjectContent> content;
    };
    struct ModelLod {
        std::uint32_t index = 0, surface_start = 0, surface_count = 0;
        std::optional<std::string> unavailable_reason;
    };
    struct Transform {
        Vec3 translation;
        Vec4 rotation;
    };
    struct TranslationBasis {
        Vec3 offset;
        double scale = 1;
    };
    struct Bone {
        std::string identifier;
        std::optional<std::string> name;
        std::optional<std::uint32_t> parent;
        Transform local, reference_world;
        std::optional<TranslationBasis> translation_basis;
    };
    struct AttachmentFrame {
        std::string identifier;
        std::uint32_t bone = 0;
        Transform local;
    };
    struct Skeleton {
        std::vector<Bone> bones;
        std::uint32_t ordinary_bone_count = 0, root_count = 0;
        bool bind_pose_verified = false;
        Payload payload;
        std::vector<AttachmentFrame> attachment_frames;
    };
    struct SceneInstance {
        std::uint32_t mesh_index = 0, partition = 0;
        std::array<double, 16> transform;
    };
    struct SceneModelLod {
        double max_distance = 0;
        const std::vector<std::uint32_t> *meshes;
    };
    struct SceneModel {
        double reference_vertical_fov_radians = 0;
        std::vector<SceneModelLod> lods;
    };
    struct SceneModelInstance {
        std::uint32_t model_index = 0, partition = 0;
        std::array<double, 16> transform;
        Payload payload;
    };
    struct ScenePartition {
        std::string label;
        Payload payload;
    };
    struct Failure {
        std::string code, message, path;
    };
    struct RefreshTiming {
        double business = 0;
        double check = 0, directory_work = 0, discover = 0, first_publish = 0, index = 0, input_hash_work = 0,
               parser_work = 0, patch_work = 0, publish = 0, total = 0, transport_work = 0;
        double display_names = 0, definitions = 0, names_tail = 0, prepare = 0;
        std::optional<double> source_prepare;
        double business_publish_work = 0, business_verify_work = 0;
        std::uint64_t business_source_batches = 0, business_budget_retries = 0;
    };
    /// @brief 目录刷新完整报告，嵌入名称索引普通值并保留部分成果、失败和提交事实。
    struct Refresh {
        catalog::CatalogStatus catalog;
        catalog::BusinessIndexStatus business;
        bool names_ready = false;
        bool changed = false;
        std::uint64_t commits = 0, discovered = 0, failed = 0;
        std::vector<Failure> failures;
        std::uint64_t preparation_budget = 0, preparation_peak = 0, preparations_peak = 0;
        std::uint64_t indexed = 0;
        std::optional<NameIndexPresentation> names;
        std::uint64_t removed = 0, reused = 0;
        std::string schema = "qcodex.catalog-refresh/1";
        std::uint64_t spilled_sources = 0;
        std::string status;
        RefreshTiming timing_ms;
    };
    struct Compaction {
        bool checkpoint_complete = false;
        std::uint64_t database_bytes_after = 0, database_bytes_before = 0;
        std::string database_scope = "business_database", schema = "qcodex.catalog-compaction/1", status = "ok";
        std::uint64_t wal_bytes_after = 0;
    };
}

template<> struct glz::meta<qcodex::cli::catalog_output::State> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return !value;
        } else {
            return false;
        }
    }
};
template<> struct glz::meta<qcodex::cli::catalog_output::MaterialData> {
    using T = qcodex::cli::catalog_output::MaterialData;
    static constexpr auto value = glz::object("logical_key",
        &T::logical_key,
        "name",
        &T::name,
        "slots",
        &T::texture_slots,
        "diagnostics",
        &T::diagnostics,
        "payload",
        &T::payload,
        "adaptation",
        &T::adaptation);
};
template<> struct glz::meta<qcodex::cli::catalog_output::CatalogType> {
    using T = qcodex::cli::catalog_output::CatalogType;
    static constexpr auto value = glz::object("type_id",
        &T::type_id,
        "native_id",
        &T::native_id,
        "native_name",
        &T::native_name,
        "display_name",
        &T::display_name,
        "slots",
        &T::declared_slots);
};

namespace qcodex::cli {

    namespace {
        using namespace catalog_output;
        Payload payload_record(const asset::ProviderPayload &value) {
            Payload result{value.provider_id, value.format, value.version, {}};
            result.hex.reserve(value.bytes.size() * 2);
            constexpr char alphabet[] = "0123456789abcdef";
            for (const auto byte : value.bytes) {
                result.hex += alphabet[byte >> 4];
                result.hex += alphabet[byte & 15];
            }
            return result;
        }
        bool asset_reference(const asset::AssetRef &value, Reference &output, diagnostics::Failure &failure) {
            return application::describe_asset_reference(value, output, failure);
        }
        std::optional<DiagnosticPresentation> diagnostic(const std::optional<asset::DataDiagnostic> &value) {
            return value ? std::optional{diagnostic_record(*value)} : std::nullopt;
        }
        std::optional<Dictionary> dictionary_record(const std::optional<names::SnapshotState> &value) {
            if (!value) {
                return {};
            }
            Dictionary result{value->identity.source.repository,
                value->identity.source.branch,
                value->identity.generation,
                value->ready,
                {}};
            if (value->error) {
                result.error = diagnostic_record(*value->error);
            }
            return result;
        }
        Mesh mesh_record(const asset::MeshData &value) {
            Mesh result{value.surface_index,
                value.material_slot,
                numbers(value.positions),
                numbers(value.normals),
                numbers(value.tangents),
                value.primary_uvs() ? std::optional{numbers(*value.primary_uvs())} : std::nullopt,
                &value.faces(),
                {},
                payload_record(value.payload)};
            if (value.skin) {
                Skin skin{&value.skin->joints, numbers(value.skin->weights), {}};
                skin.weight_blend = value.skin->weight_blend ? &*value.skin->weight_blend : nullptr;
                skin.dual_quaternion = value.skin->uses_dual_quaternion_skinning();
                skin.frame_rebuild = value.skin->frame_rebuild.has_value();
                skin.frame_factors = value.skin->frame_factors.has_value();
                if (value.skin->reference_pose_only) {
                    const auto &reason = *value.skin->reference_pose_only;
                    skin.reference_pose_only = Restriction{
                        localization::render(reason.reason, "en"), localization::render(reason.message, "en")};
                }
                result.skin = std::move(skin);
            }
            if (const auto &subdivision = value.subdivision) {
                result.subdivision = SubdivisionSummary{
                    subdivision->positions.size(), subdivision->triangles.size(), subdivision->face_point_count};
            }
            return result;
        }
        MaterialInstance instance_record(const material::InstanceDesc &value) {
            MaterialInstance result;
            result.algorithm = value.algorithm;
            result.program = value.program;
            result.label = localization::render(value.label, "en");
            for (const auto &[name, param] : value.params) {
                std::visit([&](const auto &values) {
                    using T = typename std::decay_t<decltype(values)>::value_type;
                    result.params[name] = {std::is_same_v<T, float> ? "f32"
                            : std::is_same_v<T, std::uint32_t>      ? "u32"
                                                                    : "i32",
                        numbers(values)};
                }, param);
            }
            const auto address = [](const std::optional<material::Address> &item) -> std::optional<std::string> {
                if (!item) {
                    return {};
                }
                return std::array{"clamp", "repeat", "mirror", "border_white"}[static_cast<std::size_t>(*item)];
            };
            for (const auto &[name, ref] : value.textures) {
                Texture texture;
                texture.image = ref.image;
                if (ref.view) {
                    texture.view = std::array{"native", "srgb", "linear"}[static_cast<std::size_t>(*ref.view)];
                }
                texture.sampler = {
                    address(ref.sampler.address_u), address(ref.sampler.address_v), address(ref.sampler.address_w), {}};
                if (ref.sampler.filter) {
                    texture.sampler.filter = *ref.sampler.filter == material::Filter::nearest ? "nearest" : "linear";
                }
                result.textures.emplace(name, std::move(texture));
            }
            auto &state = result.state;
            if (value.state.blend) {
                state.blend = std::array{"opaque",
                    "masked",
                    "translucent",
                    "premultiplied",
                    "additive",
                    "scene_composite",
                    "accumulation"}[static_cast<std::size_t>(*value.state.blend)];
            }
            if (value.state.depth) {
                state.depth =
                    std::array{"disabled", "read_only", "read_write"}[static_cast<std::size_t>(*value.state.depth)];
            }
            state.two_sided = value.state.two_sided;
            state.alpha_cutoff = numbers(value.state.alpha_cutoff);
            state.stencil_reference = value.state.stencil_reference;
            if (value.state.depth_stencil) {
                const auto &native = *value.state.depth_stencil;
                DepthStencil depth{native.depth_test, native.depth_write, static_cast<int>(native.compare), {}};
                if (native.stencil) {
                    const auto &stencil = *native.stencil;
                    const auto face = [](const material::StencilFace &f) -> StencilFace {
                        return {static_cast<int>(f.compare),
                            static_cast<int>(f.fail),
                            static_cast<int>(f.depth_fail),
                            static_cast<int>(f.pass)};
                    };
                    depth.stencil =
                        Stencil{stencil.read_mask, stencil.write_mask, face(stencil.front), face(stencil.back)};
                }
                state.depth_stencil = std::move(depth);
            }
            if (value.matched) {
                const auto &matched = *value.matched;
                result.matched = Matched{matched.adapter,
                    matched.profile,
                    matched.rule_id,
                    matched.status == material::MatchStatus::proven ? "proven" : "approximate",
                    localization::render_all(matched.evidence, "en"),
                    localization::render_all(matched.notes, "en")};
            }
            if (value.source_record) {
                const auto &source = *value.source_record;
                result.source_record = MaterialSource{source.identity.format.provider_id,
                    source.identity.format.family_id,
                    source.identity.format.format_version,
                    source.identity.adapter_revision,
                    source.format,
                    source.version,
                    source.status == material::SourceStatus::validated ? "validated" : "unavailable",
                    localization::render(source.reason, "en")};
            }
            for (const auto &basis : value.preview_geometry) {
                result.preview_geometry.push_back({numbers(basis.point),
                    numbers(basis.axis_signs),
                    &basis.outputs,
                    basis.paired_caps,
                    basis.duplicate_single,
                    localization::render(basis.note, "en")});
            }
            return result;
        }
        Appearance appearance_record(const asset::AppearanceData &value) {
            Appearance result;
            for (const auto &slot : value.model_slots) {
                MaterialSlot binding{slot.slot, slot.material, diagnostic(slot.diagnostic), {}};
                for (const auto &candidate : slot.vertex_candidates) {
                    VertexCandidate record;
                    record.mesh_index = candidate.mesh_index;
                    record.rule_id = candidate.rule_id;
                    record.algorithm = candidate.algorithm;
                    record.program = candidate.program;
                    record.variant = candidate.variant;
                    record.selected = candidate.selected;
                    if (candidate.inputs) {
                        VertexInputs inputs;
                        std::visit([&](const auto &colors) {
                            using T = std::decay_t<decltype(colors)>;
                            if constexpr (std::is_same_v<T, std::array<float, 4>>) {
                                inputs.colors = ConstantColors{numbers(colors)};
                            } else {
                                inputs.colors = VertexColors{numbers(colors)};
                            }
                        }, candidate.inputs->colors);
                        inputs.texcoords = numbers(candidate.inputs->texcoords);
                        inputs.normal_transforms = numbers(candidate.inputs->normal_transforms);
                        inputs.material_values = numbers(candidate.inputs->material_values);
                        record.inputs = std::move(inputs);
                    }
                    record.diagnostic = diagnostic(candidate.diagnostic);
                    record.instance_channels = candidate.instance_channels;
                    for (const auto &instance : candidate.instance_preparations()) {
                        InstancePreparation prepared;
                        prepared.source = instance.source == asset::MaterialInstanceSource::preview_identity
                            ? "preview_identity"
                            : instance.source == asset::MaterialInstanceSource::scene_model ? "scene_model"
                                                                                            : "unavailable";
                        prepared.placement = instance.placement;
                        if (instance.inputs) {
                            prepared.inputs = InstanceInputs{numbers(instance.inputs->values)};
                        }
                        prepared.diagnostic = diagnostic(instance.diagnostic);
                        record.instances.push_back(std::move(prepared));
                    }
                    binding.vertex_candidates.push_back(std::move(record));
                }
                result.model_slots.push_back(std::move(binding));
            }
            for (const auto &material : value.materials) {
                MaterialData record;
                record.logical_key = material.logical_key;
                record.name = material.name;
                for (const auto &texture : material.texture_slots) {
                    record.texture_slots.push_back({texture.index, texture.image, diagnostic(texture.diagnostic)});
                }
                for (const auto &issue : material.diagnostics) {
                    record.diagnostics.push_back(diagnostic_record(issue));
                }
                record.payload = payload_record(material.payload);
                if (material.adaptation) {
                    Adaptation adaptation;
                    adaptation.selected = material.adaptation->selected;
                    for (const auto &candidate : material.adaptation->candidates) {
                        MaterialCandidate prepared;
                        prepared.technique = candidate.technique;
                        if (candidate.instance) {
                            prepared.instance = instance_record(*candidate.instance);
                        }
                        prepared.source_preparation =
                            candidate.source_preparation == asset::MaterialSourcePreparation::ready ? "ready"
                            : candidate.source_preparation == asset::MaterialSourcePreparation::unavailable
                            ? "unavailable"
                            : "not_requested";
                        prepared.diagnostic = diagnostic(candidate.diagnostic);
                        adaptation.candidates.push_back(std::move(prepared));
                    }
                    record.adaptation = std::move(adaptation);
                }
                result.materials.push_back(std::move(record));
            }
            for (const auto &image : value.images) {
                const auto &d = image.description;
                const auto dimension = d.dimension == asset::ImageDimension::d3 ? "3d"
                    : d.dimension == asset::ImageDimension::cube                ? "cube"
                    : d.dimension == asset::ImageDimension::d2_array            ? "2d_array"
                                                                                : "2d";
                result.images.push_back({d.logical_key,
                    d.name,
                    d.width,
                    d.height,
                    d.depth,
                    d.array_layers,
                    d.mip_count,
                    d.dxgi_format,
                    dimension,
                    d.srgb,
                    d.source,
                    d.source_sha256,
                    d.selected_mip,
                    d.native_payload().size(),
                    d.native_mips().size(),
                    d.pixel_width,
                    d.pixel_height,
                    d.rgba.size(),
                    diagnostic(image.diagnostic),
                    payload_record(image.payload)});
            }
            return result;
        }
        bool catalog_source(const catalog::CatalogSource &value, SourceState &output, diagnostics::Failure &failure) {
            std::string path;
            if (!io::encode_path(value.path, path, failure)) {
                return false;
            }
            output = {value.id,
                value.name,
                std::move(path),
                value.generation,
                value.state,
                value.declared,
                value.walked,
                value.objects,
                value.error_code,
                localization::render(value.error_message, "en"),
                value.observation_key};
            return true;
        }
        CatalogType catalog_type(const asset::SourceTypeCount &value) {
            return {value.type_id, value.native_id, value.native_name, value.display_name, value.declared_slots};
        }
        bool catalog_entry(const catalog::CatalogEntry &value, Entry &output, diagnostics::Failure &failure) {
            Entry result;
            if (!asset_reference(value.ref, result.ref, failure)) {
                return false;
            }
            for (const auto &location : value.locations) {
                Location stored;
                if (!io::encode_path(location.path, stored.path, failure)) {
                    return false;
                }
                stored.offset = location.offset;
                stored.stored_size = location.stored_size;
                stored.logical_offset = location.logical_offset;
                stored.logical_size = location.logical_size;
                stored.content_token = location.content_token;
                stored.metadata = location.metadata;
                stored.native_key = location.native_key;
                stored.type_id = location.type_id;
                result.locations.push_back(std::move(stored));
            }
            result.unit_ordinal = value.unit_ordinal;
            for (const auto &location : value.unit_locations) {
                Location stored;
                if (!io::encode_path(location.path, stored.path, failure)) {
                    return false;
                }
                stored.offset = location.offset;
                stored.stored_size = location.stored_size;
                stored.logical_offset = location.logical_offset;
                stored.logical_size = location.logical_size;
                stored.content_token = location.content_token;
                stored.metadata = location.metadata;
                stored.native_key = location.native_key;
                stored.type_id = location.type_id;
                result.unit_locations.push_back(std::move(stored));
            }
            result.name = value.name;
            if (value.display_names) {
                DisplayNamesPresentation display;
                if (!display_names_record(*value.display_names, display, failure)) {
                    return false;
                }
                result.display_names = std::move(display);
            }
            result.name_ambiguous = value.name_ambiguous;
            for (const auto &evidence : value.name_evidence) {
                result.name_evidence.push_back(name_evidence_record(evidence));
            }
            result.normalized_name_key = normalized_name_record(value.normalized_name_key);
            result.shared_name = shared_name_record(value.shared_name);
            result.type_name = value.type_name;
            result.source_name = value.source_name;
            result.state = value.state;
            result.record_available = value.record_available;
            result.text_available = value.text_available;
            result.image_available = value.image_available;
            result.model_available = value.model_available;
            result.scene_available = value.scene_available;
            result.material_available = value.material_available;
            output = std::move(result);
            return true;
        }
    }
    bool write_catalog(std::ostream &output, const catalog::CatalogPage &page, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            std::vector<Entry> entries;
            for (const auto &value : page.entries) {
                Entry row;
                if (!catalog_entry(value, row, issue)) {
                    return false;
                }
                entries.push_back(std::move(row));
            }
            std::vector<CatalogType> types;
            for (const auto &value : page.types) {
                types.push_back(catalog_type(value));
            }
            return write_json(output,
                glz::obj{"schema",
                    "qcodex.catalog-page/2",
                    "status",
                    "ok",
                    "catalog",
                    page.status,
                    "name_dictionary",
                    dictionary_record(page.name_dictionary),
                    "matched",
                    page.matched,
                    "matched_exact",
                    page.matched_exact,
                    "page_number",
                    page.page_number,
                    "page_size",
                    page.page_size,
                    "previous_cursor",
                    page.previous_cursor,
                    "entries",
                    entries,
                    "types",
                    types,
                    "next_cursor",
                    page.next_cursor,
                    "query_ms",
                    page.query_ms},
                issue);
        });
    }
    bool write_catalog_status(std::ostream &output,
        const catalog::CatalogPage &page,
        std::span<const catalog::CatalogSource> states,
        diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            std::vector<SourceState> sources;
            for (const auto &value : states) {
                SourceState row;
                if (!catalog_source(value, row, issue)) {
                    return false;
                }
                sources.push_back(std::move(row));
            }
            return write_json(output,
                glz::obj{
                    "schema", "qcodex.catalog-status/1", "status", "ok", "catalog", page.status, "sources", sources},
                issue);
        });
    }
    bool write_sources(std::ostream &output, const catalog::CatalogSources &page, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            std::vector<SourceEntry> rows;
            for (const auto &entry : page.entries) {
                const auto &source = entry.source;
                std::string path;
                if (!io::encode_path(source.path, path, issue)) {
                    return false;
                }
                rows.push_back(
                    {{{source.identity.provider_id, source.identity.family_id, source.identity.format_version},
                         source.adapter_revision,
                         source.reader_revision,
                         source.catalog_id,
                         source.source_id,
                         source.source_generation,
                         std::move(path),
                         source.revision,
                         source.format,
                         source.observation_key},
                        entry.object,
                        entry.physical_name,
                        entry.state,
                        entry.assets});
            }
            return write_json(output,
                glz::obj{"schema", "qcodex.catalog-sources/1", "status", "ok", "catalog", page.status, "sources", rows},
                issue);
        });
    }
    bool write_asset_types(std::ostream &output, const catalog::CatalogPage &page, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            std::vector<CatalogType> types;
            for (const auto &value : page.types) {
                types.push_back(catalog_type(value));
            }
            return write_json(output,
                glz::obj{"schema", "qcodex.asset-types/1", "status", "ok", "catalog", page.status, "types", types},
                issue);
        });
    }
    bool write_asset(std::ostream &output, const catalog::CatalogEntry &entry, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            Entry row;
            if (!catalog_entry(entry, row, issue)) {
                return false;
            }
            return write_json(
                output, glz::obj{"schema", "qcodex.asset-metadata/1", "status", "ok", "asset", row}, issue);
        });
    }
    bool write_objects(std::ostream &output, const catalog::CatalogObjectPage &page, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            std::vector<CatalogObject> rows;
            for (const auto &item : page.objects) {
                const auto &object = item.object;
                std::string path;
                if (!io::encode_path(item.source_path, path, issue)) {
                    return false;
                }
                rows.push_back({item.id,
                    item.source_id,
                    item.source_name,
                    std::move(path),
                    item.source_generation,
                    item.source_revision,
                    item.reader_revision,
                    item.state,
                    object.key,
                    object.ordinal,
                    object.offset,
                    object.size,
                    object.format,
                    object.remote_only,
                    object.content});
            }
            return write_json(output,
                glz::obj{"schema",
                    "qcodex.catalog-objects/1",
                    "status",
                    "ok",
                    "catalog",
                    page.status,
                    "matched",
                    page.matched,
                    "objects",
                    rows,
                    "next_cursor",
                    page.next_cursor},
                issue);
        });
    }
    bool write_model(std::ostream &output, const asset::SourceModel &source, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            if (!source.lease) {
                diagnostics::fatal(localization::render(
                    localization::message("message.commands.model_result_has_no_publication_lease")));
            }
            if (!source.lease->verify(issue)) {
                return false;
            }
            const auto &model = source.model;
            std::vector<ModelLod> lods;
            for (const auto &lod : model.lods) {
                lods.push_back({lod.index,
                    lod.surface_start,
                    lod.surface_count,
                    localization::render_optional(lod.unavailable_reason, "en")});
            }
            std::vector<Mesh> meshes;
            for (const auto &mesh : model.meshes) {
                meshes.push_back(mesh_record(mesh));
            }
            std::optional<Skeleton> skeleton;
            if (model.skeleton) {
                Skeleton record;
                for (const auto &bone : model.skeleton->bones) {
                    record.bones.push_back({bone.identifier,
                        bone.name,
                        bone.parent,
                        {numbers(bone.local.translation), numbers(bone.local.rotation)},
                        {numbers(bone.reference_world.translation), numbers(bone.reference_world.rotation)}});
                    if (bone.translation_basis) {
                        record.bones.back().translation_basis =
                            TranslationBasis{numbers(bone.translation_basis->offset), bone.translation_basis->scale};
                    }
                }
                record.ordinary_bone_count = model.skeleton->ordinary_bone_count;
                record.root_count = model.skeleton->root_count;
                record.bind_pose_verified = model.skeleton->bind_pose_verified;
                record.payload = payload_record(model.skeleton->payload);
                for (const auto &frame : model.skeleton->attachment_frames) {
                    record.attachment_frames.push_back({frame.identifier,
                        frame.bone,
                        {numbers(frame.local.translation), numbers(frame.local.rotation)}});
                }
                skeleton = std::move(record);
            }
            Reference ref;
            if (!asset_reference(source.asset, ref, issue)) {
                return false;
            }
            std::optional<Appearance> appearance;
            if (source.appearance) {
                appearance = appearance_record(*source.appearance);
            }
            const auto result = glz::obj{"schema",
                "qcodex.asset-model/1",
                "status",
                "ok",
                "ref",
                ref,
                "input_sha256",
                source.input_sha256,
                "name_dictionary",
                dictionary_record(source.name_dictionary),
                "name",
                model.name,
                "logical_key",
                model.logical_key,
                "selected_lod",
                model.selected_lod,
                "lods",
                lods,
                "material_keys",
                model.material_keys,
                "meshes",
                meshes,
                "skeleton",
                skeleton,
                "skeleton_diagnostic",
                diagnostic(model.skeleton_diagnostic),
                "payload",
                payload_record(model.payload),
                "appearance",
                appearance};
            std::string text;
            if (!encode_json(result, text, issue) || !source.lease->verify(issue)) {
                return false;
            }
            output << text << '\n';
            return true;
        });
    }
    bool write_scene(std::ostream &output, const asset::SourceScene &source, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            if (!source.lease) {
                diagnostics::fatal(localization::render(
                    localization::message("message.commands.scene_result_has_no_publication_lease")));
            }
            if (!source.lease->verify(issue)) {
                return false;
            }
            const auto &scene = source.scene;
            std::vector<Mesh> meshes;
            for (const auto &mesh : scene.meshes) {
                meshes.push_back(mesh_record(mesh));
            }
            std::vector<SceneInstance> instances;
            for (const auto &instance : scene.instances) {
                instances.push_back({instance.mesh_index, instance.partition, numbers(instance.transform)});
            }
            std::vector<SceneModel> models;
            for (const auto &model : scene.models) {
                SceneModel record{model.reference_vertical_fov_radians, {}};
                for (const auto &lod : model.lods) {
                    record.lods.push_back({lod.max_distance, &lod.meshes});
                }
                models.push_back(std::move(record));
            }
            std::vector<SceneModelInstance> model_instances;
            for (const auto &instance : scene.model_instances) {
                model_instances.push_back({instance.model_index,
                    instance.partition,
                    numbers(instance.transform),
                    payload_record(instance.payload)});
            }
            std::vector<ScenePartition> partitions;
            for (const auto &partition : scene.partitions) {
                partitions.push_back({localization::render(partition.label, "en"), payload_record(partition.payload)});
            }
            std::vector<DiagnosticPresentation> diagnostics;
            for (const auto &diagnostic : scene.diagnostics) {
                diagnostics.push_back(diagnostic_record(diagnostic));
            }
            Reference ref;
            if (!asset_reference(source.asset, ref, issue)) {
                return false;
            }
            std::optional<Appearance> appearance;
            if (source.appearance) {
                appearance = appearance_record(*source.appearance);
            }
            const auto result = glz::obj{"schema",
                "qcodex.asset-scene/1",
                "status",
                "ok",
                "ref",
                ref,
                "input_sha256",
                source.input_sha256,
                "name_dictionary",
                dictionary_record(source.name_dictionary),
                "logical_key",
                scene.logical_key,
                "meshes",
                meshes,
                "material_keys",
                scene.material_keys,
                "instances",
                instances,
                "models",
                models,
                "model_instances",
                model_instances,
                "partitions",
                partitions,
                "diagnostics",
                diagnostics,
                "appearance",
                appearance};
            std::string text;
            if (!encode_json(result, text, issue) || !source.lease->verify(issue)) {
                return false;
            }
            output << text << '\n';
            return true;
        });
    }
    bool write_material(std::ostream &output, const asset::SourceMaterial &source, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            if (!source.lease) {
                diagnostics::fatal(localization::render(
                    localization::message("message.commands.material_result_has_no_publication_lease")));
            }
            if (!source.lease->verify(issue)) {
                return false;
            }
            Reference ref;
            if (!asset_reference(source.asset, ref, issue)) {
                return false;
            }
            glz::raw_json native_fields;
            if (!validated_json(source.inspection_json, native_fields, issue)) {
                return false;
            }
            const auto result = glz::obj{"schema",
                "qcodex.asset-material/1",
                "status",
                "ok",
                "ref",
                ref,
                "input_sha256",
                source.input_sha256,
                "name_dictionary",
                dictionary_record(source.name_dictionary),
                "material",
                source.material,
                "appearance",
                appearance_record(source.appearance),
                "native_fields",
                native_fields};
            std::string text;
            if (!encode_json(result, text, issue) || !source.lease->verify(issue)) {
                return false;
            }
            output << text << '\n';
            return true;
        });
    }
    bool write_refresh(std::ostream &output,
        const catalog::CatalogRefresh &result,
        diagnostics::Failure &failure,
        std::string_view outcome) {
        return output_result(output, failure, [&](diagnostics::Failure &writer_failure) {
            catalog_output::Refresh report;
            report.catalog = result.status;
            report.business = result.business;
            report.preparation_budget = result.preparation_budget;
            report.preparation_peak = result.preparation_peak;
            report.preparations_peak = result.preparations_peak;
            report.names_ready = result.names_ready;
            report.timing_ms.business = result.business_ms;
            report.changed = result.changed;
            report.commits = result.commits;
            report.discovered = result.discovered;
            report.failed = result.failed;
            report.indexed = result.indexed;
            report.removed = result.removed;
            report.reused = result.reused;
            report.spilled_sources = result.spilled_sources;
            report.status = !outcome.empty()                                ? std::string(outcome)
                : result.cancelled                                          ? "cancelled"
                : result.failure || result.failed || result.business.failed ? "partial"
                                                                            : "ok";
            if (result.names) {
                report.names = name_index_record(*result.names);
            }
            for (const auto &item : result.failures) {
                catalog_output::Failure record{item.failure.code, localization::render(item.failure.message, "en"), {}};
                if (!io::encode_path(item.path, record.path, writer_failure)) {
                    return false;
                }
                report.failures.push_back(std::move(record));
            }
            report.timing_ms = {result.business_ms,
                result.check_ms,
                result.directory_work_ms,
                result.discover_ms,
                result.first_publish_ms,
                result.index_ms,
                result.input_hash_work_ms,
                result.parser_work_ms,
                result.patch_work_ms,
                result.publish_ms,
                result.total_ms,
                result.transport_work_ms,
                result.composition_names_ms,
                result.definitions_ms,
                result.names_finish_ms,
                result.prepare_ms,
                result.composition_source_prepare_ms,
                result.business_publish_ms,
                result.business_verify_ms,
                result.business_source_batches,
                result.business_budget_retries};
            return write_json(output, report, writer_failure);
        });
    }
    bool write_compaction(std::ostream &output, const database::Maintenance &result, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &writer_failure) {
            return write_json(output,
                catalog_output::Compaction{result.checkpoint_complete,
                    result.after,
                    result.before,
                    "business_database",
                    "qcodex.catalog-compaction/1",
                    "ok",
                    result.wal},
                writer_failure);
        });
    }
    bool write_record(std::ostream &output,
        const asset::SourceRecord &source,
        diagnostics::Failure &failure,
        std::string_view hex,
        std::string_view metadata) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            if (!source.lease) {
                diagnostics::fatal(localization::render(
                    localization::message("message.commands.record_result_has_no_publication_lease")));
            }
            if (!source.lease->verify(issue)) {
                return false;
            }
            std::string formatted_hex, formatted_metadata;
            if (metadata.empty()) {
                preview::WindowPreviewer factory;
                if (!preview::WindowPreviewer::open("builtin.preview.record", factory, issue)) {
                    return false;
                }
                preview::TextPresentation presentation;
                if (!factory.prepare(source, presentation, issue)) {
                    return false;
                }
                formatted_hex = std::move(presentation.body);
                formatted_metadata = std::move(presentation.metadata_json);
                hex = formatted_hex;
                metadata = formatted_metadata;
            }
            Reference ref;
            if (!asset_reference(source.asset, ref, issue)) {
                return false;
            }
            glz::raw_json record;
            if (!validated_json(metadata, record, issue)) {
                return false;
            }
            const auto result = glz::obj{"schema",
                "qcodex.asset-record/1",
                "status",
                "ok",
                "ref",
                ref,
                "input_sha256",
                source.input_sha256,
                "record",
                record,
                "hex",
                hex};
            std::string text;
            if (!encode_json(result, text, issue) || !source.lease->verify(issue)) {
                return false;
            }
            output << text << '\n';
            return true;
        });
    }
    bool write_text(std::ostream &output, const asset::SourceText &source, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            if (!source.lease) {
                diagnostics::fatal(localization::render(
                    localization::message("message.commands.text_result_has_no_publication_lease")));
            }
            if (!source.lease->verify(issue)) {
                return false;
            }
            const auto &entry = source.entry;
            std::optional<std::string> raw, registered;
            if (entry.raw) {
                std::string bytes;
                for (const auto byte : *entry.raw) {
                    bytes += std::format("{:02x}", byte);
                }
                raw = std::move(bytes);
            }
            if (entry.registered_key) {
                registered = std::format("{:016x}", *entry.registered_key);
            }
            Reference ref;
            if (!asset_reference(source.asset, ref, issue)) {
                return false;
            }
            const auto result = glz::obj{"schema",
                "qcodex.asset-text/1",
                "status",
                "ok",
                "ref",
                ref,
                "input_sha256",
                source.input_sha256,
                "key",
                std::format("{:016x}", entry.key),
                "registered_key",
                registered,
                "raw_hex",
                raw,
                "text",
                entry.text,
                "decode_error",
                diagnostic(entry.decode_error)};
            std::string text;
            if (!encode_json(result, text, issue) || !source.lease->verify(issue)) {
                return false;
            }
            output << text << '\n';
            return true;
        });
    }

} // namespace qcodex::cli
