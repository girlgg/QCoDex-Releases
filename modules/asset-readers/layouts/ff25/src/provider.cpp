#include <qcodex/asset_readers/ff25/provider.hpp>
#include "formats/ff25.hpp"

namespace qcodex::asset_readers::ff25 {
    std::unique_ptr<source::IFormatAdapter> create_format_adapter() {
        return formats::format_adapter();
    }
    std::unique_ptr<source::IFormatAdapter> create_container_format_adapter() {
        return formats::container_adapter();
    }

} // namespace qcodex::asset_readers::ff25
