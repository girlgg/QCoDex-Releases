#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "zone.hpp"
#include <qcodex/source/context.hpp>
namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    struct VerifiedDefaults {
        std::shared_ptr<const RegistryDefaults> metadata;
    };
    class DefaultsLoader {
    public:
        bool load(const source::SourceContext &,
            VerifiedDefaults &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
    };
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
