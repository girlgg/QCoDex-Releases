#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "zone/zone.hpp"
#include "localized_strings.hpp"
#include <qcodex/asset/source.hpp>

namespace qcodex::asset_readers::ff25::native::fastfile {
    bool localization_record(const zone::Session &,
        const ModelLayouts &,
        std::size_t ordinal,
        asset::LocalizedEntry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {},
        strings::Codec = strings::Codec::r13_legacy);
}
