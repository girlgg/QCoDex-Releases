#pragma once
#include "image_layout.hpp"
#include <qcodex/diagnostics/failure.hpp>
#include "streams.hpp"
#include "fastfile/package.hpp"
#include <qcodex/asset/image.hpp>

namespace qcodex::asset_readers::ff25::native {
    /// @brief 返回 FF25 原纹理格式对应的 DXGI 格式。零表示当前未建立映射。
    [[nodiscard]] std::uint32_t image_dxgi_format(std::uint8_t native_format);

    struct ImageInput {
        fastfile::Bytes header, streams, resident;
        /// @brief 新快照冻结来源布局，旧快照沿用原先的固定坐标。
        std::optional<ImageCoordinates> source_layout;

        const ImageCoordinates &layout() const;
        /// @brief 材质快照仅保存已清理原生引用槽的头与独立字节载荷。
        bool source_slots_are_clear() const;
    };
    bool image_input(const fastfile::PackageGraph &,
        fastfile::zone::View,
        ImageInput &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool describe_image(
        const ImageInput &, asset::ImageData &operation_output, diagnostics::Failure &operation_failure);
    bool read_image(const ImageInput &,
        const asset::ImageReadOptions &,
        const StreamReader &extract,
        asset::ImageData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::asset_readers::ff25::native
