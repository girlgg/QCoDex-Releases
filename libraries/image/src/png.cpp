#include <qcodex/image/png.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include "opencv.hpp"
#include <opencv2/imgproc.hpp>
#include <opencv2/imgcodecs.hpp>
#include <cstring>
#include <climits>

namespace qcodex::image {
    bool encode_png(std::uint32_t width,
        std::uint32_t height,
        std::span<const std::uint8_t> pixels,
        std::vector<std::byte> &output,
        diagnostics::Failure &failure,
        bool grayscale,
        std::stop_token cancel) {
        const auto components = grayscale ? 1u : 4u;
        if (!width || !height || width > INT_MAX || height > INT_MAX ||
            std::uint64_t(width) * height > SIZE_MAX / components ||
            pixels.size() != std::size_t(width) * height * components) {
            failure = {"invalid_image", "Invalid RGBA dimensions or PNG options"};
            return false;
        }
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        try {
            // Mat 仅借用调用期间有效的紧密输入；cvtColor 与 imencode 不修改它。
            const cv::Mat input(static_cast<int>(height),
                static_cast<int>(width),
                grayscale ? CV_8UC1 : CV_8UC4,
                const_cast<std::uint8_t *>(pixels.data()));
            cv::Mat encoded_input;
            if (grayscale) {
                encoded_input = input;
            } else {
                cv::cvtColor(input, encoded_input, cv::COLOR_RGBA2BGRA);
            }
            std::vector<std::uint8_t> encoded;
            if (!cv::imencode(".png", encoded_input, encoded)) {
                failure = {"image_encode_failed", "OpenCV PNG encoding failed"};
                return false;
            }
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::vector<std::byte> bytes(encoded.size());
            std::memcpy(bytes.data(), encoded.data(), encoded.size());
            output = std::move(bytes);
            return true;
        } catch (const cv::Exception &error) {
            return detail::opencv_failure(error, failure);
        }
    }
}
