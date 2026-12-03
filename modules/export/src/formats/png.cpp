#include <qcodex/io/file_lock.hpp>
#include <qcodex/image/png.hpp>
#include <qcodex/image/pixels.hpp>
#include <qcodex/assets/image.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/export/png.hpp>
#include <qcodex/export/results.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <format>
#include <cmath>
#include <chrono>

namespace qcodex::exporting {
    bool write_png(const std::filesystem::path &path,
        const asset::SourceImage &source,
        std::uint64_t &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const PngOptions &options) {
        if (!source.lease) {
            operation_failure = diagnostics::Failure{
                "invalid_record", qcodex::localization::message("message.dds.image_has_no_publication_lease")};
            return false;
        }
        if (!source.lease->verify(operation_failure)) {
            return false;
        }

        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const auto &image = source.image;
        if (image.diagnostic) {
            operation_failure = diagnostics::Failure{image.diagnostic->code, image.diagnostic->message};
            return false;
        }
        if (!assets::native_payload_complete(image)) {
            operation_failure = {"invalid_image", "PNG requires complete original selected-mip payload"};
            return false;
        }
        if (!std::isfinite(options.exposure) || options.exposure < .25f || options.exposure > 4 ||
            (options.channel && *options.channel > 3)) {
            operation_failure = diagnostics::Failure{"invalid_export",
                qcodex::localization::message("message.png.png_exposure_or_channel_exceeds_the_original_limits")};
            return false;
        }
        const auto level = *image.selected_mip;
        const auto width = (std::max)(1u, image.width >> level);
        const auto height = (std::max)(1u, image.height >> level);
        std::size_t plane_bytes;
        if (!image::encoded_size(width, height, image.dxgi_format, plane_bytes, operation_failure)) {
            return false;
        }
        // PNG exports the first layer/face and the middle depth slice, independently of viewport selection.
        const auto slice = image.dimension == asset::ImageDimension::d3 ? (std::max)(1u, image.depth >> level) / 2 : 0;
        const auto native = std::span(image.native_payload()).subspan(std::size_t(slice) * plane_bytes, plane_bytes);
        std::vector<std::uint8_t> pixels;
        if (!image::display_rgba8(native,
                width,
                height,
                image.dxgi_format,
                pixels,
                operation_failure,
                {false, options.exposure},
                cancel)) {
            return false;
        }
        if (options.channel) {
            std::vector<std::uint8_t> gray;
            if (!image::extract_channel(pixels, *options.channel, gray, operation_failure, cancel)) {
                return false;
            }
            pixels = std::move(gray);
        }
        std::vector<std::byte> bytes;
        if (!image::encode_png(width, height, pixels, bytes, operation_failure, options.channel.has_value(), cancel)) {
            return false;
        }
        if (!io::publish_atomically(
                path, bytes, operation_failure, cancel, [&](diagnostics::Failure &publication_issue) {
            return source.lease->verify(publication_issue);
        })) {
            return false;
        }

        operation_output = bytes.size();
        return true;
    }
} // namespace qcodex::exporting

#include "image.hpp"
#include <qcodex/io/path.hpp>
namespace qcodex::exporting::detail {
    namespace manifest_records {
        struct FrameContract {
            std::string id;
            unsigned version = 1;
        };
        /// @brief 已完成渲染帧的 PNG 清单头部，不构造原始资产来源。
        struct FrameHeader {
            unsigned schema_version = 1;
            FrameContract contract;
            std::string exporter;
            glz::raw_json frame;
        };
    }

