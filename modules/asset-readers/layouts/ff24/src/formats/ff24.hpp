#pragma once
#include <qcodex/asset_readers/ff24/provider.hpp>
namespace qcodex::asset_readers::ff24::formats {
    source::FormatDescriptor format_descriptor();
    std::unique_ptr<source::IFormatAdapter> format_adapter(std::shared_ptr<const RootLayouts> = {}, SourceLayouts = {});
    bool validate_source_context(const source::SourceContext &, diagnostics::Failure &operation_failure);
} // namespace qcodex::asset_readers::ff24::formats
