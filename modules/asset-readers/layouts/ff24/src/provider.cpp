#include <qcodex/asset_readers/ff24/provider.hpp>
#include "formats/ff24.hpp"

namespace qcodex::asset_readers::ff24 {
    std::unique_ptr<source::IFormatAdapter> create_format_adapter() {
        return formats::format_adapter();
    }

} // namespace qcodex::asset_readers::ff24
