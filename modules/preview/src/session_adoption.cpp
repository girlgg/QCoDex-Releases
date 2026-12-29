#include <qcodex/localization/message.hpp>
#include "runtime.hpp"
#include <qcodex/preview/media_previewer.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <set>

namespace qcodex::preview {
    CompositionOrigin composition_origin(std::string registration, const composition::ModelDocument &document) {
        CompositionOrigin origin{document.identity, std::move(registration), {}, document.selection};
        const auto add = [&](const asset::AssetRef &ref) {
            if (std::ranges::find(origin.inputs, ref) == origin.inputs.end()) {
                origin.inputs.push_back(ref);
            }
        };
        for (const auto &part : document.parts) {
            const auto input = part.receipt();
            add(part.asset_ref());
            for (const auto &ref : input->dependencies) {
                add(ref);
            }
        }
        return origin;
    }
    bool verify_source(const Source &value, diagnostics::Failure &operation_failure) {
        return std::visit([&operation_failure](const auto &source) -> bool {
            if (!source) {
                operation_failure = diagnostics::Failure{
                    "invalid_preview", localization::message("message.session-adoption.preview_has_no_source_value")};
                return false;
            }
            if constexpr (requires { source->lease; }) {
                if (!source->lease) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        localization::message("message.session-adoption.preview_source_has_no_lease")};
                    return false;
                }
                return source->lease->verify(operation_failure);

            } else {
                return source->verify(operation_failure);
            }
        }, value);
    }
    bool Service::adopt(const source::SourceContext &installation,
        Request request,
        Source source,
        Session &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if (std::holds_alternative<AssetOrigin>(request.origin)) {
            operation_failure = diagnostics::Failure{"invalid_preview",
                qcodex::localization::message(
                    "message.session-adoption.catalog_assets_must_be_read_again_through_preview_sources")};
            return false;
        }
        Request normalized;
        if (!core->normalize(installation, std::move(request), normalized, operation_failure, stop)) {
            return false;
        }
        auto state = std::make_shared<detail::SessionState>(core, installation, std::move(normalized));
        state->generation = 1;
        std::shared_ptr<const Snapshot> snapshot;
        if (!core->adopt(
                installation, state->request, std::move(source), state->id, 1, snapshot, operation_failure, stop)) {
            return false;
        }
        state->event({Event::Kind::running, 1, Status::loading});
        {
            std::lock_guard lock(core->mutex);
            if (core->closing.load()) {
                operation_failure = diagnostics::Failure{
                    "preview_closed", qcodex::localization::message("message.service.preview_service_is_closing")};
                return false;
            }
            std::erase_if(core->sessions, [](const auto &s) {
                return s.expired();
            });
            core->sessions.push_back(state);
        }
        state->finish(1, std::move(snapshot), {});
        operation_output = Session(std::move(state));
        return true;
    }
} // namespace qcodex::preview
namespace qcodex::preview::detail {
    bool Core::validate_origin(const source::SourceContext &installation,
        const Origin &value,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        return std::visit([&](const auto &origin) -> bool {
            using T = std::decay_t<decltype(origin)>;
            if constexpr (std::is_same_v<T, AssetOrigin>) {
                catalog::CatalogEntry read_1;
                if (!validate(installation, origin.asset, read_1, operation_failure, stop)) {
                    return false;
                }
                (void)std::move(read_1);
            } else {
                if (origin.identity != installation.identity || origin.registration.empty()) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message(
                            "message.session-adoption.derived_preview_registration_or_game_identity_mismatch")};
                    return false;
                }
                if constexpr (std::is_same_v<T, CompositionOrigin>) {
                    if (!composition::validate_source(origin.selection, operation_failure)) {
                        return false;
                    }

                    if (origin.inputs.empty()) {
                        operation_failure = diagnostics::Failure{"invalid_preview",
                            qcodex::localization::message(
                                "message.session-adoption.composition_preview_lacks_input_observations")};
                        return false;
                    }
                    for (const auto &ref : origin.inputs) {
                        catalog::CatalogEntry read_2;
                        if (!validate(installation, ref, read_2, operation_failure, stop)) {
                            return false;
                        }
                        (void)std::move(read_2);
                    }
                    if (!std::visit([&](const auto &selection) -> bool {
                        if constexpr (requires { selection.root; }) {
                            if (selection.root) {
                                catalog::CatalogEntry read_1;
                                if (!validate(installation, *selection.root, read_1, operation_failure, stop)) {
                                    return false;
                                }
                                (void)std::move(read_1);
                            }
                        } else if constexpr (requires { selection.base.root; }) {
                            if (selection.base.root) {
                                catalog::CatalogEntry read_2;
                                if (!validate(installation, *selection.base.root, read_2, operation_failure, stop)) {
                                    return false;
                                }
                                (void)std::move(read_2);
                            }
                        }
                        return true;
                    }, origin.selection)) {
                        return false;
                    }

                } else {
                    if (origin.project_id.empty() || !origin.revision) {
                        operation_failure = diagnostics::Failure{"invalid_preview",
                            qcodex::localization::message(
                                "message.session-adoption.editor_snapshot_identity_is_incomplete")};
                        return false;
                    }
                    if (!origin.snapshot.validate(operation_failure)) {
                        return false;
                    }

                    if (origin.snapshot.identity != origin.identity ||
                        origin.snapshot.resource_id != origin.registration) {
                        operation_failure = diagnostics::Failure{"invalid_preview",
                            qcodex::localization::message(
                                "message.session-adoption.editor_snapshot_does_not_match_registration_identity")};
                        return false;
                    }
                }
            }
            return true;
        }, value);
    }
    bool Core::adopt(const source::SourceContext &installation,
        const Request &request,
        Source input,
        std::uint64_t id, std::uint64_t generation,
        std::shared_ptr<const Snapshot> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if (request.previewer_id != "builtin.preview.model") {
            operation_failure = diagnostics::Failure{"unsupported_previewer",
                qcodex::localization::message(
                    "message.session-adoption.derived_assemblies_provide_model_factory_inputs_only")};
            return false;
        }
        if (!validate_origin(installation, request.origin, operation_failure, stop)) {
            return false;
        }

        if (!verify_source(input, operation_failure)) {
            return false;
        }

        auto result = std::make_shared<Snapshot>();
        result->session_id = id;
        result->read_generation = generation;
        result->request = request;
        const RegisteredFactory *info;
        if (!factory(request.previewer_id, info, operation_failure)) {
            return false;
        }
        const auto &descriptor = info->descriptor;
        result->view_contract = descriptor.view_contract;
        result->view_id = descriptor.view_id;
        std::set<const composition::ModelDocument *> documents;
        std::set<const asset::SourceReceipt *> models;
        const auto document = [&](const composition::ModelDocument &value) -> bool {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (!value.verify(operation_failure)) {
                return false;
            }

            if (value.identity != installation.identity || value.parts.empty()) {
                operation_failure = diagnostics::Failure{"invalid_preview",
                    qcodex::localization::message(
                        "message.session-adoption.derived_model_identity_mismatch_or_empty_parts")};
                return false;
            }
            if (!documents.insert(&value).second) {
                return true;
            }
            for (const auto &part : value.parts) {
                if (!part.validate(operation_failure)) {
                    return false;
                }

                if (!part.reference.validate(operation_failure)) {
                    return false;
                }

                if (!models.insert(part.receipt().get()).second) {
                    continue;
                }
                if (part.receipt()->identity != installation.identity) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message(
                            "message.session-adoption.derived_model_parts_have_different_game_identities")};
                    return false;
                }
                catalog::CatalogEntry read_1;
                if (!validate(installation, part.asset_ref(), read_1, operation_failure, stop)) {
                    return false;
                }
                (void)std::move(read_1);
                for (const auto &ref : part.receipt()->dependencies) {
                    catalog::CatalogEntry read_2;
                    if (!validate(installation, ref, read_2, operation_failure, stop)) {
                        return false;
                    }
                    (void)std::move(read_2);
                }
            }
            return true;
        };
        qcodex::preview::MediaPreviewer previewer;
        if (!MediaPreviewer::open(request.previewer_id, previewer, operation_failure, request.configuration)) {
            return false;
        }
        if (const auto *origin = std::get_if<CompositionOrigin>(&request.origin)) {
            const auto *source = std::get_if<std::shared_ptr<const composition::ModelDocument>>(&input);
            if (!source || !*source) {
                operation_failure = diagnostics::Failure{"invalid_preview",
                    qcodex::localization::message(
                        "message.session-adoption.composition_source_lacks_a_model_document")};
                return false;
            }
            const auto expected = composition_origin(origin->registration, **source);
            if (expected.identity != origin->identity || expected.selection != origin->selection ||
                expected.inputs != origin->inputs) {
                operation_failure = diagnostics::Failure{"source_changed",
                    qcodex::localization::message(
                        "message.session-adoption.composition_selection_or_input_observations_changed")};
                return false;
            }
            if (!document(**source)) {
                return false;
            }

            result->display_name = (**source).name;
            std::remove_cvref_t<decltype(*source)> read_1;
            if (!previewer.prepare(*source, read_1, operation_failure)) {
                return false;
            }
            input = std::move(read_1);
        } else if (const auto *origin = std::get_if<EditorOrigin>(&request.origin)) {
            const auto *source = std::get_if<std::shared_ptr<const sequence::Scene>>(&input);
            if (!source || !*source || (**source).sources.size() != origin->snapshot.objects.size()) {
                operation_failure = diagnostics::Failure{"invalid_preview",
                    qcodex::localization::message(
                        "message.session-adoption.editor_scene_and_project_snapshot_counts_differ")};
                return false;
            }
            for (std::size_t n = 0; n < (**source).sources.size(); ++n) {
                const auto &item = (**source).sources[n];
                const auto &object = origin->snapshot.objects[n];
                if (item.id != object.id || item.model->selection != object.source) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message(
                            "message.session-adoption.editor_object_does_not_match_the_assembly_source")};
                    return false;
                }
                if (!document(*item.model)) {
                    return false;
                }
            }
            result->display_name = origin->project_id;
            std::remove_cvref_t<decltype(*source)> read_2;
            if (!previewer.prepare(*source, read_2, operation_failure)) {
                return false;
            }
            input = std::move(read_2);
        } else {
            operation_failure = diagnostics::Failure{"invalid_preview",
                qcodex::localization::message("message.session-adoption.catalog_assets_cannot_adopt_derived_inputs")};
            return false;
        }
        result->source = std::move(input);
        if (!validate_origin(installation, request.origin, operation_failure, stop)) {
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
