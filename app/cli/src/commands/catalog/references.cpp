#include <qcodex/application/catalog.hpp>
#include <qcodex/localization/message.hpp>
#include "installation_options.hpp"
#include "commands/catalog/references.hpp"
#include <qcodex/io/path.hpp>
#include "output.hpp"
#include <charconv>
#include <ostream>
#include <set>

namespace qcodex::cli {
    namespace reference_output {
        using Asset = application::AssetReferenceDescription;
        struct Node {
            std::optional<Asset> asset;
            std::optional<std::string> diagnostic;
            std::string id, kind, name;
        };
        struct Report {
            std::vector<std::string> coverage;
            std::span<const asset::ReferenceEdge> edges;
            std::uint64_t indexed_roots = 0;
            std::vector<Node> nodes;
            std::string root;
            std::string schema = "qcodex.asset-references/1", status = "ok";
            bool truncated = false;
        };
    }
} // namespace qcodex::cli

namespace qcodex::cli {
    CommandLine parse_references(std::span<const std::string_view> args) {
        CommandLine result{Command::asset_references, {}};
        result.reference_query.max_nodes = 150;
        std::set<std::string_view> seen;
        for (std::size_t i = 1; i < args.size();) {
            const auto key = args[i++];
            if (!seen.insert(key).second) {
                return CommandLine{
                    Command::invalid, qcodex::localization::message("message.references.repeated_reference_option")};
            }
            if (key == "--discover") {
                result.reference_query.discover = true;
                continue;
            }
            if (i >= args.size() || args[i].empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.references.reference_options_require_nonempty_values")};
            }
            const auto value = args[i++];
            bool installation_option;
            if (diagnostics::Failure option_failure;
                !assign_installation(result, key, value, installation_option, option_failure)) {
                return invalid_arguments(option_failure);
            }
            if (installation_option) {
            } else if (key == "--asset") {
                result.asset_id = value;
            } else if (key == "--depth" || key == "--max-nodes" || key == "--lod") {
                std::uint32_t number = 0;
                const auto parsed = std::from_chars(value.data(), value.data() + value.size(), number);
                const auto limit = key == "--depth" ? 4u : key == "--max-nodes" ? 100000u : 255u;
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || number > limit ||
                    (key != "--lod" && number == 0)) {
                    return CommandLine{
                        Command::invalid, "Reference depth must be 1–4, node limit 1–100000, and LOD 0–255"};
                }
                if (key == "--depth") {
                    result.reference_query.depth = number;
                } else if (key == "--max-nodes") {
                    result.reference_query.max_nodes = number;
                } else {
                    result.lod = number;
                }
            } else {
                return CommandLine{
                    Command::invalid, qcodex::localization::message("message.references.unknown_reference_option")};
            }
        }
        if (!has_installation(result) || result.asset_id.empty()) {
            return CommandLine{Command::invalid,
                qcodex::localization::message(
                    "message.references.asset_references_requires_source_or_resource_and_asset")};
        }
        if (seen.contains("--lod") && !result.reference_query.discover) {
            return CommandLine{
                Command::invalid, qcodex::localization::message("message.references.lod_requires_discover")};
        }
        result.reference_query.root = result.asset_id;
        result.reference_query.lod = result.lod;
        return result;
    }
    bool write_references(std::ostream &output, const asset::ReferenceGraph &graph, diagnostics::Failure &failure) {
        reference_output::Report report{localization::render_all(graph.coverage, "en"),
            graph.edges,
            graph.indexed_roots,
            {},
            graph.root,
            "qcodex.asset-references/1",
            "ok",
            graph.truncated};
        for (const auto &node : graph.nodes) {
            reference_output::Node result;
            if (node.asset) {
                application::AssetReferenceDescription ref;
                if (!application::describe_asset_reference(*node.asset, ref, failure)) {
                    return false;
                }
                result.asset = std::move(ref);
            }
            if (node.diagnostic) {
                result.diagnostic = localization::render(*node.diagnostic, "en");
            }
            result.id = node.id;
            result.kind = node.kind;
            result.name = node.name;
            report.nodes.push_back(std::move(result));
        }
        return write_json(output, report, failure);
    }
} // namespace qcodex::cli
