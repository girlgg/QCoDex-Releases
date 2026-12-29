#include <qcodex/asset_readers/frostbite/source.hpp>
#include "depot.hpp"
#include "ebx.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/sources/resource_service.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <array>

namespace qcodex::asset_readers::frostbite {
    namespace {
        using namespace asset;
        bool unsupported(diagnostics::Failure &failure) {
            failure = {
                "unsupported_content", "The requested Frostbite content operation is unsupported for this native type"};
            return false;
        }
        std::vector<std::string> model_types() {
            std::vector<std::string> types{mesh_set_type};
            for (const auto type : mesh_asset_types) {
                types.emplace_back(type);
            }
            return types;
        }

        std::vector<std::string> image_types() {
            return {texture_type,
                std::string(texture_asset_type),
                std::string(texture_array_asset_type),
                std::string(reflection_volume_texture_asset_type),
                atlas_texture_type,
                std::string(atlas_texture_asset_type),
                ies_resource_type,
                std::string(ies_asset_type)};
        }

        /** @brief 保留材质文档及补读图像的物理来源，供发布前共同核验。 */
        class MaterialImageLease final : public ISourceLease {
        public:
            MaterialImageLease(std::shared_ptr<const ISourceLease> material, std::shared_ptr<const ISourceLease> image)
                : material(std::move(material)), image(std::move(image)) {}

            bool verify(diagnostics::Failure &failure) const override {
                return material->verify(failure) && image->verify(failure);
            }

        private:
            std::shared_ptr<const ISourceLease> material, image;
        };

