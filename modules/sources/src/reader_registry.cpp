#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/sources/reader_registry.hpp>

#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace qcodex::sources {
    ReaderRegistry::ReaderRegistry(std::vector<source::ProviderDescriptor> providers) {
        std::unordered_set<std::string> ids;
        for (const auto &provider : providers) {
            auto descriptor = provider;
            if (descriptor.id.empty() || descriptor.display_name.empty()) {
                diagnostics::fatal(localization::render(qcodex::localization::message(
                    "message.reader-registry.provider_identity_and_display_name_are_required")));
            }
            if (!ids.insert(descriptor.id).second) {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.reader-registry.duplicate_provider", {descriptor.id})));
            }
            if (descriptor.status == source::ProviderStatus::pending) {
                if (!descriptor.formats.empty() || descriptor.status_detail.empty()) {
                    diagnostics::fatal(localization::render(qcodex::localization::message(
                        "message.reader-registry.pending_providers_require_a_reason_and_no_supported_formats")));
                }
            } else if (descriptor.formats.empty()) {
                diagnostics::fatal(localization::render(qcodex::localization::message(
                    "message.reader-registry.ready_providers_require_supported_formats")));
            }
            std::unordered_set<std::string> formats;
            for (const auto &format : descriptor.formats) {
                const auto &identity = format.identity;
                if (identity.provider_id != descriptor.id || identity.family_id.empty() ||
                    identity.format_version.empty()) {
                    diagnostics::fatal(localization::render(qcodex::localization::message(
                        "message.reader-registry.format_identity_does_not_match_its_provider")));
                }
                if (!formats.insert(identity.family_id + '\0' + identity.format_version).second) {
                    diagnostics::fatal(localization::render(qcodex::localization::message(
                        "message.reader-registry.duplicate_format_in_provider", {descriptor.id})));
                }
            }
            provider_descriptors.push_back(std::move(descriptor));
        }
    }

    std::span<const source::ProviderDescriptor> ReaderRegistry::descriptors() const noexcept {
        return provider_descriptors;
    }
} // namespace qcodex::sources
