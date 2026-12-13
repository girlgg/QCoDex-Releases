#pragma once
#include "image_layout.hpp"
#include <qcodex/diagnostics/failure.hpp>
#include "serialization/content.hpp"
#include "streams.hpp"
#include <qcodex/asset/image.hpp>
#include <functional>
namespace qcodex::asset_readers::ff24::native {
    struct ImageInput {
        Bytes header, streams, resident;
        /// @brief 新快照冻结实际字段位置，缺省使用旧材料快照的已知布局。
        std::optional<ImageCoordinates> source_layout;

        const ImageCoordinates &layout() const;
    };
    bool image_input(const serialization::Memory &,
        std::size_t header,
        ImageInput &operation_output,
        diagnostics::Failure &operation_failure);
    bool describe_image(
        const ImageInput &, asset::ImageData &operation_output, diagnostics::Failure &operation_failure);
    bool read_image(const ImageInput &,
        const asset::ImageReadOptions &,
        const StreamReader &,
        asset::ImageData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    /** @brief 从分区原 32 字节声明读取驻留或流式八面体图，核对完整 BC6H mip。 */
    bool read_partition_reflection_probe(const serialization::Memory &,
        std::size_t row,
        std::string resident_key,
        const StreamReader &,
        asset::ImageData &output,
        diagnostics::Failure &failure,
        std::stop_token stop);
} // namespace qcodex::asset_readers::ff24::native