    namespace {
        struct RenderedPngOptions {
            bool values(SettingsValue &output, diagnostics::Failure &) const {
                output = SettingsValue::object_t{};
                return true;
            }
        };
        const ExporterInfo rendered_png_info{"builtin.rendered.png", "Rendered PNG", "qcodex.rendered-frame", "png"};
        class RenderedPng final : public Exporter {
        public:
            const ExporterInfo &descriptor() const override {
                return rendered_png_info;
            }
            bool parse(const SettingsValue &values,
                Options &operation_output,
                diagnostics::Failure &operation_failure,
                std::uint32_t version) const override {
                if (version != 1 || !values.is_object() || !values.empty()) {
                    operation_failure = invalid("Rendered PNG options must be an empty version 1 object");
                    return false;
                }
                operation_output = Options(RenderedPngOptions{});
                return true;
            }
            bool serialize(const Options &options,
                SettingsValue &operation_output,
                diagnostics::Failure &operation_failure) const override {
                if (!options.is<RenderedPngOptions>()) {
                    operation_failure = invalid("Options do not belong to rendered PNG");
                    return false;
                }
                operation_output = SettingsValue::object_t{};
                return true;
            }
            bool validate(const Options &options,
                const render::RenderedFrame &frame,
                diagnostics::Failure &operation_failure) const override {
                if (SettingsValue validated_document; !serialize(options, validated_document, operation_failure)) {
                    return false;
                }
                if (!frame.width || !frame.height || frame.row_bytes != std::uint64_t(frame.width) * 4 ||
                    frame.pixels.size() != frame.row_bytes * frame.height ||
                    frame.layout != render::PixelLayout::rgba8 ||
                    frame.color_space != render::ColorSpace::display_srgb ||
                    frame.color_transform != render::ColorTransform::display_ready) {
                    operation_failure = invalid("Rendered PNG requires complete display-ready sRGB RGBA8 rows");
                    return false;
                }
                return true;
            }
            bool execute(const FrameData &data,
                const ExecuteRequest &request,
                Exported &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) override {
                if (!data.frame) {
                    operation_failure = invalid("Rendered PNG requires a completed frame");
                    return false;
                }
                const auto &frame = *data.frame;
                if (!validate(request.options, frame, operation_failure)) {
                    return false;
                }

                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (data.verify) {
                    if (!data.verify(operation_failure)) {
                        return false;
                    }
                }
                io::FileLock output_lock;
                if (!lock_output(request.output, output_lock, operation_failure, stop)) {
                    return false;
                }
                OutputTarget target;
                if (!select_target(request, rendered_png_info, target, operation_failure)) {
                    return false;
                }
                if (target.skipped) {
                    operation_output = Exported{target.primary, {}, RenderedImageDetails{.skipped = true}, true};
                    return true;
                }
                const auto encoding = std::chrono::steady_clock::now();
                std::vector<std::byte> bytes;
                if (!image::encode_png(frame.width,
                        frame.height,
                        {reinterpret_cast<const std::uint8_t *>(frame.pixels.data()), frame.pixels.size()},
                        bytes,
                        operation_failure,
                        false,
                        stop)) {
                    return false;
                }
                const auto encode_ns =
                    std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - encoding)
                        .count();
                const auto publishing = std::chrono::steady_clock::now();
                std::unique_ptr<qcodex::exporting::detail::Transaction> transaction;
                if (!Transaction::create(
                        request.staging, target.destination, target.stem, transaction, operation_failure, stop)) {
                    return false;
                }
                std::filesystem::path relative;
                if (!transaction->primary("png", relative, operation_failure)) {
                    return false;
                }
                std::filesystem::path path;
                if (!transaction->reserve(relative, path, operation_failure)) {
                    return false;
                }
                if (!io::publish_atomically(
                        path, bytes, operation_failure, stop, [&](diagnostics::Failure &publication_issue) {
                    if (!data.verify) {
                        return true;
                    }
                    return data.verify(publication_issue);
                })) {
                    return false;
                }

                const auto metadata = glz::obj{"width",
                    frame.width,
                    "height",
                    frame.height,
                    "frame",
                    frame.frame_number,
                    "time_seconds",
                    frame.time_seconds,
                    "color_space",
                    "display_srgb",
                    "conversion",
                    "display_ready",
                    "bytes",
                    bytes.size()};
                if (!transaction->record(relative, "primary", operation_failure, metadata)) {
                    return false;
                }

                std::string metadata_text;
                if (!encode_json_record(metadata, metadata_text, operation_failure)) {
                    return false;
                }
                const manifest_records::FrameHeader header{
                    1, {rendered_png_info.contract, 1}, rendered_png_info.id, glz::raw_json{std::move(metadata_text)}};
                if (!transaction->manifest(header, operation_failure)) {
                    return false;
                }

                if (data.verify) {
                    if (!data.verify(operation_failure)) {
                        return false;
                    }
                }
                if (std::filesystem::path validated_path; !transaction->publish(
                        request.settings.existing == ExistingFiles::overwrite, validated_path, operation_failure)) {
                    return false;
                }
                RenderedImageDetails published;
                published.width = frame.width;
                published.height = frame.height;
                published.frame = frame.frame_number;
                published.time_seconds = frame.time_seconds;
                published.bytes = bytes.size();
                published.png_encode_ns = static_cast<std::uint64_t>(encode_ns);
                published.publish_ns = static_cast<std::uint64_t>(
                    std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - publishing)
                        .count());
                operation_output = Exported{target.primary, {}, std::move(published)};
                return true;
            }
        };
    } // namespace
    void register_png(std::vector<ExportFactory> &factories) {
        factories.push_back({rendered_png_info, [] {
            return std::make_unique<RenderedPng>();
        }});
        factories.push_back(source_factory<PngExportOptions, ImageExport>(
            {"builtin.image.png", localization::message("message.service.png_image"), "qcodex.image", "png"},
            [](const SourceData &data,
                const ExecuteRequest &request,
                const PngExportOptions &options,
                ImageExport &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) {
            return prepare_image(data, request, options, true, operation_output, operation_failure, stop);
        },
            [](ImageExport &prepared,
                const PngExportOptions &options,
                Transaction &transaction,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) {
            return encode_image(prepared, options, transaction, true, operation_failure, stop);
        }));
    }
} // namespace qcodex::exporting::detail
