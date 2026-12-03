#include "defaults.hpp"
#include "tables.hpp"
#include "../../../formats/ff25.hpp"
namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    bool DefaultsLoader::load(const source::SourceContext &context,
        VerifiedDefaults &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if (!formats::validate_source_context(context, operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        // Only image14 cloning is consumed by the existing reader. These are
        // native format facts from the frozen reader, not runtime executable input.
        static const auto defaults = [] {
            auto out = std::make_shared<RegistryDefaults>();
            out->identities.resize(std::size(native_types), 0);
            out->header_bytes.resize(std::size(native_types), 0);
            out->identities[14] = 0x3c29eeff15212c37ull;
            out->header_bytes[14] = 64;
            return std::shared_ptr<const RegistryDefaults>(std::move(out));
        }();
        operation_output = VerifiedDefaults{defaults};
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
