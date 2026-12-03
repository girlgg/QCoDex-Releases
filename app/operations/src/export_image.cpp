#include <qcodex/application/export.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/localization/message.hpp>
namespace qcodex::application {
    bool export_image(const exporting::Service &exports,
        const catalog::Service &catalog,
        const source::SourceContext &installation,
        const ImageExportRequest &input,
        ImageExportResult &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const bool png = io::filename_equals(input.output.extension(), L".png");
        if (!png && !io::filename_equals(input.output.extension(), L".dds")) {
            operation_failure = diagnostics::Failure{
                "unsupported_export_format", localization::message("message.main.image_output_must_use_png_or_dds")};
            return false;
        }
        exporting::ImageConfiguration options;
        options.quality = input.mip ? exporting::ImageQuality::mip : exporting::ImageQuality::highest;
        options.mip = input.mip.value_or(0);
        catalog::CatalogEntry asset;
        if (!catalog.asset(installation, input.asset, asset, operation_failure, stop)) {
            return false;
        }
        exporting::TaskSettings settings;
        settings.existing = exporting::ExistingFiles::error;

        exporting::Options format_options;
        if (png) {
            exporting::PngExportOptions value;
            static_cast<exporting::ImageConfiguration &>(value) = options;
            format_options = std::move(value);
        } else {
            exporting::DdsExportOptions value;
            value.quality = options.quality;
            value.mip = options.mip;
            format_options = std::move(value);
        }
        qcodex::exporting::Exported result;
        if (!exports.execute_one(installation,
                asset.ref,
                asset.name,
                png ? "builtin.image.png" : "builtin.image.dds",
                input.output,
                std::move(format_options),
                result,
                operation_failure,
                settings,
                stop)) {
            return false;
        }
        // Publication has committed; optional presentation work must not convert a
        // late cancellation into a cancelled export.
        std::error_code error;
        const auto bytes = std::filesystem::file_size(result.output, error);
        if (error) {
            operation_failure =
                diagnostics::Failure{"export_io", io::error_message(error), diagnostics::FailureKind::error, error};
            return false;
        }
        auto *details = std::any_cast<exporting::ImageExportDetails>(&result.details);
        if (!details) {
            operation_failure = {"invalid_export", "The image exporter did not return image publication details"};
            return false;
        }
        operation_output = ImageExportResult{std::move(*details), bytes};
        return true;
    }
} // namespace qcodex::application
