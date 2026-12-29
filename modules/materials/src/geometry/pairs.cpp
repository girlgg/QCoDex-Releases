#include <qcodex/localization/message.hpp>
// Orientation selects an editable paired-cap preview convention.
#include "internal.hpp"
#include <algorithm>
#include <bit>
#include <limits>
#include <iterator>
#include <map>
#include <set>

namespace qcodex::materials::geometry {
    namespace {
        using Position = std::array<std::uint32_t, 3>;
        template<class T> using Edge = std::pair<T, T>;
        template<class T> Edge<T> edge(T a, T b) {
            return a < b ? Edge<T>{a, b} : Edge<T>{b, a};
        }
        Position position(V3 value) {
            Position result;
            for (std::size_t n = 0; n < 3; ++n) {
                result[n] = value[n] == 0 ? 0 : std::bit_cast<std::uint32_t>(value[n]);
            }
            return result;
        }
        diagnostics::Failure fail(localization::Text reason) {
            return {"preview_basis_unavailable",
                localization::message("message.pairs.paired_cap_preview_bases_unavailable", {reason})};
        }
        struct Disk {
            std::set<std::size_t> vertices;
            std::set<Position> positions, rim;
            std::map<Edge<Position>, std::size_t> edges;
            std::set<Edge<Position>> rim_edges;
            int orientation = 0;
        };
        bool disk(const Candidate &candidate, Disk &operation_output, diagnostics::Failure &operation_failure) {
            const auto &mesh = *candidate.mesh;
            if (!mesh.primary_uvs() || !mesh.tangents) {
                operation_failure = fail(qcodex::localization::message("message.pairs.disk_attributes_missing"));
                return false;
            }
            Disk result;
            std::map<Edge<std::size_t>, std::size_t> edges;
            for (const auto triangle : candidate.triangles) {
                std::array<std::size_t, 3> ids{triangle[0], triangle[1], triangle[2]};
                result.vertices.insert(ids.begin(), ids.end());
                for (std::size_t n = 0; n < 3; ++n) {
                    ++edges[edge(ids[n], ids[(n + 1) % 3])];
                }
                const auto &uvs = *mesh.primary_uvs();
                const auto a = uvs[ids[0]];
                const auto b = uvs[ids[1]];
                const auto c = uvs[ids[2]];
                const double determinant =
                    (double(b[0]) - a[0]) * (double(c[1]) - a[1]) - (double(b[1]) - a[1]) * (double(c[0]) - a[0]);
                if (std::abs(determinant) <= 1e-12) {
                    operation_failure =
                        fail(qcodex::localization::message("message.pairs.disk_uv_triangles_are_degenerate"));
                    return false;
                }
                const int sign = determinant < 0 ? -1 : 1;
                if (result.orientation && result.orientation != sign) {
                    operation_failure =
                        fail(qcodex::localization::message("message.pairs.disk_uv_winding_is_discontinuous"));
                    return false;
                }
                result.orientation = sign;
            }
            if (static_cast<std::int64_t>(result.vertices.size()) - static_cast<std::int64_t>(edges.size()) +
                        static_cast<std::int64_t>(candidate.triangles.size()) !=
                    1 ||
                std::ranges::any_of(edges,
                    [](const auto &e) {
                return e.second > 2;
            }) ||
                !result.orientation || std::ranges::any_of(result.vertices, [&](auto n) {
                const auto w = (*mesh.tangents)[n][3];
                return w == 0 || (w < 0 ? -1 : 1) != result.orientation;
            })) {
                operation_failure = fail(qcodex::localization::message(
                    "message.pairs.component_is_not_a_disk_with_consistent_handedness_winding"));
                return false;
            }
            std::map<std::size_t, std::vector<std::size_t>> boundary;
            for (const auto &[e, count] : edges) {
                if (count == 1) {
                    boundary[e.first].push_back(e.second);
                    boundary[e.second].push_back(e.first);
                }
            }
            if (boundary.size() < 3 || std::ranges::any_of(boundary, [](const auto &row) {
                return row.second.size() != 2;
            })) {
                operation_failure =
                    fail(qcodex::localization::message("message.pairs.disk_boundary_is_not_a_simple_rim"));
                return false;
            }
            std::set<std::size_t> reached;
            std::vector<std::size_t> pending{boundary.begin()->first};
            while (!pending.empty()) {
                const auto n = pending.back();
                pending.pop_back();
                if (reached.insert(n).second) {
                    const auto &neighbors = boundary.find(n)->second;
                    pending.insert(pending.end(), neighbors.begin(), neighbors.end());
                }
            }
            if (reached.size() != boundary.size()) {
                operation_failure =
                    fail(qcodex::localization::message("message.pairs.disk_has_multiple_boundary_loops"));
                return false;
            }
            for (const auto n : result.vertices) {
                result.positions.insert(position(mesh.positions[n]));
            }
            if (result.positions.size() != result.vertices.size()) {
                operation_failure =
                    fail(qcodex::localization::message("message.pairs.disk_has_duplicate_spatial_vertices"));
                return false;
            }
            for (const auto &[n, neighbors] : boundary) {
                result.rim.insert(position(mesh.positions[n]));
            }
            for (const auto &[e, count] : edges) {
                const auto key = edge(position(mesh.positions[e.first]), position(mesh.positions[e.second]));
                if (key.first == key.second) {
                    operation_failure =
                        fail(qcodex::localization::message("message.pairs.disk_has_a_collapsed_spatial_edge"));
                    return false;
                }
                result.edges[key] += count;
                if (count == 1) {
                    result.rim_edges.insert(key);
                }
            }
            operation_output = std::move(result);
            return true;
        }
    } // namespace
    bool select_pairs(std::span<const Candidate> candidates,
        std::size_t islands,
        std::size_t expected,
        float normal_sign,
        std::vector<Basis> &operation_output,
        diagnostics::Failure &operation_failure) {
        if (expected > (std::numeric_limits<std::size_t>::max)() / 2 || candidates.size() != expected * 2 ||
            islands != candidates.size()) {
            operation_failure = fail(qcodex::localization::message(
                "message.pairs.expected_the_declared_number_of_complete_paired_cap_bodies"));
            return false;
        }
        std::vector<Disk> disks;
        for (const auto &c : candidates) {
            Disk read_1;
            if (!disk(c, read_1, operation_failure)) {
                return false;
            }
            disks.push_back(std::move(read_1));
        }
        std::map<std::vector<Edge<Position>>, std::vector<std::size_t>> groups;
        for (std::size_t n = 0; n < disks.size(); ++n) {
            groups[{disks[n].rim_edges.begin(), disks[n].rim_edges.end()}].push_back(n);
        }
        if (groups.size() != expected || std::ranges::any_of(groups, [](const auto &row) {
            return row.second.size() != 2;
        })) {
            operation_failure = fail(
                qcodex::localization::message("message.pairs.centre_surfaces_do_not_share_the_declared_exact_rims"));
            return false;
        }
        std::vector<std::pair<std::size_t, std::size_t>> bodies;
        for (const auto &[rim, group] : groups) {
            const auto a = group[0];
            const auto b = group[1];
            if (disks[a].orientation == disks[b].orientation || disks[a].rim != disks[b].rim) {
                operation_failure =
                    fail(qcodex::localization::message("message.pairs.paired_rim_orientations_do_not_oppose"));
                return false;
            }
            const auto front = disks[a].orientation < 0 ? a : b;
            const auto rear = front == a ? b : a;
            std::set<Position> shared, positions = disks[front].positions;
            std::set_intersection(disks[front].positions.begin(),
                disks[front].positions.end(),
                disks[rear].positions.begin(),
                disks[rear].positions.end(),
                std::inserter(shared, shared.end()));
            if (shared != disks[front].rim) {
                operation_failure = fail(
                    qcodex::localization::message("message.pairs.paired_disks_intersect_outside_their_common_rim"));
                return false;
            }
            positions.insert(disks[rear].positions.begin(), disks[rear].positions.end());
            auto edges = disks[front].edges;
            for (const auto &[e, count] : disks[rear].edges) {
                edges[e] += count;
            }
            if (static_cast<std::int64_t>(positions.size()) - static_cast<std::int64_t>(edges.size()) +
                        static_cast<std::int64_t>(
                            candidates[front].triangles.size() + candidates[rear].triangles.size()) !=
                    2 ||
                std::ranges::any_of(edges, [](const auto &e) {
                return e.second != 2;
            })) {
                operation_failure =
                    fail(qcodex::localization::message("message.pairs.paired_disks_do_not_form_a_closed_spatial_body"));
                return false;
            }
            const auto &f = candidates[front].basis;
            const auto &r = candidates[rear].basis;
            const auto fw = mul(f.w, -normal_sign);
            const auto rw = mul(r.w, -normal_sign);
            const auto delta = unit(add(r.anchor, mul(f.anchor, -1)));
            if (!delta) {
                operation_failure = fail(qcodex::localization::message("message.pairs.paired_poles_coincide"));
                return false;
            }
            if (dot(fw, rw) > -0.99f || dot(*delta, fw) < 0.99f || dot(*delta, rw) > -0.99f) {
                operation_failure =
                    fail(qcodex::localization::message("message.pairs.paired_pole_directions_do_not_oppose"));
                return false;
            }
            for (const auto &p : disks[front].rim) {
                V3 point;
                for (std::size_t n = 0; n < 3; ++n) {
                    point[n] = std::bit_cast<float>(p[n]);
                }
                if (dot(add(f.anchor, mul(point, -1)), fw) >= -1e-5f ||
                    dot(add(r.anchor, mul(point, -1)), rw) >= -1e-5f) {
                    operation_failure = fail(
                        qcodex::localization::message("message.pairs.paired_poles_do_not_lie_outside_the_common_rim"));
                    return false;
                }
            }
            bodies.emplace_back(front, rear);
        }
        std::set<Position> all_positions;
        for (const auto &[front, rear] : bodies) {
            auto positions = disks[front].positions;
            positions.insert(disks[rear].positions.begin(), disks[rear].positions.end());
            for (const auto &p : positions) {
                if (!all_positions.insert(p).second) {
                    operation_failure =
                        fail(qcodex::localization::message("message.pairs.distinct_spatial_bodies_intersect"));
                    return false;
                }
            }
        }
        for (std::size_t body = 0; body < bodies.size(); ++body) {
            const auto [front, rear] = bodies[body];
            const auto own = candidates[front].basis.anchor;
            for (std::size_t other = 0; other < bodies.size(); ++other) {
                if (other != body) {
                    const auto anchor = candidates[bodies[other].first].basis.anchor;
                    for (const auto index : {front, rear}) {
                        for (const auto vertex : disks[index].vertices) {
                            const auto p = candidates[index].mesh->positions[vertex];
                            const auto a = add(p, mul(own, -1));
                            const auto b = add(p, mul(anchor, -1));
                            const auto da = dot(a, a);
                            const auto db = dot(b, b);
                            if (!std::isfinite(da) || !std::isfinite(db) ||
                                db - da <= 1e-5f * (std::max)({da, db, 1.0f})) {
                                operation_failure = fail(qcodex::localization::message(
                                    "message.pairs.nearest_anchor_association_is_ambiguous_or_crosses_bodies"));
                                return false;
                            }
                        }
                    }
                }
            }
        }
        std::vector<Basis> result;
        for (const auto &[front, rear] : bodies) {
            result.push_back(candidates[front].basis);
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::materials::geometry
