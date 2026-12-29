#include "image.hpp"
#include <qcodex/export/png.hpp>
#include <qcodex/assets/image.hpp>
#include <qcodex/export/dds.hpp>
namespace qcodex::exporting::detail::image_input {
    /// @brief 原始图像来源与可选定义输入；没有定义依赖时不写出额外列表。
    struct Record {
        wire::Reference asset;
        std::string input_sha256, reader_revision, source_path, image_source, image_source_sha256;
        std::optional<wire::Dictionary> name_dictionary;
        std::optional<std::vector<wire::Reference>> definitions;
        std::optional<std::vector<wire::Component>> components;
    };
}
template<> struct glz::meta<qcodex::exporting::detail::image_input::Record> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view key, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return (key == "definitions" || key == "components") && !value;
        }
        return false;
    }
};
namespace qcodex::exporting::detail {
    bool ImageExport::verify(diagnostics::Failure &operation_failure) const {
        if (!source->lease) {
            operation_failure =
                invalid(localization::message("message.service.export_source_has_no_stable_input_lease"));
            return false;
        }
        return source->lease->verify(operation_failure);
    }
    bool ImageExport::inputs(std::string &output, diagnostics::Failure &failure) const {
        image_input::Record record;
        if (!reference_record(ref, record.asset, failure) ||
            !io::encode_path(source->path, record.source_path, failure)) {
            return false;
        }
        record.input_sha256 = source->input_sha256;
        record.reader_revision = source->reader_revision;
        record.image_source = source->image.source;
        record.image_source_sha256 = source->image.source_sha256;
        record.name_dictionary = dictionary_record(source->name_dictionary);
        if (!source->dependencies.empty()) {
            record.definitions.emplace();
            record.components.emplace();
            for (const auto &ref : source->dependencies) {
                wire::Reference dependency;
                if (!reference_record(ref, dependency, failure)) {
                    return false;
                }
                record.definitions->push_back(std::move(dependency));
            }
            if (!component_records(source->components, *record.components, failure)) {
                return false;
            }
        }
        return encode_json_record(std::array{std::move(record)}, output, failure);
    }
    ImageExportDetails ImageExport::details(std::string_view format) const {
        const auto &image = source->image;
        return {"qcodex.image-export/1",
            "ok",
            ref.asset_id,
            format == "png" ? "png" : "dds-dx10",
            source->input_sha256,
            source->reader_revision,
            image.source,
            image.source_sha256,
            {image.logical_key,
                image.width,
                image.height,
                image.depth,
                image.array_layers,
                image.dxgi_format,
                image.internal_format,
                image.srgb,
                image.mip_count,
                image.selected_mip.value_or(0),
                format == "png" ? std::size_t{1} : image.native_mips().size()}};
    }
    bool prepare_image(const PrepareRequest &input,
        const ImageConfiguration &config,
        bool png,
        ImageExport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto options = ExportInputs::image_options(config, !png);
        const auto &data = input.source;
        auto &images = input.inputs.images;
        const auto found = std::ranges::find_if(images, [&](const auto &entry) {
            return ExportInputs::same_image(entry.first, options);
        });
        std::shared_ptr<const asset::SourceImage> source;
        input.inputs.record(found != images.end());
        if (found != images.end()) {
            source = found->second;
        } else if (!data.catalog.image_shared(data.installation, data.ref, source, operation_failure, options, stop)) {
            return false;
        }
        if (source->image.diagnostic) {
            operation_failure = {source->image.diagnostic->code, source->image.diagnostic->message};
            return false;
        }
        if (!assets::native_payload_complete(source->image, !png)) {
            operation_failure = {"invalid_image", "Image export requires complete original mip payload and dimensions"};
            return false;
        }
        ImageExport prepared{std::move(source), data.ref};
        if (!prepared.verify(operation_failure)) {
            return false;
        }

        if (found == images.end()) {
            images.emplace_back(options, prepared.source);
        }
        operation_output = std::move(prepared);
        return true;
    }
    bool encode_image(ImageExport &prepared,
        const ImageConfiguration &config,
        Transaction &transaction,
        bool png,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto &source = *prepared.source;
        const std::string format = png ? "png" : "dds";
        std::filesystem::path relative;
        if (!transaction.primary(format, relative, operation_failure)) {
            return false;
        }
        std::filesystem::path path;
        if (!transaction.reserve(relative, path, operation_failure)) {
            return false;
        }
        if (png) {
            if (std::uint64_t validated_count;
                !write_png(path, source, validated_count, operation_failure, stop, {config.exposure, {}})) {
                return false;
            }
            if (config.channel_views) {
                for (std::uint32_t channel = 0; channel < 4; ++channel) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    const std::string label(1, "RGBA"[channel]);
                    std::filesystem::path name;
                    if (!transaction.primary("png", name, operation_failure, "_ch" + label)) {
                        return false;
                    }
                    std::filesystem::path path;
                    if (!transaction.reserve(name, path, operation_failure)) {
                        return false;
                    }
                    std::uint64_t operation_checked_value;
                    if (!write_png(path,
                            source,
                            operation_checked_value,
                            operation_failure,
                            stop,
                            {config.exposure, channel})) {
                        return false;
                    }

                    if (!transaction.record(name, "view", operation_failure, glz::obj{"channel", label})) {
                        return false;
                    }
                }
            }
        } else {
            std::uint64_t operation_checked_value;
            if (!write_dds(path, source, operation_checked_value, operation_failure, stop)) {
                return false;
            }
        }
        return transaction.record(relative,
            "primary",
            operation_failure,
            glz::obj{"format",
                format,
                "mip",
                *source.image.selected_mip,
                "width",
                source.image.width,
                "height",
                source.image.height,
                "output_width",
                (std::max)(1u, source.image.width >> *source.image.selected_mip),
                "output_height",
                (std::max)(1u, source.image.height >> *source.image.selected_mip)});
    }
} // namespace qcodex::exporting::detail
