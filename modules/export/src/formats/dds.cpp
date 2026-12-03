#include <qcodex/localization/message.hpp>
// DX10 DDS encoder from frozen modules/export/src/encoders/dds.rs.
#include <qcodex/export/dds.hpp>
#include <qcodex/assets/image.hpp>
#include <qcodex/image/pixels.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>

namespace qcodex::exporting {
    namespace {
        diagnostics::Failure invalid(localization::Text message) {
            return diagnostics::Failure{"invalid_image", message};
        }
        bool multiply(
            std::size_t a, std::size_t b, std::size_t &operation_output, diagnostics::Failure &operation_failure) {
            if (a && b > SIZE_MAX / a) {
                operation_failure = invalid(qcodex::localization::message("message.dds.dds_image_extent_overflow"));
                return false;
            }
            operation_output = a * b;
            return true;
        }
        struct Extent {
            std::size_t size, pitch;
            bool compressed;
        };
        bool extent(std::uint32_t w,
            std::uint32_t h,
            std::uint32_t f,
            Extent &operation_output,
            diagnostics::Failure &operation_failure) {
            image::SurfaceLayout layout;
            if (!image::surface_layout(w, h, f, layout, operation_failure)) {
                return false;
            }
            operation_output = {layout.slice_bytes, layout.compressed ? 0 : layout.row_bytes, layout.compressed};
            return true;
        }
        void put(std::vector<std::uint8_t> &bytes, std::size_t at, std::uint32_t n) {
            for (std::size_t i = 0; i < 4; ++i) {
                bytes[at + i] = static_cast<std::uint8_t>(n >> (i * 8));
            }
        }
    } // namespace
    bool write_dds(const std::filesystem::path &path,
        const asset::SourceImage &source,
        std::uint64_t &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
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
        if (image.dimension != asset::ImageDimension::d2 || image.depth != 1 || image.array_layers != 1) {
            operation_failure = invalid(qcodex::localization::message(
                "message.dds.the_original_dds_exporter_supports_two_dimensional_single_layer_images_only"));
            return false;
        }
        if (!assets::native_payload_complete(image, true)) {
            operation_failure = {"invalid_image", "DDS requires complete original mip payload and dimensions"};
            return false;
        }
        const auto start = *image.selected_mip;
        std::vector<std::span<const std::uint8_t>> payloads;
        if (!image.native_mips().empty()) {
            for (const auto &mip : image.native_mips()) {
                if (cancel.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                payloads.push_back(mip.bytes);
            }
        } else {
            payloads.push_back(image.native_payload());
        }
        const auto width = (std::max)(1u, image.width >> start);
        const auto height = (std::max)(1u, image.height >> start);
        Extent first;
        if (!extent(width, height, image.dxgi_format, first, operation_failure)) {
            return false;
        }
        std::size_t size = 0;
        for (const auto p : payloads) {
            if (p.size() > UINT32_MAX - size) {
                operation_failure = invalid(
                    qcodex::localization::message("message.dds.dds_native_payload_exceeds_original_u32_length"));
                return false;
            }
            size += p.size();
        }
        const auto pitch = first.compressed ? payloads.front().size() : first.pitch;
        if (pitch > UINT32_MAX) {
            operation_failure = invalid(qcodex::localization::message("message.dds.dds_pitch_exceeds_u32_length"));
            return false;
        }
        std::vector<std::uint8_t> bytes(148, 0);
        bytes[0] = 'D';
        bytes[1] = 'D';
        bytes[2] = 'S';
        bytes[3] = ' ';
        put(bytes, 4, 124);
        const auto count = static_cast<std::uint32_t>(payloads.size());
        put(bytes, 8, 0x1007u | (first.compressed ? 0x80000u : 8u) | (count > 1 ? 0x20000u : 0u));
        put(bytes, 12, height);
        put(bytes, 16, width);
        put(bytes, 20, static_cast<std::uint32_t>(pitch));
        put(bytes, 28, count);
        put(bytes, 76, 32);
        put(bytes, 80, 4);
        bytes[84] = 'D';
        bytes[85] = 'X';
        bytes[86] = '1';
        bytes[87] = '0';
        put(bytes, 108, 0x1000u | (count > 1 ? 0x408u : 0u));
        put(bytes, 128, image.dxgi_format);
        put(bytes, 132, 3);
        put(bytes, 140, 1);
        bytes.reserve(148 + size);
        for (const auto p : payloads) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            bytes.insert(bytes.end(), p.begin(), p.end());
        }
        if (!source.lease->verify(operation_failure)) {
            return false;
        }

        if (!io::publish_atomically(path,
                std::as_bytes(std::span(bytes)),
                operation_failure,
                cancel,
                [&](diagnostics::Failure &publication_issue) {
            return source.lease->verify(publication_issue);
        })) {
            return false;
        }

        operation_output = bytes.size();
        return true;
    }
} // namespace qcodex::exporting

#include "image.hpp"
namespace qcodex::exporting::detail {
    void register_dds(std::vector<ExportFactory> &factories) {
        factories.push_back(source_factory<DdsExportOptions, ImageExport>(
            {"builtin.image.dds", localization::message("message.service.dds_image"), "qcodex.image", "dds"},
            [](const SourceData &data,
                const ExecuteRequest &request,
                const DdsExportOptions &options,
                ImageExport &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) {
            return prepare_image(data, request, options.image(), false, operation_output, operation_failure, stop);
        },
            [](ImageExport &prepared,
                const DdsExportOptions &options,
                Transaction &transaction,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) {
            return encode_image(prepared, options.image(), transaction, false, operation_failure, stop);
        }));
    }
} // namespace qcodex::exporting::detail
