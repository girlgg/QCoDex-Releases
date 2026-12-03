#include "localization/message.hpp"
#include "reference_graph.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <deque>
#include <map>
#include <tuple>
#include <cmath>

namespace qcodex::desktop {
    namespace {
        UiText text(const localization::Text &value) {
            return ui_text(value);
        }
        QString text(std::string_view value) {
            return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
        }
        QString text(const char *value) {
            return QString::fromUtf8(value);
        }
        QString text(const std::string &value) {
            return QString::fromStdString(value);
        }
    } // namespace
    bool prepare_references(asset::ReferenceGraph graph,
        std::shared_ptr<const ReferenceView> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        auto value = std::make_shared<ReferenceView>();
        value->graph = std::move(graph);
        const auto &g = value->graph;
        std::map<std::string, std::vector<std::string>> incoming, outgoing;
        for (const auto &edge : g.edges) {
            incoming[edge.to].push_back(edge.from);
            outgoing[edge.from].push_back(edge.to);
        }
        std::map<std::string, int> levels{{g.root, 0}};
        for (const int direction : {-1, 1}) {
            std::deque<std::pair<std::string, int>> queue{{g.root, 0}};
            const auto &adjacency = direction < 0 ? incoming : outgoing;
            while (!queue.empty()) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto [id, level] = std::move(queue.front());
                queue.pop_front();
                if (const auto found = adjacency.find(id); found != adjacency.end()) {
                    for (const auto &target : found->second) {
                        if (levels.emplace(target, level + direction).second) {
                            queue.emplace_back(target, level + direction);
                        }
                    }
                }
            }
        }
        std::map<int, std::vector<std::size_t>> columns;
        for (std::size_t i = 0; i < g.nodes.size(); ++i) {
            columns[levels.contains(g.nodes[i].id) ? levels.at(g.nodes[i].id) : 1].push_back(i);
        }
        double min_x = 0, min_y = 0, max_x = 0, max_y = 0;
        value->rows.reserve(g.nodes.size());
        for (auto &[level, column] : columns) {
            std::ranges::sort(column, [&](auto a, auto b) {
                const auto &x = g.nodes[a];
                const auto &y = g.nodes[b];
                return std::tuple{!x.asset, x.name, x.id} < std::tuple{!y.asset, y.name, y.id};
            });
            for (std::size_t i = 0; i < column.size(); ++i) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto source = column[i];
                const auto &n = g.nodes[source];
                const double row = i == 0 ? 0 : i % 2 ? -double((i + 1) / 2) : double(i / 2);
                ReferenceRow item{text(n.id),
                    text(n.name),
                    text(n.kind),
                    {},
                    level * 285.0 - 95,
                    row * 105.0 - 39,
                    source,
                    n.diagnostic.has_value(),
                    n.asset.has_value()};
                item.details = item.name + "\n" + item.kind + "\n" + item.id;
                if (n.asset) {
                    item.details += qcodex::desktop::ui_message("message.material-inspector.source_2",
                        {QString::fromStdWString(n.asset->source_path.filename().native())});
                    if (n.asset->object_key) {
                        item.details += "::" + text(*n.asset->object_key);
                    }
                }
                if (n.diagnostic) {
                    item.details +=
                        qcodex::desktop::ui_message("message.reference-graph.unresolved", {text(*n.diagnostic)});
                }
                min_x = (std::min)(min_x, item.x - 24);
                min_y = (std::min)(min_y, item.y - 24);
                max_x = (std::max)(max_x, item.x + 214);
                max_y = (std::max)(max_y, item.y + 102);
                if (n.id == g.root) {
                    value->root_row = static_cast<int>(value->rows.size());
                }
                value->rows.push_back(std::move(item));
            }
        }
        std::map<std::string, std::size_t> indices;
        for (std::size_t i = 0; i < value->rows.size(); ++i) {
            auto &row = value->rows[i];
            row.x -= min_x;
            row.y -= min_y;
            indices.emplace(g.nodes[row.source].id, i);
        }
        for (const auto &edge : g.edges) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto a = indices.find(edge.from), b = indices.find(edge.to);
            if (a == indices.end() || b == indices.end()) {
                continue;
            }
            auto &from = value->rows[a->second];
            auto &to = value->rows[b->second];
            const bool forward = from.x < to.x;
            const auto ax = from.x + (forward ? 190 : 0), bx = to.x + (forward ? 0 : 190), ay = from.y + 39,
                       by = to.y + 39;
            const auto sign = forward ? 1.0 : -1.0, bend = (std::max)(24.0, std::abs(bx - ax) / 2);
            value->path += QStringLiteral("M %1 %2 C %3 %2 %4 %5 %6 %5 M %7 %8 L %6 %5 L %7 %9 ")
                               .arg(ax)
                               .arg(ay)
                               .arg(ax + sign * bend)
                               .arg(bx - sign * bend)
                               .arg(by)
                               .arg(bx)
                               .arg(bx - sign * 7)
                               .arg(by - 4)
                               .arg(by + 4);
            from.details += "\n→ " + to.name + "\n  " + text(edge.field) + " · " + text(edge.kind);
            if (a != b) {
                to.details += "\n← " + from.name + "\n  " + text(edge.field) + " · " + text(edge.kind);
            }
        }
        value->width = max_x - min_x;
        value->height = max_y - min_y;
        if (value->root_row >= 0) {
            const auto &root = value->rows[std::size_t(value->root_row)];
            value->title = root.name;
            value->root_x = root.x + 95;
            value->root_y = root.y + 39;
        }
        value->status = qcodex::desktop::ui_message("message.reference-graph.nodes_relationships_root_assets_indexed",
            {g.nodes.size(),
                g.edges.size(),
                g.indexed_roots,
                g.truncated
                    ? qcodex::desktop::ui_message("message.reference-graph.query_scope_limit_reached_narrow_the_scope")
                    : QString{}});
        for (const auto &coverage : g.coverage) {
            value->status += "\n" + text(coverage);
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(value);
        return true;
    }
    int ReferenceNodes::rowCount(const QModelIndex &parent) const {
        return parent.isValid() || !this->view ? 0 : static_cast<int>(this->view->rows.size());
    }
    QVariant ReferenceNodes::data(const QModelIndex &index, int role) const {
        if (!this->view || !index.isValid() || index.column() != 0 || index.row() < 0 ||
            std::size_t(index.row()) >= this->view->rows.size()) {
            return {};
        }
        const auto &row = this->view->rows[std::size_t(index.row())];
        switch (role) {
        case Id:
            return row.id;
        case Qt::DisplayRole:
        case Name:
            return row.name;
        case Kind:
            return row.kind;
        case X:
            return row.x;
        case Y:
            return row.y;
        case Unresolved:
            return row.unresolved;
        case HasAsset:
            return row.has_asset;
        default:
            return {};
        }
    }
    QHash<int, QByteArray> ReferenceNodes::roleNames() const {
        return {{Id, "nodeId"},
            {Name, "nodeName"},
            {Kind, "nodeKind"},
            {X, "nodeX"},
            {Y, "nodeY"},
            {Unresolved, "unresolved"},
            {HasAsset, "hasAsset"}};
    }
    void ReferenceNodes::replace(std::shared_ptr<const ReferenceView> view) {
        beginResetModel();
        this->view = std::move(view);
        endResetModel();
    }
} // namespace qcodex::desktop
