#include <stdexcept>
#include <qcodex/localization/message.hpp>
#include <qcodex/cli/capabilities.hpp>
#include "commands/sources/capabilities_parser.hpp"
#include <qcodex/io/path.hpp>
#include "output.hpp"
#include <algorithm>
#include <map>
#include <ostream>
#include <set>

namespace qcodex::cli {
    namespace capability_output {
        struct Identity {
            std::string build, game, provider;
        };
        struct Capability {
            std::string export_data, preview, references;
        };
        struct Domain {
            Capability capability;
            std::string contract, id;
            std::optional<std::string> reason;
            std::vector<std::string> type_ids;
        };
        struct Source {
            std::string adapter_revision, discovery_scope;
            std::vector<std::string> material_type_ids;
            std::string name_reader_revision, reader_revision;
        };
        struct Preview {
            std::vector<preview::PreviewContract> contracts;
            std::string default_previewer, id, name;
            std::vector<std::string> previewers, type_ids;
            std::optional<bool> accepts_catalog_records;
        };
        struct Export {
            std::string default_exporter;
            std::vector<std::string> exporters;
            std::string id, name;
            std::vector<std::string> type_ids;
        };
        struct Operations {
            bool details = true, export_data = false, preview = false;
        };
        struct Asset {
            std::string display_name, domain, native_id;
            std::optional<std::string> native_name;
            Operations registered_operations;
            std::string type_id;
        };
        /// @brief 按实际登记装配的能力呈现，不改变提供方的领域与绑定声明。
        struct Format {
            std::vector<Asset> assets;
            std::vector<std::string> declared_features;
            std::vector<Domain> domains;
            std::vector<Export> exports;
            Identity identity;
            std::vector<Preview> previews;
            std::optional<Source> source;
        };
        struct Provider {
            std::string detail, display_name;
            std::vector<Identity> formats;
            std::string id, state;
        };
        struct Report {
            std::vector<Format> formats;
            std::vector<Provider> providers;
            std::string schema = "qcodex.capabilities/2", status = "ok";
        };
        struct DomainsReport {
            std::vector<Domain> domains;
            Identity identity;
            std::string schema = "qcodex.domains/1";
            std::optional<Source> source;
            std::string status = "ok";
        };
    }
} // namespace qcodex::cli

template<> struct glz::meta<qcodex::cli::capability_output::Capability> {
    using T = qcodex::cli::capability_output::Capability;
    static constexpr auto value =
        glz::object("export", &T::export_data, "preview", &T::preview, "references", &T::references);
};
template<> struct glz::meta<qcodex::cli::capability_output::Operations> {
    using T = qcodex::cli::capability_output::Operations;
    static constexpr auto value =
        glz::object("details", &T::details, "export", &T::export_data, "preview", &T::preview);
};

