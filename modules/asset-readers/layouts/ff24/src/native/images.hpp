#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "serialization/content.hpp"
#include "streams.hpp"
#include <qcodex/asset/image.hpp>
#include <functional>
namespace qcodex::asset_readers::ff24::native {
    struct ImageInput {
        Bytes header, streams, resident;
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
} // namespace qcodex::asset_readers::ff24::native
