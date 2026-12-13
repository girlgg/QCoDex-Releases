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
#include <set>
#include <format>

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
    };
}
namespace qcodex::exporting::detail {
    bool ModelExport::verify(diagnostics::Failure &operation_failure) const {
        for (const auto &source : documents) {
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
        for (const auto &source : documents) {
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
            records.push_back(std::move(record));
        }
        return encode_json_record(records, output, failure);
    }
    bool prepare_model(const SourceData &source_data,
        const ExecuteRequest &request,
        const ModelConfiguration &config,
        ModelExport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        ModelSkinning skinning) {
        const auto &catalog = source_data.catalog;
        const auto &ref = source_data.ref;
        asset::ModelReadOptions options;
        options.lod = config.lod_mode == LodMode::one ? config.lod : 0;
        options.materials = true;
        options.native_fields = true;
        options.dependency_selections = config.dependency_selections;
        options.images = config.textures;

        options.image_options.rgba = false;
        options.image_options.native_mips = config.texture_format == TextureFormat::dds;

        if (config.image.quality == ImageQuality::highest) {
            options.image_options.mip = 0;
        } else if (config.image.quality == ImageQuality::mip) {
            options.image_options.mip = config.image.mip;
        }
        ModelExport result;
        const auto prepare_lod = [&](asset::SourceModel &source, diagnostics::Failure &failure) {
            if (skinning == ModelSkinning::supported && config.allow_reference_pose) {
                if (!source.model.validate(failure)) {
                    return false;
                }
                for (auto &mesh : source.model.meshes) {
                    const auto restriction = mesh.skin ? skin_export_restriction(*mesh.skin) : std::nullopt;
                    if (restriction) {
                        auto warning = localization::message(
                            "message.model.exported_mesh_as_reference_pose", {restriction->message});
                        if (std::ranges::find(result.warnings, warning) == result.warnings.end()) {
                            result.warnings.push_back(std::move(warning));
                        }
                        mesh.skin.reset();
                    }
                }
            }
            return require_exportable_model(source, failure, skinning);
        };
        asset::SourceModel read_1;
        if (!catalog.model(source_data.installation, ref, read_1, operation_failure, options, stop)) {
            return false;
        }
        result.documents.push_back(std::move(read_1));
        if (!prepare_lod(result.documents.front(), operation_failure)) {
            return false;
        }

        if (result.documents.front().model.selected_lod != options.lod) {
            operation_failure = invalid(qcodex::localization::message(
                "message.model.the_requested_lod_does_not_exist_silent_substitution_is_not_allowed"));
            return false;
        }
        if (config.lod_mode == LodMode::all) {
            const auto lods = result.documents.front().model.lods;
            for (const auto &level : lods) {
                if (level.index != options.lod) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    auto next = options;
                    next.lod = level.index;
                    asset::SourceModel source;
                    if (!catalog.model(source_data.installation, ref, source, operation_failure, next, stop)) {
                        return false;
                    }
                    if (source.model.selected_lod != level.index) {
                        operation_failure = invalid(qcodex::localization::message(
                            "message.model.the_requested_lod_does_not_exist_silent_substitution_is_not_allowed"));
                        return false;
                    }
                    if (!prepare_lod(source, operation_failure)) {
                        return false;
                    }

                    result.documents.push_back(std::move(source));
                }
            }
        }
        if (!result.verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool prepare_model_images(ModelExport &prepared,
        const ModelConfiguration &config,
        Transaction &transaction,
        ModelImages &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::map<std::string, std::string> written;
        ModelImages images;
        for (const auto &source : prepared.documents) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (!require_exportable_model(source, operation_failure)) {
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
        operation_output = std::move(images);
        return true;
    }
    bool record_model_lods(const ModelExport &prepared,
        Transaction &transaction,
        const std::filesystem::path &file,
        diagnostics::Failure &operation_failure) {
        std::vector<std::uint32_t> lods;
        for (const auto &source : prepared.documents) {
            lods.push_back(source.model.selected_lod);
        }
        return transaction.record(file, "primary", operation_failure, glz::obj{"lods", std::move(lods)});
    }
} // namespace qcodex::exporting::detail