namespace qcodex::cli {
    namespace {
        using namespace capability_output;
        Identity identity(const source::FormatIdentity &value) {
            return {value.format_version, value.family_id, value.provider_id};
        }
        const char *domain_class(asset::DomainClass value) {
            switch (value) {
            case asset::DomainClass::wired:
                return "wired";
            case asset::DomainClass::raw_only:
                return "raw_only";
            case asset::DomainClass::unsupported:
                return "unsupported";
            }
            throw std::logic_error("Unknown domain class");
        }
        std::vector<Domain> domains(const std::vector<asset::DomainDeclaration> &declarations) {
            std::vector<Domain> result;
            for (const auto &domain : declarations) {
                result.push_back({{domain_class(domain.capability.export_data),
                                      domain_class(domain.capability.preview),
                                      domain_class(domain.capability.references)},
                    domain.contract,
                    domain.id,
                    domain.reason ? std::optional(localization::render(*domain.reason, "en")) : std::nullopt,
                    domain.type_ids});
            }
            return result;
        }
        std::optional<Source> source(const std::optional<asset::SourceAdapterDescription> &value) {
            if (!value) {
                return {};
            }
            return Source{value->adapter_revision,
                value->discovery_scope,
                value->material_type_ids,
                value->name_reader_revision,
                value->reader_revision};
        }
        Format build(const CapabilityFormat &value) {
            Format result;
            std::set<std::string> preview_types, export_types;
            std::map<std::string, std::string> domain_by_type;
            for (const auto &domain : value.domains) {
                for (const auto &type : domain.type_ids) {
                    domain_by_type.emplace(type, domain.id);
                }
            }
            for (const auto &binding : value.previews) {
                result.previews.push_back({binding.contracts,
                    binding.default_previewer,
                    binding.id,
                    localization::render(binding.name, "en"),
                    binding.previewers,
                    binding.type_ids,
                    binding.accepts_catalog_records ? std::optional(true) : std::nullopt});
                preview_types.insert(binding.type_ids.begin(), binding.type_ids.end());
            }
            for (const auto &binding : value.exports) {
                result.exports.push_back({binding.default_exporter,
                    binding.exporters,
                    binding.id,
                    localization::render(binding.name, "en"),
                    binding.type_ids});
                export_types.insert(binding.type_ids.begin(), binding.type_ids.end());
            }
            for (const auto &type : value.types) {
                result.assets.push_back({type.display_name,
                    domain_by_type.at(type.type_id),
                    type.native_id,
                    type.native_name,
                    {true, export_types.contains(type.type_id), preview_types.contains(type.type_id)},
                    type.type_id});
            }
            result.declared_features = value.format.capabilities;
            result.domains = domains(value.domains);
            result.identity = identity(value.format.identity);
            result.source = source(value.source);
            return result;
        }
    } // namespace
    CommandLine parse_capabilities(std::span<const std::string_view> arguments) {
        CommandLine result{arguments.front() == "domains" ? Command::domains : Command::capabilities, {}};
        for (std::size_t n = 1; n < arguments.size(); n += 2) {
            if (n + 1 >= arguments.size() || arguments[n + 1].empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.capabilities.capability_options_require_nonempty_values")};
            }
            if (arguments[n] == "--source" && result.location.empty()) {
                std::filesystem::path read_1;
                if (diagnostics::Failure read_1_input_failure;
                    !io::decode_path(arguments[n + 1], read_1, read_1_input_failure)) {
                    return invalid_arguments(read_1_input_failure);
                }
                result.location = std::move(read_1);
            } else if (arguments[n] == "--resource" && result.resource_id.empty()) {
                result.resource_id = arguments[n + 1];
            } else {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.capabilities.unknown_or_repeated_capability_option")};
            }
        }
        if (!result.location.empty() && !result.resource_id.empty()) {
            return CommandLine{
                Command::invalid, qcodex::localization::message("message.capabilities.choose_source_or_resource")};
        }
        if (result.command == Command::domains && result.location.empty() && result.resource_id.empty()) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.capabilities.domains_requires_source_or_resource")};
        }
        return result;
    }
    bool write_capabilities(std::ostream &output,
        std::span<const source::ProviderDescriptor> descriptors,
        std::span<const CapabilityFormat> values,
        diagnostics::Failure &failure) {
        capability_output::Report report;
        for (const auto &descriptor : descriptors) {
            capability_output::Provider provider{localization::render(descriptor.status_detail, "en"),
                localization::render(descriptor.display_name, "en"),
                {},
                descriptor.id,
                descriptor.status == source::ProviderStatus::ready ? "ready" : "pending"};
            for (const auto &format : descriptor.formats) {
                provider.formats.push_back(identity(format.identity));
            }
            report.providers.push_back(std::move(provider));
        }
        for (const auto &value : values) {
            report.formats.push_back(build(value));
        }
        return write_json(output, report, failure);
    }
    bool write_domains(std::ostream &output, const CapabilityFormat &value, diagnostics::Failure &failure) {
        const capability_output::DomainsReport report{
            domains(value.domains), identity(value.format.identity), "qcodex.domains/1", source(value.source), "ok"};
        return write_json(output, report, failure);
    }
} // namespace qcodex::cli
