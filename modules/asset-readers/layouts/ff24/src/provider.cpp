#include <qcodex/asset_readers/ff24/provider.hpp>
#include "formats/ff24.hpp"

namespace qcodex::asset_readers::ff24 {
    std::unique_ptr<source::IFormatAdapter> create_format_adapter(
        std::shared_ptr<const RootLayouts> layouts, SourceLayouts sources) {
        return formats::format_adapter(std::move(layouts), std::move(sources));
    }

} // namespace qcodex::asset_readers::ff24
