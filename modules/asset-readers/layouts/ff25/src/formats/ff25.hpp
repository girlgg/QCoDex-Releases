#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/source/context.hpp>
namespace qcodex::asset_readers::ff25::formats {
    source::FormatDescriptor format_descriptor();
    source::FormatDescriptor container_descriptor();
    std::unique_ptr<source::IFormatAdapter> format_adapter();
    std::unique_ptr<source::IFormatAdapter> container_adapter();
    bool validate_source_context(const source::SourceContext &, diagnostics::Failure &operation_failure);
} // namespace qcodex::asset_readers::ff25::formats
