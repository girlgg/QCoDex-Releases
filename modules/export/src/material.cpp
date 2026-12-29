#include "export_inputs.hpp"
#include <qcodex/asset/display_name.hpp>
#include <qcodex/localization/message.hpp>
#include "generic.hpp"
// Export source material, image slots and optional full-resolution attachments independently of preview adaptation.
#include "material.hpp"
#include "image_attachments.hpp"
#include "codec.hpp"
#include <qcodex/catalog/service.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
namespace qcodex::exporting::material_document {
    /// @brief 原始材质导出的普通诊断，消息按稳定英文呈现。
    struct Diagnostic {
        std::string code, message;
    };
    /// @brief 提供方原始私有载荷；导出器只记录身份和原始字节，不解释其内容。
    struct Payload {
        std::string provider_id, format;
        std::uint32_t version = 0;
        std::vector<std::uint16_t> bytes;
    };
    struct Slot {
        std::uint32_t index = 0;
        std::optional<std::uint32_t> image;
        std::optional<Diagnostic> diagnostic;
    };
    struct Material {
        std::string logical_key;
        std::optional<std::string> name;
        std::vector<Slot> slots;
        std::optional<std::uint32_t> base_color;
        std::vector<Diagnostic> diagnostics;
        std::optional<Payload> provider_payload;
        std::optional<glz::raw_json> native_fields;
        std::vector<asset::MaterialSourceBinding> bindings;
    };
    struct ImageDescription {
        std::string logical_key;
        std::optional<std::string> name;
        std::uint32_t width = 0, height = 0, depth = 1, array_layers = 1, mip_count = 0;
        std::optional<std::uint32_t> mip;
        std::uint32_t dxgi_format = 0;
        bool srgb = false;
        std::string source_sha256;
    };
    struct Image {
        ImageDescription image;
        std::optional<std::string> file;
    };
    /// @brief 原生材质、槽和全部已声明图像的导出文档，不消费预览适配。
    struct Document {
        unsigned schema_version = 1;
        Material material;
        std::vector<Image> images;
        std::optional<Payload> provider_payload;
    };
}
namespace qcodex::exporting::detail::material_input {
    /// @brief 原始材质及独立补载图像的实际输入，保留根资产与完整依赖引用。
    struct Record {
        wire::Reference asset;
        std::string input_sha256, adapter_revision, reader_revision, source_path;
        std::vector<wire::Component> components;
        std::vector<wire::Reference> dependencies;
    };
}
namespace qcodex::exporting::detail {
    bool MaterialExport::verify(diagnostics::Failure &operation_failure) const {
        const auto &source = input->source;
        if (!source.lease) {
            operation_failure = diagnostics::Failure{"invalid_export",
                qcodex::localization::message("message.material.material_export_lacks_a_source_lease")};
            return false;
        }
        if (!source.lease->verify(operation_failure)) {
            return false;
        }

        for (const auto &image : input->image_sources) {
            if (!image.lease) {
                operation_failure = diagnostics::Failure{"invalid_export",
                    qcodex::localization::message("message.material.material_image_export_lacks_a_source_lease")};
                return false;
            }
            if (!image.lease->verify(operation_failure)) {
                return false;
            }
        }
        return true;
    }
    bool MaterialExport::inputs(std::string &output, diagnostics::Failure &failure) const {
        const auto &source = input->source;
        std::vector<material_input::Record> records;
        const auto add = [&](const asset::SourceReceipt &value) {
            material_input::Record record;
            if (!reference_record(source.asset, record.asset, failure) ||
                !component_records(value.components, record.components, failure) ||
                !io::encode_path(value.path, record.source_path, failure)) {
                return false;
            }
            record.input_sha256 = value.input_sha256;
            record.adapter_revision = value.adapter_revision;
            record.reader_revision = value.reader_revision;
            for (const auto &ref : value.dependencies) {
                wire::Reference dependency;
                if (!reference_record(ref, dependency, failure)) {
                    return false;
                }
                record.dependencies.push_back(std::move(dependency));
            }
            records.push_back(std::move(record));
            return true;
        };
        if (!add(source)) {
            return false;
        }
        for (const auto &image : input->image_sources) {
            if (!add(image)) {
                return false;
            }
        }
        return encode_json_record(records, output, failure);
    }
    bool prepare_material(const PrepareRequest &input,
        const MaterialConfiguration &config,
        MaterialExport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto &source_data = input.source;
        const auto &catalog = source_data.catalog;
        const auto &ref = source_data.ref;
        std::optional<asset::ImageReadOptions> image;
        if (config.textures) {
            image = ExportInputs::image_options(config.image, config.texture_format == TextureFormat::dds);
        }
        auto &materials = input.inputs.materials;
        const auto found = std::ranges::find_if(materials, [&](const auto &entry) {
            return bool(entry.first) == bool(image) && (!image || ExportInputs::same_image(*entry.first, *image));
        });
        input.inputs.record(found != materials.end());
        if (found != materials.end()) {
            MaterialExport cached{found->second};
            if (!cached.verify(operation_failure)) {
                return false;
            }
            operation_output = std::move(cached);
            return true;
        }
        asset::MaterialReadOptions options;
        options.native_fields = true;
        auto loaded_material = std::make_shared<MaterialInput>();
        auto &out = *loaded_material;
        bool complete = true;
        if (!catalog.material(source_data.installation, ref, out.source, operation_failure, options, stop)) {
            return false;
        }
        if (out.source.material >= out.source.appearance.materials.size()) {
            operation_failure =
                invalid(qcodex::localization::message("message.material.material_export_root_index_out_of_range"));
            return false;
        }
        if (image) {
            for (std::uint32_t index = 0; index < out.source.appearance.images.size(); ++index) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                auto &value = out.source.appearance.images[index];
                if (diagnostics::Failure read_attempt_1_failure; ![&]() {
                    asset::SourceMaterialImage loaded;
                    if (!catalog.material_image(source_data.installation,
                            ref,
                            out.source,
                            out.source.appearance,
                            index,
                            loaded,
                            read_attempt_1_failure,
                            *image,
                            stop)) {
                        return false;
                    }
                    value = std::move(loaded.image);
                    out.image_sources.push_back(std::move(static_cast<asset::SourceReceipt &>(loaded)));
                    return true;
                }()) {
                    const auto &texture_failure = read_attempt_1_failure;
                    if (texture_failure.kind == diagnostics::FailureKind::cancelled ||
                        texture_failure.code == "source_changed") {
                        operation_failure = texture_failure;
                        return false;
                    }
                    complete = false;
                    value.diagnostic = asset::DataDiagnostic{texture_failure.code, texture_failure.message};
                }
            }
        }
        MaterialExport prepared{std::move(loaded_material)};
        if (!prepared.verify(operation_failure)) {
            return false;
        }
        if (complete) {
            materials.emplace_back(image, prepared.input);
        }
        operation_output = std::move(prepared);
        return true;
    }
    bool encode_material(MaterialExport &prepared,
        const MaterialConfiguration &config,
        Transaction &transaction,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if (!prepared.verify(operation_failure)) {
            return false;
        }

        const auto &source = prepared.input->source;
        const auto &appearance = source.appearance;
        const auto &material = appearance.materials.at(source.material);
        std::map<std::string, std::string> written;
        std::vector<std::optional<std::string>> files;
        if (!encode_images(source,
                source.asset,
                appearance,
                config.textures,
                config.texture_format,
                config.allow_missing_textures,
                transaction,
                written,
                prepared.warnings,
                files,
                operation_failure,
                stop)) {
            return false;
        }
        namespace output = material_document;
        const auto payload = [](const asset::ProviderPayload &value) -> std::optional<output::Payload> {
            if (value.provider_id.empty() && value.format.empty() && value.bytes.empty()) {
                return std::nullopt;
            }
            return output::Payload{
                value.provider_id, value.format, value.version, {value.bytes.begin(), value.bytes.end()}};
        };
        const auto diagnostic = [](const asset::DataDiagnostic &value) -> output::Diagnostic {
            return {value.code, localization::render(value.message, "en")};
        };
        output::Document result;
        result.material.logical_key = material.logical_key;
        if (material.name) {
            result.material.name = asset::display_name(*material.name);
        }
        result.material.base_color = material.base_color;
        if (material.native_fields) {
            result.material.native_fields = glz::raw_json{material.native_fields->fields_json};
            result.material.bindings = material.native_fields->bindings;
        }
        result.material.provider_payload = payload(material.payload);
        result.provider_payload = payload(source.asset.payload);
        for (const auto &slot : material.texture_slots) {
            result.material.slots.push_back(
                {slot.index, slot.image, slot.diagnostic ? std::optional(diagnostic(*slot.diagnostic)) : std::nullopt});
        }
        for (const auto &value : material.diagnostics) {
            result.material.diagnostics.push_back(diagnostic(value));
        }
        for (std::size_t i = 0; i < appearance.images.size(); ++i) {
            const auto &image = appearance.images[i].description;
            result.images.push_back({{image.logical_key,
                                         image.name ? std::optional(asset::display_name(*image.name)) : std::nullopt,
                                         image.width,
                                         image.height,
                                         image.depth,
                                         image.array_layers,
                                         image.mip_count,
                                         image.selected_mip,
                                         image.dxgi_format,
                                         image.srgb,
                                         image.source_sha256},
                files[i]});
        }
        std::string json_text;
        if (!encode_json_record(result, json_text, operation_failure)) {
            return false;
        }
        std::filesystem::path relative;
        if (!transaction.primary("json", relative, operation_failure)) {
            return false;
        }
        if (!encode_json(
                transaction, relative, "primary", std::move(json_text), config.pretty, operation_failure, stop)) {
            return false;
        }

        return prepared.verify(operation_failure);
    }
} // namespace qcodex::exporting::detail
