#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <opencv2/core.hpp>

namespace qcodex::image::detail {
    /// @brief 仅映射 OpenCV 的资源和编码失败；已校验调用中的断言、类型等契约错误继续抛出。
    inline bool opencv_failure(const cv::Exception &error, diagnostics::Failure &failure) {
        if (error.code == cv::Error::StsNoMem) {
            failure = {"resource_limit", error.what()};
            return false;
        }
        if (error.code == cv::Error::StsError || error.code == cv::Error::StsUnsupportedFormat) {
            failure = {"image_processing_failed", error.what()};
            return false;
        }
        throw;
    }
}