        class FormatAdapter final : public source::IFormatAdapter {
        public:
            source::FormatDescriptor descriptor() const override {
                return format_descriptor();
            }
            bool candidate(const std::filesystem::path &path) const override {
                return io::filename_equals(path.extension(), L".toc") &&
                    !io::filename_equals(path.filename(), L"layout.toc");
            }
            bool accepts(const std::filesystem::path &path,
                bool &output,
                diagnostics::Failure &failure,
                std::stop_token stop) const override {
                output = false;
                if (!candidate(path)) {
                    return true;
                }
                io::ReadOnlyFile file;
                std::array<std::byte, 4> bytes{};
                if (!io::ReadOnlyFile::open(path, file, failure) || !file.read_into(0, bytes, failure, stop) ||
                    !file.verify(failure)) {
                    return false;
                }
                output =
                    bytes == std::array<std::byte, 4>{std::byte{0}, std::byte{0xd1}, std::byte{0xce}, std::byte{1}};
                return true;
            }
            bool validate_record(const source::SourceContext &context, diagnostics::Failure &failure) const override {
                if (context.identity != descriptor().identity ||
                    context.adapter_revision != descriptor().adapter_revision || !context.asset_root.is_absolute() ||
                    !context.dependency_root.is_absolute() || !context.input.is_absolute()) {
                    failure = {"invalid_source_context", "Frostbite context does not match its registered format"};
                    return false;
                }
                return true;
            }
            std::filesystem::path indexed_asset_root(
                const std::filesystem::path &, const std::filesystem::path &first_dependency) const override {
                // prepare_inputs 在 TOC 后固定记录实际打开的 Data/layout.toc。
                const auto data = first_dependency.parent_path();
                if (io::filename_equals(first_dependency, L"layout.toc") && io::filename_equals(data, L"Data")) {
                    return data.parent_path();
                }
                return {};
            }
            bool probe(const std::filesystem::path &path,
                source::SourceContext &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const source::ProbeProgressSink &) const override {
                bool accepted;
                if (!accepts(path, accepted, failure, stop)) {
                    return false;
                }
                if (!accepted) {
                    failure = {"unsupported_source", "Input is not a supported Frostbite TOC"};
                    return false;
                }
                std::filesystem::path input;
                if (!io::resolve_path(path, input, failure)) {
                    return false;
                }
                auto root = input.parent_path();
                std::error_code error;
                while (!root.empty() && root != root.root_path()) {
                    if (std::filesystem::is_regular_file(root / L"Data" / L"layout.toc", error)) {
                        output = {descriptor().identity, descriptor().adapter_revision, input, root, root};
                        return true;
                    }
                    if (error && error != std::errc::no_such_file_or_directory) {
                        failure = {"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                        return false;
                    }
                    error.clear();
                    root = root.parent_path();
                }
                failure = {"missing_layout", "Frostbite TOC has no installation Data/layout.toc"};
                return false;
            }
        };
        class SourceAdapter final : public asset::ISourceAdapter {
        public:
            SourceAdapterDescription descriptor() const override {
                auto result = source_descriptor();
                result.material_type_ids = {depot_type};
                return result;
            }
            std::vector<SourceTypeCount> declared_types() const override {
                std::vector<SourceTypeCount> types{{mesh_set_type, "49b156d4", "MeshSet", "MeshSet"},
                    {texture_type, "6bde20ba", "Texture", "Texture"},
                    {atlas_texture_type, "957c32b1", "AtlasTexture", "AtlasTexture"},
                    {ies_resource_type, "0deafe10", "IesResource", "IesResource"},
                    {std::string(ies_asset_type), "8593b3ae92b6d20674b6e3e9c59382c0", {}, "IES profile"},
                    {std::string(atlas_texture_asset_type),
                        "188554abc4e5c2ce6fd11753d76efae3",
                        "AtlasTextureAsset",
                        "AtlasTextureAsset"},
                    {std::string(texture_asset_type),
                        "de33c1eee842b5cfce15c428de4d2f08",
                        "TextureAsset",
                        "TextureAsset"},
                    {std::string(texture_array_asset_type),
                        "b5d3ac1cade0b933f8e93b03ab3a6347",
                        "TextureArrayAsset",
                        "TextureArrayAsset"},
                    {std::string(reflection_volume_texture_asset_type),
                        "e834cfc0ad96fc31d1aacd5e7775ebe4",
                        {},
                        "Reflection volume texture"},
                    {std::string(reflection_volume_data_asset_type),
                        "d8f5b676ba99d1e84819bef2845be659",
                        {},
                        "Reflection volume data"},
                    {clip_type, "39ee4f1b4ab5b3bb73417843ed8f943f", "ClipControllerAsset", "ClipControllerAsset"},
                    {newwave_type, "b2c465f6", "NewWave", "NewWave"},
                    {depot_type, "73312045", "ShaderBlockDepot", "ShaderBlockDepot"},
                    {std::string(skeleton_asset_type),
                        "83ef3aa41f0c43ee708517f5768a1b34",
                        "SkeletonAsset",
                        "SkeletonAsset"},
                    {std::string(model_bundle_type),
                        "ce02ce54721d0cac107ee516dbe1e749",
                        "Model bundle",
                        "Model bundle"},
                    {scatter_asset_type, "c18f173020880a200a07cc8a45202aa2", {}, "Mesh scattering database asset"},
                    {std::string(aftermath_asset_type),
                        "aab603d946eb0a72a3b2ff73c3367b46",
                        "AftermathAsset",
                        "AftermathAsset"},
                    {std::string(enlighten_shader_asset_type),
                        "4351ffa3c9ee080f65d544ff3d9124f2",
                        {},
                        "Enlighten shader data"},
                    {enlighten_shader_database_type,
                        "b15ad3fd",
                        "EnlightenShaderDatabase",
                        "Enlighten shader database"},
                    {std::string(enlighten_asset_type),
                        "9e36ed46b4cded79b73ec0be2e1808ea",
                        "EnlightenDataAsset",
                        "Enlighten data"},
                    {enlighten_database_type, "70c5cb3e", "EnlightenDatabase", "Enlighten database"},
                    {std::string(render_exported_settings_type),
                        "276227182767b56f608d1ec3e90a55ca",
                        {},
                        "RendExportedSettings"},
                    {std::string(character_asset_type), "ec805a46deac2af46bef54304db880fd", "Character", "Character"},
                    {std::string(equipment_asset_type), "1ca878a81442c94976044edd06b9ed86", "Equipment", "Equipment"},
                    {std::string(vehicle_blueprint_type),
                        "88a0c7301d85d88a8e017d438f60302e",
                        "VehicleBlueprint",
                        "VehicleBlueprint"},
                    {std::string(vehicle_model_definition_type),
                        "eb8a8ed2b9016705dd720bed201f5a9a",
                        {},
                        "Vehicle model definition"},
                    {std::string(vehicle_physics_asset_type),
                        "b76c36a59d5fb15381e91742f577b041",
                        {},
                        "Vehicle physics asset"},
                    {std::string(vehicle_presentation_proxy_type),
                        "b31f683888229c58c6298d5d1153932b",
                        {},
                        "Vehicle presentation proxy"},
                    {std::string(presentation_expression_type),
                        "0289d1c78928a45489e2d30978a602a2",
                        {},
                        "Presentation expression"},
                    {std::string(vehicle_motion_machine_type),
                        "6990d92ba4dba5b01e90ef5b16d591ba",
                        {},
                        "Vehicle motion machine"},
                    {std::string(vehicle_motion_controller_type),
                        "26438cefe3c938c7df28a8e44be5484a",
                        {},
                        "Vehicle simulation controller"},
                    {std::string(simulation_expression_type),
                        "e52f2c6968be6a6ba6ab0bcbd19fd6d9",
                        {},
                        "Simulation expression"},
                    {std::string(expression_program_type),
                        "7dd4cc89",
                        "SerializedExpressionNodeGraph",
                        "Expression graph"},
                    {std::string(shader_parameter_collection_type),
                        "6a83dc8d6879b5c1ff56e7edc9f1f508",
                        {},
                        "Shader parameter collection"},
                    {std::string(vehicle_model_slot_type),
                        "bae6994ffb132ece40717bf784ce1f77",
                        {},
                        "Vehicle model slot"},
                    {object_variation_type, "235f2a9c2c2819d359772c072bc47082", {}, "ObjectVariation"},
                    {mesh_variation_database_type, "2efc3d4a4a26ebf0dc11859c3bc1f373", {}, "MeshVariationDatabase"},
                    {world_type, "f41c06cbfa33d81c914158775a0185ef", "LevelData", "LevelData"},
                    {object_blueprint_type, "105645bf1fdd27373f1752f05b965a84", {}, "Object group blueprint"},
                    {prefab_type, "134919fc829d1166507c3345a01b1a05", "ObjectBlueprint", "ObjectBlueprint"},
                    {layer_type, "ad30f93dd314013eddab1a00db057512", "LayerAsset", "LayerAsset"},
                    {level_layer_type, "a10ebe0fa1e907ab9b8084e6e894a792", {}, "Level layer"},
                    {terrain_data_type, "9da33aa890c8a92d18493ef2d0193868", "TerrainData", "TerrainData"}};
                for (const auto type : mesh_asset_types) {
                    types.push_back({std::string(type),
                        std::string(type.substr(type.find_last_of(':') + 1)),
                        "MeshAsset",
                        "MeshAsset"});
                }
                return types;
            }
            std::vector<DomainDeclaration> domains() const override {
                return {{"model", model_types(), {DomainClass::wired}, "qcodex.preview.input.model"},
                    {"image", image_types(), {DomainClass::wired}, "qcodex.preview.input.image"},
                    {"animation", {clip_type}, {DomainClass::wired}, "qcodex.preview.input.animation"},
                    {"audio", {newwave_type}, {DomainClass::wired}, "qcodex.preview.input.audio"},
                    {"skeleton", {std::string(skeleton_asset_type)}, {DomainClass::wired}, "qcodex.preview.input.data"},
                    {"model_bundle",
                        {std::string(model_bundle_type)},
                        {DomainClass::wired},
                        "qcodex.preview.input.data"},
                    {"mesh_scattering", {scatter_asset_type}, {DomainClass::wired}, "qcodex.preview.input.data"},
                    {"aftermath",
                        {std::string(aftermath_asset_type)},
                        {DomainClass::wired},
                        "qcodex.preview.input.data"},
                    {"enlighten",
                        {std::string(enlighten_asset_type),
                            enlighten_database_type,
                            std::string(enlighten_shader_asset_type),
                            enlighten_shader_database_type,
                            std::string(render_exported_settings_type)},
                        {DomainClass::wired},
                        "qcodex.preview.input.data"},
                    {"reflection_volume",
                        {std::string(reflection_volume_data_asset_type)},
                        {DomainClass::wired},
                        "qcodex.preview.input.data"},
                    {"map",
                        {world_type,
                            prefab_type,
                            object_blueprint_type,
                            layer_type,
                            level_layer_type,
                            terrain_data_type},
                        {DomainClass::wired},
                        "qcodex.preview.input.scene"},
                    {"character",
                        {std::string(character_asset_type)},
                        {DomainClass::wired},
                        "qcodex.preview.input.scene"},
                    {"equipment",
                        {std::string(equipment_asset_type)},
                        {DomainClass::wired},
                        "qcodex.preview.input.scene"},
                    {"vehicle",
                        {std::string(vehicle_blueprint_type)},
                        {DomainClass::wired},
                        "qcodex.preview.input.scene",
                        "Authored vehicle body and appearance reference"},
                    {"vehicle_material_data",
                        {std::string(shader_parameter_collection_type), std::string(vehicle_model_slot_type)},
                        {DomainClass::wired},
                        "qcodex.preview.input.data"},
                    {"vehicle_model_data",
                        {std::string(vehicle_model_definition_type), std::string(vehicle_physics_asset_type)},
                        {DomainClass::wired},
                        "qcodex.preview.input.data"},
                    {"vehicle_presentation_data",
                        {std::string(vehicle_presentation_proxy_type),
                            std::string(presentation_expression_type),
                            std::string(expression_program_type)},
                        {DomainClass::wired},
                        "qcodex.preview.input.data"},
                    {"vehicle_simulation_data",
                        {std::string(vehicle_motion_machine_type),
                            std::string(vehicle_motion_controller_type),
                            std::string(simulation_expression_type)},
                        {DomainClass::wired},
                        "qcodex.preview.input.data"},
                    {"variation_data",
                        {object_variation_type, mesh_variation_database_type},
                        {DomainClass::wired},
                        "qcodex.preview.input.data"},
                    {"material",
                        {depot_type},
                        {DomainClass::wired},
                        "qcodex.preview.input.material",
                        "Compiled material data and source-qualified base-color preview"}};
            }
            bool recognizes(const std::filesystem::path &path,
                bool &output,
                diagnostics::Failure &failure,
                std::stop_token stop) const override {
                return FormatAdapter{}.accepts(path, output, failure, stop);
            }
            bool discover(const source::SourceContext &context,
                SourceCandidates &output,
                diagnostics::Failure &failure,
                std::stop_token stop) const override {
                std::vector<std::filesystem::directory_entry> entries;
                if (!sources::files(context, true, entries, failure, stop)) {
                    return false;
                }
                std::vector<SourceCandidate> result;
                for (const auto &entry : entries) {
                    if (!FormatAdapter{}.candidate(entry.path())) {
                        continue;
                    }
                    bool accepted;
                    if (!recognizes(entry.path(), accepted, failure, stop)) {
                        return false;
                    }
                    if (accepted) {
                        SourceCandidate candidate;
                        if (!observe(context, entry.path(), candidate, failure, stop)) {
                            return false;
                        }
                        result.push_back(std::move(candidate));
                    }
                }
                output = {std::move(result), {}};
                return true;
            }
            bool observe(const source::SourceContext &context,
                const std::filesystem::path &path,
                SourceCandidate &output,
                diagnostics::Failure &failure,
                std::stop_token stop) const override {
                std::shared_ptr<DirectoryInputs> input;
                if (!prepare_inputs(context, path, input, failure, stop)) {
                    return false;
                }
                SourceCandidate result;
                result.path = path;
                if (!io::encode_path(io::path_key(path).lexically_relative(io::path_key(context.asset_root)),
                        result.provider_key,
                        failure) ||
                    !io::encode_path(path.filename(), result.display_name, failure)) {
                    return false;
                }
                result.observation_key = input->receipt.observation_key;
                result.components = input->receipt.components;
                result.index_memory_bytes = (std::uint64_t{48} << 20) + input->directory.size() * 4;
                output = std::move(result);
                return true;
            }
            bool inspect(const source::SourceContext &context,
                const std::filesystem::path &path,
                SourceInspection &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const SourceProgressSink &) const override {
                std::shared_ptr<DirectoryInputs> input;
                return prepare_inputs(context, path, input, failure, stop) &&
                    read_directory(input, nullptr, output, failure, stop);
            }
            bool index(const source::SourceContext &context,
                const std::filesystem::path &path,
                ISourceIndexSink &sink,
                SourceIndex &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const SourceProgressSink &) const override {
                std::shared_ptr<DirectoryInputs> input;
                SourceInspection result;
                if (!prepare_inputs(context, path, input, failure, stop) ||
                    !read_directory(input, &sink, result, failure, stop)) {
                    return false;
                }
                output = std::move(static_cast<SourceIndex &>(result));
                return true;
            }
            // Content capabilities are deliberately reported independently of the complete native directory.
            bool native_asset(const source::SourceContext &,
                const AssetRef &,
                SourceNative &,
                diagnostics::Failure &operation_failure,
                std::stop_token,
                const catalog::IReferences *) const override {
                return unsupported(operation_failure);
            }
            bool localize(const source::SourceContext &,
                const std::filesystem::path &,
                SourceLocalization &,
                diagnostics::Failure &failure,
                std::stop_token,
                const SourceProgressSink &,
                const LocalizationReadOptions &) const override {
                return unsupported(failure);
            }
            bool file_names_needed(const FileNameTarget &) const override {
                return false;
            }
            bool file_names(const source::SourceContext &,
                const FileNameTarget &,
                SourceNames &,
                diagnostics::Failure &operation_failure,
                std::stop_token) const override {
                return unsupported(operation_failure);
            }
            bool record_available(const AssetRef &ref) const override {
                return specialized_record(ref) || rfl2_record_type(ref.type_id);
            }
            bool specialized_record(const AssetRef &ref) const {
                return model_type(ref.type_id) || image_type(ref.type_id) || audio_available(ref) ||
                    scene_available(ref) || ref.type_id == depot_type || ref.type_id == skeleton_asset_type ||
                    ref.type_id == model_bundle_type || ref.type_id == aftermath_asset_type ||
                    ref.type_id == scatter_asset_type || ref.type_id == enlighten_shader_asset_type ||
                    ref.type_id == enlighten_shader_database_type || ref.type_id == enlighten_asset_type ||
                    ref.type_id == enlighten_database_type || ref.type_id == reflection_volume_data_asset_type ||
                    ref.type_id == render_exported_settings_type || ref.type_id == shader_parameter_collection_type ||
                    ref.type_id == vehicle_model_slot_type || ref.type_id == vehicle_model_definition_type ||
                    ref.type_id == vehicle_physics_asset_type || ref.type_id == vehicle_presentation_proxy_type ||
                    ref.type_id == presentation_expression_type || ref.type_id == expression_program_type ||
                    ref.type_id == vehicle_motion_machine_type || ref.type_id == vehicle_motion_controller_type ||
                    ref.type_id == simulation_expression_type;
            }
            bool record(const source::SourceContext &context,
                const AssetRef &ref,
                SourceRecord &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references,
                bool include_body) const override {
                if (!record_available(ref)) {
                    return unsupported(operation_failure);
                }
                ContentRead read(context, references, stop);
                return read_record(
                    read, ref, !specialized_record(ref), operation_output, operation_failure, include_body);
            }
            bool text(const source::SourceContext &,
                const AssetRef &,
                SourceText &,
                diagnostics::Failure &operation_failure,
                std::stop_token) const override {
                return unsupported(operation_failure);
            }
            bool image_available(const AssetRef &ref) const override {
                return image_type(ref.type_id);
            }
            bool image(const source::SourceContext &context,
                const AssetRef &ref,
                const ImageReadOptions &options,
                SourceImage &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                if (!image_available(ref)) {
                    return unsupported(operation_failure);
                }
                ContentRead read(context, references, stop);
                return read_image(read, ref, options, operation_output, operation_failure);
            }
            bool model_available(const AssetRef &ref) const override {
                return model_type(ref.type_id);
            }
            bool model(const source::SourceContext &context,
                const AssetRef &ref,
                const ModelReadOptions &options,
                SourceModel &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                if (!model_available(ref)) {
                    return unsupported(operation_failure);
                }
                ContentRead read(context, references, stop);
                return read_model(read, ref, options, operation_output, operation_failure);
            }
            bool animation_available(const AssetRef &ref) const override {
                return ref.type_id == clip_type;
            }
            bool animation(const source::SourceContext &context,
                const AssetRef &ref,
                const AnimationReadOptions &,
                SourceAnimation &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                if (!animation_available(ref)) {
                    return unsupported(operation_failure);
                }
                ContentRead read(context, references, stop);
                return read_animation(read, ref, operation_output, operation_failure);
            }
            bool skeleton(const source::SourceContext &context,
                const AssetRef &ref,
                SourceSkeleton &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                if (ref.type_id != skeleton_asset_type) {
                    return unsupported(failure);
                }
                ContentRead read(context, references, stop);
                return read_skeleton(read, ref, output, failure);
            }
            bool audio_available(const AssetRef &ref) const override {
                return ref.type_id == newwave_type;
            }
            bool audio(const source::SourceContext &context,
                const AssetRef &ref,
                SourceAudio &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const catalog::IReferences *references,
                const asset::AudioReadOptions &options) const override {
                if (!audio_available(ref)) {
                    return unsupported(failure);
                }
                ContentRead read(context, references, stop);
                return read_audio(read, ref, options, output, failure);
            }
            bool scene_available(const AssetRef &ref) const override {
                return ref.type_id == world_type || ref.type_id == prefab_type ||
                    ref.type_id == object_blueprint_type || ref.type_id == layer_type ||
                    ref.type_id == level_layer_type || ref.type_id == terrain_data_type ||
                    ref.type_id == character_asset_type || ref.type_id == equipment_asset_type ||
                    ref.type_id == vehicle_blueprint_type;
            }
            bool scene(const source::SourceContext &context,
                const AssetRef &ref,
                const SceneReadOptions &options,
                SourceScene &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                if (!scene_available(ref)) {
                    return unsupported(failure);
                }
                ContentRead read(context, references, stop);
                return read_scene(read, ref, options, output, failure);
            }
            bool material_available(const AssetRef &ref) const override {
                return material_depot(ref);
            }
            bool material(const source::SourceContext &context,
                const AssetRef &ref,
                const MaterialReadOptions &options,
                SourceMaterial &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                if (!material_available(ref) || options.native_fields) {
                    return unsupported(failure);
                }
                ContentRead read(context, references, stop);
                return read_material(read, ref, options, output, failure);
            }
            /** @brief 从材质保留的精确 Texture 发生项补读原生 mip。派生图像没有独立 Texture 输入。 */
            bool material_image(const source::SourceContext &context,
                const SourceReceipt &source,
                const MaterialImage &expected,
                std::uint32_t index,
                const ImageReadOptions &options,
                SourceMaterialImage &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                if (expected.source_asset_id.empty()) {
                    return unavailable_content(failure, "Frostbite derived material image has no independent Texture");
                }
                const auto original =
                    std::ranges::find(source.dependencies, expected.source_asset_id, &AssetRef::asset_id);
                if (original == source.dependencies.end() || original->type_id != texture_type) {
                    failure = {"source_changed", "Frostbite material Texture is absent from the retained dependencies"};
                    return false;
                }
                ContentRead read(context, references, stop);
                SourceImage native;
                if (!read_image(read, *original, options, native, failure)) {
                    return false;
                }
                SourceMaterialImage result;
                static_cast<SourceReceipt &>(result) = std::move(static_cast<SourceReceipt &>(native));
                result.path = source.path;
                result.input_sha256 = source.input_sha256;
                result.observation_key = source.observation_key;
                result.dependencies.push_back(*original);
                result.lease = std::make_shared<MaterialImageLease>(source.lease, std::move(result.lease));
                result.image_index = index;
                result.image.description = std::move(native.image);
                result.image.payload = expected.payload;
                result.image.source_asset_id = expected.source_asset_id;
                result.image.diagnostic = result.image.description.diagnostic;
                output = std::move(result);
                return true;
            }
            bool material_preview(const SourceReceipt &source,
                const AppearanceData &appearance,
                std::uint32_t index,
                const material::InstanceDesc &requested,
                MaterialPreviewPurpose purpose,
                MeshView,
                const SceneGeometry *,
                MaterialPreview &output,
                diagnostics::Failure &failure,
                std::stop_token stop) const override {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (index >= appearance.materials.size() || !source.lease) {
                    return unsupported(failure);
                }
                const auto &data = appearance.materials[index];
                if (data.payload.format != "frostbite.compiled-material" || data.payload.version != 2 ||
                    !data.adaptation || data.adaptation->selected >= data.adaptation->candidates.size()) {
                    return unsupported(failure);
                }
                const auto &selected = data.adaptation->candidates[data.adaptation->selected];
                if (selected.source_preparation != MaterialSourcePreparation::ready || !selected.instance ||
                    selected.diagnostic) {
                    return unsupported(failure);
                }
                const auto &original = *selected.instance;
                if (requested.algorithm != original.algorithm || requested.program != original.program ||
                    requested.textures != original.textures || requested.state != original.state ||
                    requested.preview_geometry != original.preview_geometry) {
                    return unsupported(failure);
                }
                if (!source.lease->verify(failure)) {
                    return false;
                }
                MaterialPreview prepared{index, original, {}};
                if (requested.params != original.params &&
                    !rebind_surface(data.payload, original, requested, prepared.instance, failure)) {
                    return false;
                }
                if (purpose == MaterialPreviewPurpose::geometry) {
                    for (const auto &slot : appearance.model_slots) {
                        if (slot.material != index) {
                            continue;
                        }
                        for (const auto &vertex : slot.vertex_candidates) {
                            if (vertex.selected && vertex.algorithm == original.algorithm) {
                                prepared.vertices.push_back(vertex);
                            }
                        }
                    }
                }
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (!source.lease->verify(failure)) {
                    return false;
                }
                output = std::move(prepared);
                return true;
            }
        };
    }
    std::vector<preview::Binding> preview_bindings() {
        const auto format = format_descriptor().identity;
        return {{format,
                    "frostbite.preview.model",
                    "model",
                    model_types(),
                    {{"qcodex.preview.input.model", 1}, {"qcodex.preview.input.data", 1}},
                    "builtin.preview.model",
                    {"builtin.preview.model", "builtin.preview.data"}},
            {format,
                "frostbite.preview.image",
                "image",
                image_types(),
                {{"qcodex.preview.input.image", 1}, {"qcodex.preview.input.data", 1}},
                "builtin.preview.image",
                {"builtin.preview.image", "builtin.preview.data"}},
            {format,
                "frostbite.preview.audio",
                "audio",
                {newwave_type},
                {{"qcodex.preview.input.audio", 1}, {"qcodex.preview.input.data", 1}},
                "builtin.preview.audio",
                {"builtin.preview.audio", "builtin.preview.data"}},
            {format,
                "frostbite.preview.scene",
                "scene",
                {world_type, prefab_type, object_blueprint_type, layer_type, level_layer_type, terrain_data_type},
                {{"qcodex.preview.input.scene", 1}, {"qcodex.preview.input.data", 1}},
                "builtin.preview.scene",
                {"builtin.preview.scene", "builtin.preview.data"}},
            {format,
                "frostbite.preview.character",
                "character",
                {std::string(character_asset_type)},
                {{"qcodex.preview.input.scene", 1}, {"qcodex.preview.input.data", 1}},
                "builtin.preview.scene",
                {"builtin.preview.scene", "builtin.preview.data"}},
            {format,
                "frostbite.preview.equipment",
                "equipment",
                {std::string(equipment_asset_type)},
                {{"qcodex.preview.input.scene", 1}, {"qcodex.preview.input.data", 1}},
                "builtin.preview.scene",
                {"builtin.preview.scene", "builtin.preview.data"}},
            {format,
                "frostbite.preview.vehicle",
                "vehicle",
                {std::string(vehicle_blueprint_type)},
                {{"qcodex.preview.input.scene", 1}, {"qcodex.preview.input.data", 1}},
                "builtin.preview.scene",
                {"builtin.preview.scene", "builtin.preview.data"}},
            {format,
                "frostbite.preview.vehicle_material_data",
                "vehicle_material_data",
                {std::string(shader_parameter_collection_type), std::string(vehicle_model_slot_type)},
                {{"qcodex.preview.input.data", 1}},
                "builtin.preview.data",
                {"builtin.preview.data"}},
            {format,
                "frostbite.preview.vehicle_model_data",
                "vehicle_model_data",
                {std::string(vehicle_model_definition_type), std::string(vehicle_physics_asset_type)},
                {{"qcodex.preview.input.data", 1}},
                "builtin.preview.data",
                {"builtin.preview.data"}},
            {format,
                "frostbite.preview.vehicle_presentation_data",
                "vehicle_presentation_data",
                {std::string(vehicle_presentation_proxy_type),
                    std::string(presentation_expression_type),
                    std::string(expression_program_type)},
                {{"qcodex.preview.input.data", 1}},
                "builtin.preview.data",
                {"builtin.preview.data"}},
            {format,
                "frostbite.preview.vehicle_simulation_data",
                "vehicle_simulation_data",
                {std::string(vehicle_motion_machine_type),
                    std::string(vehicle_motion_controller_type),
                    std::string(simulation_expression_type)},
                {{"qcodex.preview.input.data", 1}},
                "builtin.preview.data",
                {"builtin.preview.data"}},
            {format,
                "frostbite.preview.animation",
                "animation",
                {clip_type},
                {{"qcodex.preview.input.animation", 1}},
                "builtin.preview.animation",
                {"builtin.preview.animation"}},
            {format,
                "frostbite.preview.skeleton",
                "skeleton",
                {std::string(skeleton_asset_type)},
                {{"qcodex.preview.input.data", 1}},
                "builtin.preview.data",
                {"builtin.preview.data"}},
            {format,
                "frostbite.preview.model_bundle",
                "model_bundle",
                {std::string(model_bundle_type)},
                {{"qcodex.preview.input.data", 1}},
                "builtin.preview.data",
                {"builtin.preview.data"}},
            {format,
                "frostbite.preview.mesh_scattering",
                "mesh_scattering",
                {scatter_asset_type},
                {{"qcodex.preview.input.data", 1}},
                "builtin.preview.data",
                {"builtin.preview.data"}},
            {format,
                "frostbite.preview.aftermath",
                "aftermath",
                {std::string(aftermath_asset_type)},
                {{"qcodex.preview.input.data", 1}},
                "builtin.preview.data",
                {"builtin.preview.data"}},
            {format,
                "frostbite.preview.enlighten",
                "enlighten",
                {std::string(enlighten_asset_type),
                    enlighten_database_type,
                    std::string(enlighten_shader_asset_type),
                    enlighten_shader_database_type,
                    std::string(render_exported_settings_type)},
                {{"qcodex.preview.input.data", 1}},
                "builtin.preview.data",
                {"builtin.preview.data"}},
            {format,
                "frostbite.preview.reflection_volume",
                "reflection_volume",
                {std::string(reflection_volume_data_asset_type)},
                {{"qcodex.preview.input.data", 1}},
                "builtin.preview.data",
                {"builtin.preview.data"}},
            {format,
                "frostbite.preview.variation_data",
                "variation_data",
                {object_variation_type, mesh_variation_database_type},
                {{"qcodex.preview.input.data", 1}},
                "builtin.preview.data",
                {"builtin.preview.data"},
                true},
            {format,
                "frostbite.preview.depot",
                "material",
                {depot_type},
                {{"qcodex.preview.input.data", 1}, {"qcodex.preview.input.material", 1}},
                "builtin.preview.data",
                {"builtin.preview.data", "builtin.preview.material"}}};
    }

    std::unique_ptr<source::IFormatAdapter> create_format_adapter() {
        return std::make_unique<FormatAdapter>();
    }
    std::unique_ptr<asset::ISourceAdapter> create_source_adapter() {
        return std::make_unique<SourceAdapter>();
    }
}
