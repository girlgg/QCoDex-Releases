#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include "runtime.hpp"
#include <qcodex/preview/media_previewer.hpp>
#include <qcodex/preview/window_previewer.hpp>
#include <qcodex/diagnostics/cancellation.hpp>

namespace qcodex::preview::detail {
    bool Core::prepare(const source::SourceContext &installation,
        const Request &request,
        std::uint64_t id,
        std::uint64_t generation,
        std::shared_ptr<const Snapshot> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const ReadProgressSink &progress) const {
        QCODEX_MEASURE_SCOPE(Preview::PrepareSource);
        const auto *origin = std::get_if<AssetOrigin>(&request.origin);
        if (!origin) {
            operation_failure = diagnostics::Failure{"unsupported_origin",
                qcodex::localization::message(
                    "message.session-source.this_native_read_entry_accepts_catalog_assets_only_derived_sources_must_be_reassembled")};
            return false;
        }
        catalog::CatalogEntry entry;
        if (!validate(installation, origin->asset, entry, operation_failure, stop)) {
            return false;
        }
        auto result = std::make_shared<Snapshot>();
        result->session_id = id;
        result->read_generation = generation;
        result->request = request;
        result->display_name = entry.name;
        const RegisteredFactory *info;
        if (!factory(request.previewer_id, info, operation_failure)) {
            return false;
        }
        const auto &descriptor = info->descriptor;
        result->view_contract = descriptor.view_contract;
        result->view_id = descriptor.view_id;
        const auto &ref = origin->asset;
        if (!info->read(catalog_service, installation, request, *result, operation_failure, stop, progress)) {
            return false;
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!std::visit([&](auto &source) -> bool {
            if constexpr (requires { source->asset; }) {
                if (!source || !source->lease || source->asset != ref) {
                    operation_failure = diagnostics::Failure{"invalid_preview",
                        qcodex::localization::message(
                            "message.session-source.preview_source_identity_or_lease_does_not_match_request")};
                    return false;
                }
                return catalog_service.verify_source_receipt(installation, *source, operation_failure, stop);
            } else {
                operation_failure = diagnostics::Failure{"invalid_preview",
                    qcodex::localization::message("message.session-source.native_preview_produced_a_derived_source")};
                return false;
            }
        }, result->source)) {
            return false;
        }

        catalog::CatalogEntry current_entry;
        if (!validate(installation, ref, current_entry, operation_failure, stop)) {
            return false;
        }
        if (!verify_source(result->source, operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::preview::detail
