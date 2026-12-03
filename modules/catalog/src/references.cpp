#include "catalog_state.hpp"
#include <qcodex/names/service.hpp>
#include <algorithm>

namespace qcodex::catalog {
    bool Service::publish_references(const source::SourceContext &context,
        const asset::AssetRef &root,
        const asset::SourceReceipt &source,
        std::optional<asset::DataDiagnostic> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if (!source.reference_discovery) {
            operation_output = std::move(std::optional<asset::DataDiagnostic>{});
            return true;
        }
        const auto &discovery = *source.reference_discovery;
        std::vector<std::uint8_t> identity;
        if (!detail::unhex(root.asset_id, identity, operation_failure)) {
            return false;
        }
        database::ReadSession view;
        if (!database.read(view, operation_failure, stop)) {
            return false;
        }
        database::Asset current;
        if (!view.asset(identity, current, operation_failure)) {
            return false;
        }
        const auto publish = [&](diagnostics::Failure &publish_failure) -> bool {
            catalog::CatalogEntry entry;
            if (!detail::entry(current, source_service, context, entry, publish_failure)) {
                return false;
            }
            if (entry.ref != root || !source.lease || source.input_sha256 != root.source_revision ||
                source.reader_revision != root.reader_revision || source.identity != root.identity) {
                publish_failure = diagnostics::Failure{"source_changed", "Reference input identity changed"};
                return false;
            }
            if (discovery.nodes.size() > 100000 || discovery.edges.size() > 200000) {
                publish_failure =
                    diagnostics::Failure{"resource_limit", "Reference discovery exceeds its node/edge limits"};
                return false;
            }
            if (!source.lease->verify(publish_failure)) {
                return false;
            }

            database::ReferenceGraph graph;
            graph.root = current.id;
            graph.part = discovery.part;
            graph.coverage = localization::render(discovery.coverage, "en");
            std::map<std::string, std::string> mapped;
            std::map<std::uint64_t, database::Asset> candidates;
            database::AssetQuery query;
            query.file = current.file;
            database::Version version;
            if (!detail::version(view, context, version, publish_failure)) {
                return false;
            }
            query.version = version.id;
            query.limit = 10000;
            for (;;) {
                database::AssetPage page;
                if (!view.query(query, page, publish_failure)) {
                    return false;
                }
                for (auto &value : page.assets) {
                    candidates.emplace(value.ordinal, std::move(value));
                }
                query.offset += page.assets.size();
                if (query.offset >= page.matched) {
                    break;
                }
            }
            std::map<std::string, database::ReferenceNode> nodes;
            nodes.emplace(root.asset_id, database::ReferenceNode{root.asset_id, current.id, {}, {}, current.locator});
            for (const auto &input : discovery.nodes) {
                if (mapped.contains(input.id)) {
                    publish_failure = diagnostics::Failure{"invalid_references", "Duplicate reference node identity"};
                    return false;
                }
                if (input.id == root.asset_id) {
                    mapped[input.id] = root.asset_id;
                    continue;
                }
                if (input.asset) {
                    std::vector<std::uint8_t> dependency_identity;
                    database::Asset dependency;
                    catalog::CatalogEntry occurrence;
                    if (!detail::unhex(input.asset->asset_id, dependency_identity, publish_failure) ||
                        !view.asset(dependency_identity, dependency, publish_failure) ||
                        !detail::entry(dependency, source_service, context, occurrence, publish_failure)) {
                        return false;
                    }
                    if (occurrence.ref != *input.asset || input.asset->catalog_id != root.catalog_id ||
                        input.asset->type_id != input.type_id) {
                        publish_failure = {
                            "source_changed", "Resolved reference occurrence changed before publication"};
                        return false;
                    }
                    mapped[input.id] = input.asset->asset_id;
                    nodes.emplace(input.asset->asset_id,
                        database::ReferenceNode{input.asset->asset_id, dependency.id, {}, {}, dependency.locator});
                    continue;
                }
                std::vector<const database::Asset *> matches;
                for (auto ordinal : input.ordinals) {
                    const auto found = candidates.find(ordinal);
                    if (found == candidates.end() || found->second.type_id != input.type_id) {
                        continue;
                    }
                    catalog::CatalogEntry candidate;
                    if (!detail::entry(found->second, source_service, context, candidate, publish_failure)) {
                        return false;
                    }
                    if (candidate.ref.object_key == root.object_key) {
                        matches.push_back(&found->second);
                    }
                }
                if (matches.size() == 1 && input.ordinals.size() == 1) {
                    const auto &asset = *matches.front();
                    const auto id = detail::hex(std::span(asset.locator).first(32));
                    mapped[input.id] = id;
                    nodes.emplace(id, database::ReferenceNode{id, asset.id, {}, {}, asset.locator});
                } else {
                    mapped[input.id] = input.id;
                    nodes.emplace(input.id, database::ReferenceNode{input.id, {}, input.name, input.kind});
                    for (const auto *asset : matches) {
                        const auto id = detail::hex(std::span(asset->locator).first(32));
                        nodes.emplace(id, database::ReferenceNode{id, asset->id, {}, {}, asset->locator});
                        graph.edges.push_back({input.id, id, "ordinal " + std::to_string(asset->ordinal), "candidate"});
                    }
                }
            }
            for (const auto &input : discovery.nodes) {
                if (input.diagnostic) {
                    nodes.at(mapped.at(input.id)).diagnostic = localization::render(*input.diagnostic, "en");
                }
            }
            if (!mapped.contains(root.asset_id)) {
                publish_failure = diagnostics::Failure{"invalid_references", "Reference discovery has no root"};
                return false;
            }
            for (const auto &edge : discovery.edges) {
                if (!mapped.contains(edge.from) || !mapped.contains(edge.to)) {
                    publish_failure = diagnostics::Failure{"invalid_references", "Reference edge has no node"};
                    return false;
                }
                graph.edges.push_back({mapped.at(edge.from), mapped.at(edge.to), edge.field, edge.kind});
            }
            for (auto &[id, node] : nodes) {
                graph.nodes.push_back(std::move(node));
            }
            std::ranges::sort(graph.edges, [](const auto &a, const auto &b) {
                return std::tie(a.from, a.to, a.field, a.kind) < std::tie(b.from, b.to, b.field, b.kind);
            });
            graph.edges.erase(std::unique(graph.edges.begin(),
                                  graph.edges.end(),
                                  [](const auto &a, const auto &b) {
                return std::tie(a.from, a.to, a.field, a.kind) == std::tie(b.from, b.to, b.field, b.kind);
            }),
                graph.edges.end());
            if (!source.lease->verify(publish_failure)) {
                return false;
            }

            const database::ReferencePublication publication{std::move(graph), current.locator};
            return database.references().replace_graphs(std::span(&publication, 1), publish_failure, stop);
        };
        diagnostics::Failure publish_failure;
        const bool published = publish(publish_failure);
        if (published) {
            operation_output = std::move(std::optional<asset::DataDiagnostic>{});
            return true;
        }
        if (publish_failure.kind == diagnostics::FailureKind::cancelled) {
            operation_failure = publish_failure;
            return false;
        }
        if (!database.references().clear(current.id, discovery.part, current.locator, operation_failure, {})) {
            return false;
        }

        operation_output =
            std::move(std::optional{asset::DataDiagnostic{publish_failure.code, publish_failure.message}});
        return true;
    }
    bool Service::references(const source::SourceContext &context,
        const asset::ReferenceRequest &request,
        asset::ReferenceGraph &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if (request.depth < 1 || request.depth > 4 || request.max_nodes < 1 || request.max_nodes > 100000 ||
            request.lod > 255) {
            operation_failure = diagnostics::Failure{
                "invalid_arguments", "Reference depth must be 1–4, node limit 1–100000, and LOD 0–255"};
            return false;
        }
        if (request.discover && request.depth > 1) {
            CatalogEntry root;
            if (!asset(context, request.root, root, operation_failure, stop)) {
                return false;
            }
            std::map<std::string, asset::AssetRef> frontier{{root.ref.asset_id, root.ref}}, frozen;
            std::vector<localization::Text> coverage;
            bool truncated = false;
            for (std::uint32_t depth = 0; depth < request.depth && !frontier.empty(); ++depth) {
                std::map<std::string, asset::AssetRef> next;
                for (const auto &[id, ref] : frontier) {
                    if (frozen.contains(id)) {
                        continue;
                    }
                    if (frozen.size() >= request.max_nodes) {
                        truncated = true;
                        break;
                    }
                    CatalogEntry current;
                    if (!asset(context, id, current, operation_failure, stop)) {
                        return false;
                    }
                    if (current.ref != ref) {
                        operation_failure = {
                            "source_changed", "Reference frontier differs from its frozen catalog occurrence"};
                        return false;
                    }
                    frozen.emplace(id, ref);
                    auto direct_request = request;
                    direct_request.root = id;
                    direct_request.depth = 1;
                    asset::ReferenceGraph direct;
                    diagnostics::Failure failure;
                    if (!references(context, direct_request, direct, failure, stop)) {
                        if (depth > 0 &&
                            (failure.code == "unsupported_references" || failure.code == "unsupported_asset" ||
                                failure.code == "unsupported_type")) {
                            coverage.push_back("Reference discovery unavailable for " + id + ": " + failure.message);
                            continue;
                        }
                        operation_failure = std::move(failure);
                        return false;
                    }
                    truncated = truncated || direct.truncated;
                    if (depth + 1 < request.depth) {
                        std::set<std::string> outgoing;
                        for (const auto &edge : direct.edges) {
                            if (edge.from == id) {
                                outgoing.insert(edge.to);
                            }
                        }
                        for (const auto &node : direct.nodes) {
                            if (node.asset && outgoing.contains(node.id) && !frozen.contains(node.asset->asset_id)) {
                                if (next.size() + frozen.size() < request.max_nodes) {
                                    next.emplace(node.asset->asset_id, *node.asset);
                                } else {
                                    truncated = true;
                                }
                            }
                        }
                    }
                }
                frontier = std::move(next);
            }
            auto read_request = request;
            read_request.discover = false;
            asset::ReferenceGraph result;
            if (!references(context, read_request, result, operation_failure, stop)) {
                return false;
            }
            for (const auto &[id, ref] : frozen) {
                CatalogEntry current;
                if (!asset(context, id, current, operation_failure, stop) ||
                    !verify_indexed_source(context, ref, operation_failure, stop)) {
                    return false;
                }
                if (current.ref != ref) {
                    operation_failure = {
                        "source_changed", "A discovered reference source changed before graph publication"};
                    return false;
                }
            }
            result.truncated = result.truncated || truncated;
            result.coverage.insert(result.coverage.end(), coverage.begin(), coverage.end());
            operation_output = std::move(result);
            return true;
        }
        if (request.discover) {
            catalog::CatalogEntry entry;
            if (!asset(context, request.root, entry, operation_failure, stop)) {
                return false;
            }
            std::optional<asset::DataDiagnostic> error;
            if (source_service.references_available(context, entry.ref)) {
                if (!discover_references(context, entry.ref, error, operation_failure, stop)) {
                    return false;
                }
            } else if (entry.model_available) {
                asset::ModelReadOptions options;
                options.lod = request.lod;
                options.materials = true;
                options.discover_references = true;
                std::shared_ptr<const asset::SourceModel> source_input_value;
                if (!model_shared(context, entry.ref, source_input_value, operation_failure, options, stop)) {
                    return false;
                }
                auto source = std::move(source_input_value);
                error = source->reference_error;
            } else if (entry.scene_available) {
                asset::SceneReadOptions options;
                options.materials = true;
                options.discover_references = true;
                std::shared_ptr<const asset::SourceScene> source_input_value;
                if (!scene_shared(context, entry.ref, source_input_value, operation_failure, options, stop)) {
                    return false;
                }
                auto source = std::move(source_input_value);
                error = source->reference_error;
            } else if (animation_available(context, entry.ref)) {
                asset::AnimationReadOptions options;
                options.discover_references = true;
                std::shared_ptr<const asset::SourceAnimation> source_input_value;
                if (!animation_shared(context, entry.ref, source_input_value, operation_failure, options, stop)) {
                    return false;
                }
                auto source = std::move(source_input_value);
                error = source->reference_error;
            } else {
                if (!discover_references(context, entry.ref, error, operation_failure, stop)) {
                    return false;
                }
            }
            if (error) {
                operation_failure = diagnostics::Failure{"reference_index_failed", error->message};
                return false;
            }
        }
        database::ReadSession view;
        if (!database.read(view, operation_failure, stop)) {
            return false;
        }
        std::vector<std::uint8_t> identity;
        if (!detail::unhex(request.root, identity, operation_failure)) {
            return false;
        }
        std::uint64_t dictionary_source;
        if (!names.selected_source_id(view, dictionary_source, operation_failure)) {
            return false;
        }
        database::Asset root;
        if (!view.asset(identity, root, operation_failure, dictionary_source)) {
            return false;
        }
        catalog::CatalogEntry root_entry;
        if (!detail::entry(root, source_service, context, root_entry, operation_failure)) {
            return false;
        }
        if (!verify_indexed_source(context, root_entry.ref, operation_failure, stop)) {
            return false;
        }

        asset::ReferenceGraph result;
        result.root = request.root;
        std::map<std::string, asset::ReferenceNode> nodes;
        nodes.emplace(
            request.root, asset::ReferenceNode{request.root, root_entry.name, root_entry.type_name, root_entry.ref});
        std::set<database::Id> frontier{root.id}, visited;
        std::set<asset::ReferenceEdge> edges;
        std::set<std::uint64_t> graphs;
        for (unsigned depth = 0; depth < request.depth; ++depth) {
            std::set<database::Id> next;
            for (auto id : frontier) {
                if (!visited.insert(id).second) {
                    continue;
                }
                std::vector<database::ReferenceGraph> forward;
                if (!view.references(id, forward, operation_failure)) {
                    return false;
                }
                std::vector<database::ReferenceGraph> reverse;
                if (!view.references(id, reverse, operation_failure, true)) {
                    return false;
                }
                forward.insert(
                    forward.end(), std::make_move_iterator(reverse.begin()), std::make_move_iterator(reverse.end()));
                for (const auto &graph : forward) {
                    if (!graphs.insert(graph.id).second) {
                        continue;
                    }
                    result.coverage.push_back(graph.coverage);
                    for (const auto &node : graph.nodes) {
                        if (const auto existing = nodes.find(node.key); existing != nodes.end()) {
                            if (node.diagnostic && !existing->second.diagnostic) {
                                existing->second.diagnostic = *node.diagnostic;
                            }
                            continue;
                        }
                        if (nodes.size() >= request.max_nodes) {
                            result.truncated = true;
                            continue;
                        }
                        asset::ReferenceNode value{node.key, node.label.value_or(""), node.kind.value_or("")};
                        if (node.diagnostic) {
                            value.diagnostic = *node.diagnostic;
                        }
                        if (node.asset) {
                            database::Asset stored;
                            if (!view.asset_by_id(*node.asset, stored, operation_failure, dictionary_source)) {
                                return false;
                            }
                            catalog::CatalogEntry entry;
                            if (!detail::entry(stored, source_service, context, entry, operation_failure)) {
                                return false;
                            }
                            value.name = entry.name;
                            value.kind = entry.type_name;
                            value.asset = entry.ref;
                            next.insert(*node.asset);
                        }
                        nodes.emplace(node.key, std::move(value));
                    }
                    for (const auto &edge : graph.edges) {
                        if (nodes.contains(edge.from) && nodes.contains(edge.to)) {
                            edges.insert({edge.from, edge.to, edge.field, edge.kind});
                        }
                    }
                }
            }
            frontier = std::move(next);
        }
        result.indexed_roots = graphs.size();
        for (auto &[id, node] : nodes) {
            result.nodes.push_back(std::move(node));
        }
        result.edges.assign(edges.begin(), edges.end());
        result.coverage.push_back("Reverse references cover only previously discovered assets.");
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::catalog
