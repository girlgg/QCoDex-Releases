#include "storage.hpp"
#include <qcodex/measurement/scope.hpp>

namespace qcodex::database {
    namespace storage {
        bool references(Connection &db,
            Id root,
            bool reverse,
            std::vector<ReferenceGraph> &operation_output,
            diagnostics::Failure &operation_failure) {
            Query graphs;
            if (!graphs.prepare(db,
                    reverse
                        ? "SELECT DISTINCT g.id,g.root_asset_id,g.part,g.coverage,g.read_revision,g.limitation_code,g.limitation_message FROM reference_graphs g JOIN reference_nodes n ON n.graph_id=g.id WHERE n.asset_id=? ORDER BY g.id"
                        : "SELECT id,root_asset_id,part,coverage,read_revision,limitation_code,limitation_message FROM reference_graphs WHERE root_asset_id=? ORDER BY id",
                    operation_failure)) {
                return false;
            }
            if (!graphs.bind(1, root, operation_failure)) {
                return false;
            }

            std::vector<ReferenceGraph> result;
            while (true) {
                diagnostics::Failure row_failure;
                const auto row_state = graphs.step(row_failure);
                if (row_state == sqlite::Step::failed) {
                    operation_failure = row_failure;
                    return false;
                }
                const bool row = row_state == sqlite::Step::row;
                if (!row) {
                    break;
                }
                ReferenceGraph graph{graphs.number(0), graphs.number(1), graphs.text(2), graphs.text(3)};
                graph.read_revision = graphs.text(4);
                graph.limitation_code = graphs.text(5);
                graph.limitation_message = graphs.text(6);
                Query nodes;
                if (!nodes.prepare(db,
                        "SELECT node_key,asset_id,label,kind,diagnostic FROM reference_nodes WHERE graph_id=? ORDER BY node_key",
                        operation_failure)) {
                    return false;
                }
                if (!nodes.bind(1, graph.id, operation_failure)) {
                    return false;
                }

                while (true) {
                    diagnostics::Failure row_failure;
                    const auto row_state = nodes.step(row_failure);
                    if (row_state == sqlite::Step::failed) {
                        operation_failure = row_failure;
                        return false;
                    }
                    const bool row = row_state == sqlite::Step::row;
                    if (!row) {
                        break;
                    }
                    ReferenceNode node;
                    node.key = nodes.text(0);
                    if (!nodes.null(1)) {
                        node.asset = nodes.number(1);
                    }
                    node.label = nodes.optional(2);
                    node.kind = nodes.optional(3);
                    node.diagnostic = nodes.optional(4);
                    graph.nodes.push_back(std::move(node));
                }
                Query edges;
                if (!edges.prepare(db,
                        "SELECT from_key,to_key,field,kind FROM reference_edges WHERE graph_id=? ORDER BY from_key,to_key,field,kind",
                        operation_failure)) {
                    return false;
                }
                if (!edges.bind(1, graph.id, operation_failure)) {
                    return false;
                }

                while (true) {
                    diagnostics::Failure row_failure;
                    const auto row_state = edges.step(row_failure);
                    if (row_state == sqlite::Step::failed) {
                        operation_failure = row_failure;
                        return false;
                    }
                    const bool row = row_state == sqlite::Step::row;
                    if (!row) {
                        break;
                    }
                    graph.edges.push_back({edges.text(0), edges.text(1), edges.text(2), edges.text(3)});
                }
                result.push_back(std::move(graph));
            }
            operation_output = std::move(result);
            return true;
        }
    } // namespace storage
    bool ReferenceRepository::assembly_page(const DefinitionInputs &inputs,
        std::span<AssemblyPageRow> rows,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        storage::Lease lease;
        storage::Transaction read;
        storage::Query query;
        if (!lease.acquire(state, failure, stop) || !read.begin(*lease.db, false, failure) ||
            !query.prepare(*lease.db,
                "SELECT b.status,b.payload FROM assets a JOIN assembly_browser b ON b.root_asset_id=a.id "
                "JOIN index_units u ON u.id=a.unit_id JOIN version_files f ON f.id=u.file_id "
                "JOIN versions v ON v.id=f.version_id "
                "WHERE substr(a.locator,1,32)=? AND f.version_id=? AND v.catalog_revision=? AND b.revision=2",
                failure)) {
            return false;
        }
        for (auto &row : rows) {
            if (!query.blob(1, row.identity, failure) || !query.bind(2, inputs.version, failure) ||
                !query.bind(3, inputs.catalog_revision, failure)) {
                return false;
            }
            const auto step = query.step(failure);
            if (step == sqlite::Step::failed) {
                return false;
            }
            if (step == sqlite::Step::row) {
                row.status = query.text(0);
                row.payload = query.text(1);
            }
            if (!query.reset(failure)) {
                return false;
            }
        }
        return true;
    }
    bool ReferenceRepository::publish_assembly(const DefinitionInputs &inputs,
        std::span<const AssemblyPageRow> rows,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        storage::Write write;
        storage::Query locate, insert, link, watch;
        if (!write.begin(state, failure, stop) ||
            !locate.prepare(write.db(),
                "SELECT a.id FROM assets a JOIN index_units u ON u.id=a.unit_id JOIN version_files f ON f.id=u.file_id "
                "JOIN versions v ON v.id=f.version_id WHERE substr(a.locator,1,32)=? AND v.id=? AND v.catalog_revision=?",
                failure) ||
            !insert.prepare(write.db(),
                "INSERT OR REPLACE INTO assembly_browser(root_asset_id,status,payload,revision) VALUES(?,?,?,2)",
                failure) ||
            !link.prepare(write.db(), "INSERT OR IGNORE INTO assembly_dependencies VALUES(?,?)", failure) ||
            !watch.prepare(write.db(), "INSERT OR IGNORE INTO assembly_candidates VALUES(?,?,?)", failure)) {
            return false;
        }
        const auto find = [&](const auto &key, Id &id) {
            if (!locate.blob(1, key, failure) || !locate.bind(2, inputs.version, failure) ||
                !locate.bind(3, inputs.catalog_revision, failure)) {
                return false;
            }
            const auto step = locate.step(failure);
            if (step == sqlite::Step::failed) {
                return false;
            }
            if (step != sqlite::Step::row) {
                failure = {"source_changed", "Assembly input changed before publication"};
                return false;
            }
            id = locate.number(0);
            return locate.reset(failure);
        };
        for (const auto &row : rows) {
            Id root;
            if (!find(row.identity, root) || !insert.bind(1, root, failure) || !insert.bind(2, row.status, failure) ||
                !insert.bind(3, row.payload, failure) || insert.step(failure) != sqlite::Step::done ||
                !insert.reset(failure)) {
                return false;
            }
            for (const auto &key : row.dependencies) {
                Id dependency;
                if (!find(key, dependency) || !link.bind(1, root, failure) || !link.bind(2, dependency, failure) ||
                    link.step(failure) != sqlite::Step::done || !link.reset(failure)) {
                    return false;
                }
            }
            for (const auto &key : row.keys) {
                if (!watch.bind(1, root, failure) || !watch.bind(2, inputs.version, failure) ||
                    !watch.bind(3, key, failure) || watch.step(failure) != sqlite::Step::done ||
                    !watch.reset(failure)) {
                    return false;
                }
            }
        }
        return write.commit(failure);
    }
    bool ReferenceRepository::read_roster(Id version, std::span<const std::uint8_t> root, std::string &payload,
        diagnostics::Failure &failure, std::stop_token stop) const {
        storage::Lease lease;
        storage::Query query;
        if (!lease.acquire(state, failure, stop) || !query.prepare(*lease.db,
            "SELECT r.payload FROM assets a JOIN assembly_rosters r ON r.root_asset_id=a.id "
            "JOIN index_units u ON u.id=a.unit_id JOIN version_files f ON f.id=u.file_id "
            "WHERE substr(a.locator,1,32)=? AND f.version_id=? AND length(r.payload)<=16777216", failure) ||
            !query.blob(1,root,failure) || !query.bind(2,version,failure)) {
            return false;
        }
        const auto step=query.step(failure);
        if (step==sqlite::Step::failed) {
            return false;
        }
        payload=step==sqlite::Step::row?query.text(0):std::string{};
        return true;
    }

