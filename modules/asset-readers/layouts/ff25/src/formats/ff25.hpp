#pragma once
#include <qcodex/asset_readers/ff25/provider.hpp>
namespace qcodex::asset_readers::ff25::formats {
    source::FormatDescriptor format_descriptor();
    source::FormatDescriptor container_descriptor();
    std::unique_ptr<source::IFormatAdapter> format_adapter(
        std::shared_ptr<const ModelLayouts> = {}, SourceLayouts = {});
    std::unique_ptr<source::IFormatAdapter> container_adapter(
        std::shared_ptr<const ModelLayouts> = {}, SourceLayouts = {});
    bool validate_source_context(const source::SourceContext &, diagnostics::Failure &operation_failure);
} // namespace qcodex::asset_readers::ff25::formats
