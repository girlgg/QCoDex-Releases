#include <qcodex/localization/message.hpp>
#include <qcodex/image/pixels.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <cmath>
#include "opencv.hpp"
#include <opencv2/imgproc.hpp>
#include <climits>

namespace qcodex::image {
    std::uint32_t mip_for_edge(
        std::uint32_t width, std::uint32_t height, std::uint32_t mip_count, std::optional<std::uint32_t> edge) {
        if (!edge || !mip_count) {
            return 0;
        }
        for (std::uint32_t level = 0; level < mip_count && level < 32; ++level) {
            if ((std::max)(1u, (std::max)(width, height) >> level) <= *edge) {
                return level;
            }
        }
        return (std::min)(mip_count, 32u) - 1;
    }
    bool resize_rgba8(std::vector<std::uint8_t> &rgba,
        std::uint32_t &pixel_width,
        std::uint32_t &pixel_height,
        std::uint32_t edge,
        ResizeFilter filter,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const auto width = pixel_width;
        const auto height = pixel_height;
        if (!width || !height || width > INT_MAX || height > INT_MAX || std::uint64_t(width) * height > SIZE_MAX / 4 ||
            std::size_t(width) * height * 4 != rgba.size()) {
            operation_failure = diagnostics::Failure{"invalid_image",
                qcodex::localization::message("message.preview.preview_rgba_dimensions_differ_from_bytes")};
            return false;
        }
        if (!edge || (std::max)(width, height) <= edge) {
            return true;
        }
        const auto ratio = double(edge) / double((std::max)(width, height));
        const auto w = static_cast<std::uint32_t>((std::max)(1., std::round(width * ratio)));
        const auto h = static_cast<std::uint32_t>((std::max)(1., std::round(height * ratio)));
        std::vector<std::uint8_t> pixels(std::size_t(w) * h * 4);
        try {
            const cv::Mat input(static_cast<int>(height), static_cast<int>(width), CV_8UC4, rgba.data());
            cv::Mat output(static_cast<int>(h), static_cast<int>(w), CV_8UC4, pixels.data());
            // nearest 保留 floor(dst * src / dstSize)；缩小使用面积抗混叠，而非无低通的线性插值。
            cv::resize(input,
                output,
                output.size(),
                0,
                0,
                filter == ResizeFilter::nearest ? cv::INTER_NEAREST : cv::INTER_AREA);
        } catch (const cv::Exception &error) {
            return detail::opencv_failure(error, operation_failure);
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        rgba = std::move(pixels);
        pixel_width = w;
        pixel_height = h;

        return true;
    }
} // namespace qcodex::image