    bool ReferenceRepository::save_roster(const DefinitionInputs &inputs, std::span<const std::uint8_t> root,
        std::string_view payload, diagnostics::Failure &failure, std::stop_token stop) const {
        storage::Write write;
        storage::Query query;
        if (!write.begin(state,failure,stop) || !query.prepare(write.db(),
            "INSERT INTO assembly_rosters(root_asset_id,payload) SELECT a.id,? FROM assets a "
            "JOIN index_units u ON u.id=a.unit_id JOIN version_files f ON f.id=u.file_id JOIN versions v ON v.id=f.version_id "
            "WHERE substr(a.locator,1,32)=? AND v.id=? AND v.catalog_revision=? "
            "ON CONFLICT(root_asset_id) DO UPDATE SET payload=excluded.payload WHERE payload<>excluded.payload",failure) ||
            !query.bind(1,payload,failure) || !query.blob(2,root,failure) || !query.bind(3,inputs.version,failure) ||
            !query.bind(4,inputs.catalog_revision,failure) || query.step(failure)!=sqlite::Step::done) {
            return false;
        }
        return write.commit(failure);
    }

    bool ReferenceRepository::readiness(Id root,
        std::string_view part,
        std::string_view revision,
        ReferenceReadiness &output,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        storage::Lease lease;
        storage::Query query;
        if (!lease.acquire(state, failure, stop) ||
            !query.prepare(*lease.db,
                "SELECT read_revision,coverage,limitation_code,limitation_message FROM reference_graphs WHERE root_asset_id=? AND part=?",
                failure) ||
            !query.bind(1, root, failure) || !query.bind(2, part, failure)) {
            return false;
        }
        const auto row = query.step(failure);
        if (row == sqlite::Step::failed) {
            return false;
        }
        ReferenceReadiness value;
        if (row == sqlite::Step::row) {
            value.current = !revision.empty() && query.text(0) == revision;
            value.coverage = query.text(1);
            value.limitation_code = query.text(2);
            value.limitation_message = query.text(3);
        }
        output = std::move(value);
        return true;
    }
    bool ReferenceRepository::replace_graphs(std::span<const ReferencePublication> publications,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        QCODEX_MEASURE_SCOPE(Database::PublishReferenceGraph);
        if (publications.empty()) {
            return true;
        }
        storage::Write write;
        if (!write.begin(state, operation_failure, stop)) {
            return false;
        }
        auto &db = write.db();
        storage::Query check;
        if (!check.prepare(db, "SELECT locator FROM assets WHERE id=?", operation_failure)) {
            return false;
        }
        storage::Query clear;
        if (!clear.prepare(db, "DELETE FROM reference_graphs WHERE root_asset_id=? AND part=?", operation_failure)) {
            return false;
        }
        storage::Query insert;
        if (!insert.prepare(db,
                "INSERT INTO reference_graphs(root_asset_id,part,coverage,read_revision,limitation_code,limitation_message) VALUES(?,?,?,?,?,?) RETURNING id",
                operation_failure)) {
            return false;
        }
        storage::Query node;
        if (!node.prepare(db,
                "INSERT INTO reference_nodes(graph_id,node_key,asset_id,label,kind,diagnostic) VALUES(?,?,?,?,?,?)",
                operation_failure)) {
            return false;
        }
        storage::Query edge;
        if (!edge.prepare(db, "INSERT INTO reference_edges VALUES(?,?,?,?,?)", operation_failure)) {
            return false;
        }
        for (const auto &publication : publications) {
            const auto &graph = publication.graph;
            const auto &expected = publication.expected_root;
            if (graph.expected_inputs) {
                const auto &inputs = *graph.expected_inputs;
                storage::Query revision;
                if (!revision.prepare(db, "SELECT catalog_revision FROM versions WHERE id=?", operation_failure) ||
                    !revision.bind(1, inputs.version, operation_failure)) {
                    return false;
                }
                const auto row = revision.step(operation_failure);
                if (row == sqlite::Step::failed) {
                    return false;
                }
                if (row != sqlite::Step::row || revision.number(0) != inputs.catalog_revision) {
                    operation_failure = {"source_changed", "Definition directory changed before publication"};
                    return false;
                }
                if (inputs.dictionary) {
                    if (!revision.prepare(
                            db, "SELECT generation FROM dictionary_sources WHERE id=?", operation_failure) ||
                        !revision.bind(1, inputs.dictionary, operation_failure)) {
                        return false;
                    }
                    const auto current = revision.step(operation_failure);
                    if (current == sqlite::Step::failed) {
                        return false;
                    }
                    if (current != sqlite::Step::row || revision.number(0) != inputs.dictionary_generation) {
                        operation_failure = {"name_source_changed", "Definition dictionary changed before publication"};
                        return false;
                    }
                }
            }
            if (!check.bind(1, graph.root, operation_failure)) {
                return false;
            }

            diagnostics::Failure found_failure;
            const auto found_state = check.step(found_failure);
            if (found_state == sqlite::Step::failed) {
                operation_failure = found_failure;
                return false;
            }
            const bool found = found_state == sqlite::Step::row;
            if (!found || check.bytes(0) != std::vector<std::uint8_t>(expected.begin(), expected.end())) {
                operation_failure = diagnostics::Failure{"source_changed", "Reference root changed during discovery"};
                return false;
            }
            if (!check.reset(operation_failure)) {
                return false;
            }

            for (const auto &node : graph.nodes) {
                if (node.asset) {
                    if (!check.bind(1, *node.asset, operation_failure)) {
                        return false;
                    }

                    diagnostics::Failure present_failure;
                    const auto present_state = check.step(present_failure);
                    if (present_state == sqlite::Step::failed) {
                        operation_failure = present_failure;
                        return false;
                    }
                    const bool present = present_state == sqlite::Step::row;
                    if (!present || check.bytes(0) != node.expected_locator) {
                        operation_failure =
                            diagnostics::Failure{"source_changed", "Reference target changed during discovery"};
                        return false;
                    }
                    if (!check.reset(operation_failure)) {
                        return false;
                    }
                }
            }
            if (!clear.bind(1, graph.root, operation_failure)) {
                return false;
            }

            if (!clear.bind(2, graph.part, operation_failure)) {
                return false;
            }

            if (clear.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
            if (!clear.reset(operation_failure)) {
                return false;
            }
            if (!insert.bind(1, graph.root, operation_failure)) {
                return false;
            }

            if (!insert.bind(2, graph.part, operation_failure)) {
                return false;
            }

            if (!insert.bind(3, graph.coverage, operation_failure) ||
                !insert.bind(4, graph.read_revision, operation_failure) ||
                !insert.bind(5, graph.limitation_code, operation_failure) ||
                !insert.bind(6, graph.limitation_message, operation_failure)) {
                return false;
            }

            if (insert.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
            const auto id = insert.number(0);
            if (!insert.reset(operation_failure)) {
                return false;
            }
            for (const auto &n : graph.nodes) {
                if (!node.bind(1, id, operation_failure)) {
                    return false;
                }

                if (!node.bind(2, n.key, operation_failure)) {
                    return false;
                }

                if (!node.bind(3, n.asset, operation_failure)) {
                    return false;
                }

                if (!node.bind(4, n.label, operation_failure)) {
                    return false;
                }

                if (!node.bind(5, n.kind, operation_failure) || !node.bind(6, n.diagnostic, operation_failure)) {
                    return false;
                }

                diagnostics::Failure query_value_failure;
                if (node.step(query_value_failure) == sqlite::Step::failed) {
                    operation_failure = query_value_failure;
                    return false;
                }
                if (!node.reset(operation_failure)) {
                    return false;
                }
            }
            for (const auto &e : graph.edges) {
                if (!edge.bind(1, id, operation_failure)) {
                    return false;
                }

                if (!edge.bind(2, e.from, operation_failure)) {
                    return false;
                }

                if (!edge.bind(3, e.to, operation_failure)) {
                    return false;
                }

                if (!edge.bind(4, e.field, operation_failure)) {
                    return false;
                }

                if (!edge.bind(5, e.kind, operation_failure)) {
                    return false;
                }

                diagnostics::Failure query_value_failure;
                if (edge.step(query_value_failure) == sqlite::Step::failed) {
                    operation_failure = query_value_failure;
                    return false;
                }
                if (!edge.reset(operation_failure)) {
                    return false;
                }
            }
        }
        return write.commit(operation_failure);
    }
    bool ReferenceRepository::query(Id root,
        std::vector<ReferenceGraph> &operation_output,
        diagnostics::Failure &operation_failure,
        bool reverse,
        std::stop_token stop) const {
        storage::Lease lease;
        if (!lease.acquire(state, operation_failure, stop)) {
            return false;
        }
        storage::Transaction tx;
        if (!tx.begin(*lease.db, false, operation_failure)) {
            return false;
        }
        std::vector<ReferenceGraph> database_value;
        if (!storage::references(*lease.db, root, reverse, database_value, operation_failure)) {
            return false;
        }
        operation_output = std::move(database_value);
        return true;
    }
    bool ReferenceRepository::clear(Id root,
        std::string_view part,
        std::span<const std::uint8_t> expected,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        storage::Write write;
        if (!write.begin(state, operation_failure, stop)) {
            return false;
        }
        Asset current;
        if (!storage::asset_by_id(write.db(), root, 0, current, operation_failure)) {
            return false;
        }
        if (current.locator != std::vector<std::uint8_t>(expected.begin(), expected.end())) {
            return true;
        }
        storage::Query q;
        if (!q.prepare(
                write.db(), "DELETE FROM reference_graphs WHERE root_asset_id=? AND part=?", operation_failure)) {
            return false;
        }
        if (!q.bind(1, root, operation_failure)) {
            return false;
        }

        if (!q.bind(2, part, operation_failure)) {
            return false;
        }

        diagnostics::Failure query_value_failure;
        if (q.step(query_value_failure) == sqlite::Step::failed) {
            operation_failure = query_value_failure;
            return false;
        }
        return write.commit(operation_failure);
    }
} // namespace qcodex::database
