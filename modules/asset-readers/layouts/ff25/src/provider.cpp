#include <qcodex/asset_readers/ff25/provider.hpp>
#include "formats/ff25.hpp"

namespace qcodex::asset_readers::ff25 {
    std::unique_ptr<source::IFormatAdapter> create_format_adapter(
        std::shared_ptr<const ModelLayouts> layouts, SourceLayouts sources) {
        return formats::format_adapter(std::move(layouts), std::move(sources));
    }
    std::unique_ptr<source::IFormatAdapter> create_container_format_adapter(
        std::shared_ptr<const ModelLayouts> layouts, SourceLayouts sources) {
        return formats::container_adapter(std::move(layouts), std::move(sources));
    }

} // namespace qcodex::asset_readers::ff25
