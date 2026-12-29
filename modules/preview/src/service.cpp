#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/localization/message.hpp>
#include "runtime.hpp"
#include <qcodex/preview/media_previewer.hpp>
#include <qcodex/preview/window_previewer.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <set>
#include <tuple>

namespace qcodex::preview::detail {
    Core::Core(const catalog::Service &c, jobs::Executor &j, std::vector<Binding> b, const names::IDictionary &d)
        : catalog_service(c), executor(j), bindings(std::move(b)), dictionary(d), source_reads(j, jobs::Lane::resource),
          source_tasks(j, jobs::Lane::io), image_reads(j, jobs::Lane::resource), image_tasks(j, jobs::Lane::io) {
        if (diagnostics::Failure initialization_failure; !initialize(initialization_failure)) {
            diagnostics::fatal(localization::render(initialization_failure.message));
        }
    }
    bool Core::initialize(diagnostics::Failure &operation_failure) {
        const auto register_factory = [this, &operation_failure](const auto &descriptors, auto prototype) {
            using Factory = decltype(prototype);
            for (const auto &descriptor : descriptors) {
                Factory factory;
                if (!Factory::open(descriptor.id, factory, operation_failure)) {
                    return false;
                }
                RegisteredFactory registered;
                registered.descriptor = descriptor;
                registered.settings = factory.settings_schema();
                registered.normalize =
                    [factory](const Configuration &input, Configuration &output, diagnostics::Failure &failure) {
                    return factory.validate_settings(input, output, failure);
                };
                registered.read = [id = descriptor.id](const catalog::Service &catalog,
                                      const source::SourceContext &installation,
                                      const Request &request,
                                      Snapshot &snapshot,
                                      diagnostics::Failure &failure,
                                      std::stop_token stop,
                                      const ReadProgressSink &progress) {
                    Factory configured;
                    if (!Factory::open(id, configured, failure, request.configuration)) {
                        return false;
                    }
                    return configured.read_source(catalog, installation, request, snapshot, failure, stop, progress);
                };
                factories.push_back(std::move(registered));
            }
            return true;
        };
        if (!register_factory(media_previewers(), MediaPreviewer{}) ||
            !register_factory(window_previewers(), WindowPreviewer{})) {
            return false;
        }
        std::set<std::tuple<std::string, std::string, std::string, std::string>> types, ids;
        std::set<std::tuple<std::string, std::string, std::string>> catalog_record_formats;
        for (const auto &binding : bindings) {
            const auto key = [&](const std::string &value) {
                return std::tuple{
                    binding.identity.provider_id, binding.identity.family_id, binding.identity.format_version, value};
            };
            if (binding.id.empty() || binding.name.empty() || binding.type_ids.empty() || binding.contracts.empty() ||
                binding.previewers.empty() || !ids.insert(key(binding.id)).second ||
                std::ranges::find(binding.previewers, binding.default_previewer) == binding.previewers.end()) {
                operation_failure = diagnostics::Failure{"invalid_preview_binding",
                    qcodex::localization::message(
                        "message.service.preview_binding_has_no_unique_identity_default_factory")};
                return false;
            }
            if (binding.accepts_catalog_records &&
                (binding.previewers != std::vector<std::string>{"builtin.preview.data"} ||
                    !catalog_record_formats
                        .emplace(
                            binding.identity.provider_id, binding.identity.family_id, binding.identity.format_version)
                        .second)) {
                operation_failure = {"invalid_preview_binding",
                    "A format may register only one catalog record binding for the raw asset preview"};
                return false;
            }
            std::set<std::string> preview_ids;
            std::set<std::pair<std::string, std::uint32_t>> contracts;
            for (const auto &c : binding.contracts) {
                if (c.id.empty() || !c.version || !contracts.emplace(c.id, c.version).second) {
                    operation_failure = diagnostics::Failure{"invalid_preview_binding",
                        qcodex::localization::message("message.service.invalid_or_duplicate_preview_contract")};
                    return false;
                }
            }
            for (const auto &type : binding.type_ids) {
                if (type.empty() || !types.insert(key(type)).second) {
                    operation_failure = diagnostics::Failure{"invalid_preview_binding",
                        qcodex::localization::message("message.service.native_type_has_multiple_preview_bindings")};
                    return false;
                }
            }
            for (const auto &id : binding.previewers) {
                const RegisteredFactory *info;
                if (!factory(id, info, operation_failure)) {
                    return false;
                }
                const auto &descriptor = info->descriptor;
                if (!preview_ids.insert(id).second ||
                    std::ranges::find(binding.contracts, descriptor.input_contract) == binding.contracts.end()) {
                    operation_failure = diagnostics::Failure{"invalid_preview_binding",
                        qcodex::localization::message(
                            "message.service.preview_binding_contract_does_not_match_factory")};
                    return false;
                }
            }
        }

        return true;
    }
    bool Core::factory(std::string_view id,
        const RegisteredFactory *&operation_output,
        diagnostics::Failure &operation_failure) const {
        const auto found = std::find_if(factories.begin(), factories.end(), [&](const auto &info) {
            return info.descriptor.id == id;
        });
        if (found == factories.end()) {
            operation_failure = diagnostics::Failure{"unknown_previewer",
                qcodex::localization::message("message.service.preview_factory_is_not_registered")};
            return false;
        }
        operation_output = &*found;
        return true;
    }
    bool Core::validate(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        catalog::CatalogEntry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (installation.members.empty() && installation.identity != ref.identity) {
            operation_failure = diagnostics::Failure{
                "source_changed", qcodex::localization::message("message.service.preview_game_identity_has_changed")};
            return false;
        }
        catalog::CatalogEntry entry;
        if (!catalog_service.asset(installation, ref.asset_id, entry, operation_failure, stop)) {
            return false;
        }
        if (entry.ref != ref) {
            operation_failure = diagnostics::Failure{
                "source_changed", qcodex::localization::message("message.service.preview_occurrence_has_changed")};
            return false;
        }
        operation_output = std::move(entry);
        return true;
    }
    bool Core::inspect(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        Support &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        catalog::CatalogEntry read_1;
        if (!validate(installation, ref, read_1, operation_failure, stop)) {
            return false;
        }
        Support result;
        const auto *domain = catalog_service.domain(installation, ref.type_id);
        if (domain && domain->capability.preview == asset::DomainClass::unsupported) {
            result.reason = *domain->reason;
            operation_output = std::move(result);
            return true;
        }

        auto found = std::ranges::find_if(bindings, [&](const Binding &binding) {
            return binding.identity == ref.identity && std::ranges::contains(binding.type_ids, ref.type_id);
        });
        if (found == bindings.end() && read_1.record_available) {
            found = std::ranges::find_if(bindings, [&](const Binding &binding) {
                return binding.identity == ref.identity && binding.accepts_catalog_records;
            });
        }
        if (found == bindings.end()) {
            result.reason =
                qcodex::localization::message("message.service.this_native_type_has_no_registered_preview_binding");
            operation_output = std::move(result);
            return true;
        }
        result.binding = *found;
        for (const auto &id : found->previewers) {
            const RegisteredFactory *info;
            if (!factory(id, info, operation_failure)) {
                return false;
            }
            result.previewers.push_back(*info);
        }
        operation_output = std::move(result);
        return true;
    }
    bool Core::normalize(const source::SourceContext &installation,
        Request request,
        Request &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if (closing.load()) {
            operation_failure = diagnostics::Failure{
                "preview_closed", qcodex::localization::message("message.service.preview_service_is_closing")};
            return false;
        }
        const auto *origin = std::get_if<AssetOrigin>(&request.origin);
        if (request.original_asset) {
            if (!origin) {
                operation_failure = {
                    "invalid_preview_origin", qcodex::localization::message("ui.DataPreview.no_original_asset")};
                return false;
            }
            catalog::CatalogEntry entry;
            if (!validate(installation, origin->asset, entry, operation_failure, stop)) {
                return false;
            }
            if (!entry.record_available) {
                operation_failure = {"unsupported_record", qcodex::localization::message("ui.DataPreview.unavailable")};
                return false;
            }
            request.previewer_id = "builtin.preview.data";
        } else if (origin) {
            Support support;
            if (!inspect(installation, origin->asset, support, operation_failure, stop)) {
                return false;
            }
            if (!support.binding) {
                operation_failure = diagnostics::Failure{"unsupported_previewer", support.reason};
                return false;
            }
            if (request.previewer_id.empty()) {
                request.previewer_id = support.binding->default_previewer;
            }
            if (std::ranges::find(support.binding->previewers, request.previewer_id) ==
                support.binding->previewers.end()) {
                operation_failure = diagnostics::Failure{"unsupported_previewer",
                    qcodex::localization::message("message.service.asset_does_not_declare_this_preview_factory")};
                return false;
            }
        } else if (!validate_origin(installation, request.origin, operation_failure, stop)) {
            return false;
        }
        const RegisteredFactory *info;
        if (!factory(request.previewer_id, info, operation_failure)) {
            return false;
        }
        if (!request.dependency_selections.empty() &&
            info->descriptor.input_contract.id != "qcodex.preview.input.model" &&
            info->descriptor.input_contract.id != "qcodex.preview.input.material" &&
            !(info->descriptor.input_contract.id == "qcodex.preview.input.scene" && origin &&
                origin->asset.identity.provider_id == "native" && origin->asset.identity.family_id == "frostbite")) {
            operation_failure = {"invalid_preview", "This preview does not accept explicit dependencies"};
            return false;
        }
        Configuration configuration;
        if (!info->normalize(request.configuration, configuration, operation_failure)) {
            return false;
        }
        request.configuration = std::move(configuration);
        if (!request.window_bytes || request.window_bytes > 1024 * 1024 || request.max_edge > 16384) {
            operation_failure = diagnostics::Failure{"invalid_preview",
                qcodex::localization::message("message.service.invalid_preview_window_or_image_extent")};
            return false;
        }
        operation_output = request;
        return true;
    }
} // namespace qcodex::preview::detail
namespace qcodex::preview {
    Service::Service(const catalog::Service &c, jobs::Executor &j, std::vector<Binding> b, const names::IDictionary &d)
        : core(std::make_shared<detail::Core>(c, j, std::move(b), d)) {}
    Service::~Service() {
        core->closing.store(true);
        core->image_tasks.shutdown();
        core->image_reads.shutdown();
        std::vector<std::shared_ptr<detail::SessionState>> sessions;
        {
            std::lock_guard lock(core->mutex);
            for (const auto &weak : core->sessions) {
                if (auto state = weak.lock()) {
                    sessions.push_back(std::move(state));
                }
            }
        }
        for (const auto &s : sessions) {
            s->stop_as(Status::closed);
        }
        core->source_tasks.shutdown();
        core->source_reads.shutdown();
    }
    std::vector<PreviewerInfo> Service::previewers() const {
        return {core->factories.begin(), core->factories.end()};
    }
    std::vector<Binding> Service::bindings(const source::FormatIdentity &identity) const {
        std::vector<Binding> result;
        for (const auto &binding : core->bindings) {
            if (binding.identity == identity) {
                result.push_back(binding);
            }
        }
        return result;
    }
    std::vector<std::string> Service::particle_types(const source::SourceContext &context) const {
        std::set<std::string> types;
        for (const auto &format : context.formats()) {
            for (const auto &binding : core->bindings) {
                if (binding.identity == format && binding.name == "particle") {
                    types.insert(binding.type_ids.begin(), binding.type_ids.end());
                }
            }
        }
        return {types.begin(), types.end()};
    }
    std::vector<std::string> Service::native_types(
        const source::FormatIdentity &identity, const PreviewContract &contract) const {
        std::set<std::string> types;
        for (const auto &binding : core->bindings) {
            if (binding.identity == identity &&
                std::ranges::find(binding.contracts, contract) != binding.contracts.end()) {
                types.insert(binding.type_ids.begin(), binding.type_ids.end());
            }
        }
        return {types.begin(), types.end()};
    }
    bool Service::inspect(const source::SourceContext &i,
        const asset::AssetRef &r,
        Support &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        return core->inspect(i, r, operation_output, operation_failure, stop);
    }
    bool Service::open(const source::SourceContext &installation,
        Request request,
        Session &operation_output,
        diagnostics::Failure &operation_failure) const {
        Request normalized;
        if (!core->normalize(installation, std::move(request), normalized, operation_failure)) {
            return false;
        }
        return start_session(installation, std::move(normalized), {}, operation_output, operation_failure);
    }
    bool Service::start_assembly(const source::SourceContext &installation, Request request, AssemblyReader reader,
        Session &output, diagnostics::Failure &failure) const {
        if (!reader || !std::holds_alternative<CompositionOrigin>(request.origin)) {
            failure = {"invalid_preview", "Missing assembly selection or reader"};
            return false;
        }
        return start_session(installation, std::move(request), std::move(reader), output, failure);
    }
    bool Service::start_session(const source::SourceContext &installation, Request normalized, AssemblyReader reader,
        Session &operation_output, diagnostics::Failure &operation_failure) const {
        auto state = std::make_shared<detail::SessionState>(core, installation, std::move(normalized));
        state->assembly = std::move(reader);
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
        if (!state->start(state->request.configuration, operation_failure)) {
            return false;
        }

        operation_output = Session(std::move(state));
        return true;
    }
} // namespace qcodex::preview
