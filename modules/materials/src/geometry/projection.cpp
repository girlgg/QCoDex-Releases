#include <qcodex/localization/message.hpp>
// Geometry calibration consumes ordinary published model values.
#include "internal.hpp"
#include <algorithm>
#include <bit>
#include <format>
#include <map>
#include <numeric>
#include <set>

namespace qcodex::materials::geometry {
    namespace {
        using Weights = std::array<float, 3>;
        struct CentreHit {
            Basis basis;
            std::vector<std::size_t> support;
        };
        V3 cross(V3 a, V3 b) {
            return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        }
        bool centre_weights(const std::array<asset::Vec2, 3> &uv,
            asset::Vec2 point,
            std::optional<Weights> &operation_output,
            diagnostics::Failure &operation_failure) {
            std::array<std::array<double, 2>, 3> p;
            for (std::size_t n = 0; n < 3; ++n) {
                for (std::size_t axis = 0; axis < 2; ++axis) {
                    p[n][axis] = uv[n][axis];
                }
            }
            const std::array a{p[1][0] - p[0][0], p[1][1] - p[0][1]}, b{p[2][0] - p[0][0], p[2][1] - p[0][1]},
                c{double(point[0]) - p[0][0], double(point[1]) - p[0][1]};
            const auto determinant = a[0] * b[1] - a[1] * b[0];
            if (std::abs(determinant) <= 1e-12) {
                if (determinant != 0) {
                    const auto w1 = (c[0] * b[1] - c[1] * b[0]) / determinant;
                    const auto w2 = (a[0] * c[1] - a[1] * c[0]) / determinant;
                    if (1.0 - w1 - w2 >= -1e-8 && w1 >= -1e-8 && w2 >= -1e-8) {
                        operation_failure = diagnostics::Failure{"preview_basis_unavailable",
                            qcodex::localization::message(
                                "message.projection.near_degenerate_uv_triangle_covers_the_centre")};
                        return false;
                    }
                }
                for (std::size_t edge = 0; edge < 3; ++edge) {
                    const auto &start = p[edge];
                    const auto &end = p[(edge + 1) % 3];
                    const std::array d{end[0] - start[0], end[1] - start[1]};
                    const auto length2 = d[0] * d[0] + d[1] * d[1];
                    const auto t = length2 > 0
                        ? std::clamp(
                              ((double(point[0]) - start[0]) * d[0] + (double(point[1]) - start[1]) * d[1]) / length2,
                              0.0,
                              1.0)
                        : 0.0;
                    const auto x = start[0] + t * d[0] - double(point[0]);
                    const auto y = start[1] + t * d[1] - double(point[1]);
                    if (x * x + y * y <= 1e-16) {
                        operation_failure = diagnostics::Failure{"preview_basis_unavailable",
                            qcodex::localization::message(
                                "message.projection.degenerate_uv_triangle_covers_the_centre")};
                        return false;
                    }
                }
                operation_output = std::optional<Weights>{};
                return true;
            }
            const auto w1 = (c[0] * b[1] - c[1] * b[0]) / determinant;
            const auto w2 = (a[0] * c[1] - a[1] * c[0]) / determinant;
            std::array weights{1.0 - w1 - w2, w1, w2};
            if (std::ranges::any_of(weights, [](double v) {
                return v < -1e-8;
            })) {
                operation_output = std::optional<Weights>{};
                return true;
            }
            double sum = 0;
            for (auto &w : weights) {
                w = (std::max)(w, 0.0);
                sum += w;
            }
            Weights out;
            for (std::size_t n = 0; n < 3; ++n) {
                out[n] = static_cast<float>(weights[n] / sum);
            }
            operation_output = std::move(out);
            return true;
        }
        bool same_basis(const Basis &a, const Basis &b) {
            for (std::size_t n = 0; n < 3; ++n) {
                if (std::abs(a.anchor[n] - b.anchor[n]) >
                    1e-5f + 1e-6f * (std::max)(std::abs(a.anchor[n]), std::abs(b.anchor[n]))) {
                    return false;
                }
            }
            return dot(a.u, b.u) >= 1.0f - 1e-6f && dot(a.v, b.v) >= 1.0f - 1e-6f && dot(a.w, b.w) >= 1.0f - 1e-6f;
        }
        std::size_t root(std::vector<std::size_t> &parents, std::size_t n) {
            while (parents[n] != n) {
                parents[n] = parents[parents[n]];
                n = parents[n];
            }
            return n;
        }
        bool validate(const material::PreviewBasisInput &input, diagnostics::Failure &operation_failure) {
            if (input.outputs.empty() ||
                !std::ranges::all_of(input.point,
                    [](float v) {
                return std::isfinite(v);
            }) ||
                !std::ranges::all_of(input.axis_signs, [](float v) {
                return v == 1 || v == -1;
            })) {
                operation_failure = diagnostics::Failure{"invalid_material_adaptation",
                    qcodex::localization::message("message.projection.invalid_preview_basis_query_or_output_schema")};
                return false;
            }
            std::set<std::string> names;
            for (const auto &f : input.outputs) {
                for (const auto *name : {&f.anchor, &f.axis_u, &f.axis_v, &f.axis_w}) {
                    if (name->empty() || !names.insert(*name).second) {
                        operation_failure = diagnostics::Failure{"invalid_material_adaptation",
                            qcodex::localization::message("message.projection.empty_or_repeated_preview_basis_field")};
                        return false;
                    }
                }
            }

            return true;
        }
        bool initialize(const asset::ModelGeometry *model,
            std::span<const asset::ModelMaterialBinding> slots,
            std::uint32_t material_index,
            material::InstanceDesc &instance,
            const material::PreviewBasisInput &input,
            diagnostics::Failure &operation_failure) {
            std::vector<Candidate> candidates;
            std::size_t islands = 0;
            std::vector<localization::Text> unavailable;
            if (model) {
                for (const auto &mesh : model->meshes) {
                    if (mesh.material_slot >= slots.size() || slots[mesh.material_slot].material != material_index) {
                        continue;
                    }
                    if (!mesh.validate(operation_failure)) {
                        return false;
                    }

                    if (!mesh.primary_uvs() || !mesh.normals || !mesh.tangents) {
                        unavailable.push_back(
                            qcodex::localization::message("message.projection.mesh_lacks_uv_normal_or_tangent_inputs"));
                        continue;
                    }
                    const auto &uvs = *mesh.primary_uvs();
                    const auto &normals = *mesh.normals;
                    const auto &tangents = *mesh.tangents;
                    std::vector<std::size_t> parents(mesh.positions.size());
                    std::iota(parents.begin(), parents.end(), std::size_t{0});
                    for (const auto &triangle : mesh.faces()) {
                        for (std::size_t n = 1; n < 3; ++n) {
                            const auto a = root(parents, triangle[0]);
                            const auto b = root(parents, triangle[n]);
                            parents[b] = a;
                        }
                    }
                    std::map<std::size_t, std::vector<std::array<std::uint32_t, 3>>> components;
                    for (const auto &triangle : mesh.faces()) {
                        components[root(parents, triangle[0])].push_back(triangle);
                    }
                    islands += components.size();
                    std::map<std::size_t, std::vector<CentreHit>> centers;
                    for (const auto &triangle : mesh.faces()) {
                        const std::array<std::size_t, 3> indices{triangle[0], triangle[1], triangle[2]};
                        std::optional<Weights> weights;
                        std::optional<Weights> found_value;
                        if (diagnostics::Failure found_failure;
                            !centre_weights({uvs[indices[0]], uvs[indices[1]], uvs[indices[2]]},
                                input.point,
                                found_value,
                                found_failure)) {
                            if (found_failure.code != "preview_basis_unavailable") {
                                operation_failure = found_failure;
                                return false;
                            }
                            unavailable.push_back(found_failure.message);
                            continue;
                        }
                        weights = std::move(found_value);
                        if (!weights) {
                            continue;
                        }
                        const auto interpolate = [&](const std::array<V3, 3> &values) {
                            V3 out{};
                            for (std::size_t axis = 0; axis < 3; ++axis) {
                                for (std::size_t n = 0; n < 3; ++n) {
                                    out[axis] += values[n][axis] * (*weights)[n];
                                }
                            }
                            return out;
                        };
                        const std::array signs{
                            tangents[indices[0]][3], tangents[indices[1]][3], tangents[indices[2]][3]};
                        if (std::ranges::any_of(signs, [&](float v) {
                            return v == 0 || std::signbit(v) != std::signbit(signs[0]);
                        })) {
                            unavailable.push_back(qcodex::localization::message(
                                "message.projection.uv_centre_triangle_has_inconsistent_tangent_handedness"));
                            continue;
                        }
                        const auto normal =
                            interpolate({normals[indices[0]], normals[indices[1]], normals[indices[2]]});
                        std::array<V3, 3> tangent_values;
                        for (std::size_t n = 0; n < 3; ++n) {
                            const auto &t = tangents[indices[n]];
                            tangent_values[n] = {t[0], t[1], t[2]};
                        }
                        const auto tangent = interpolate(tangent_values);
                        const auto n = unit(normal);
                        if (!n) {
                            unavailable.push_back(qcodex::localization::message(
                                "message.projection.uv_centre_interpolated_normal_is_degenerate"));
                            continue;
                        }
                        const auto u = unit(add(tangent, mul(*n, -dot(*n, tangent))));
                        if (!u) {
                            unavailable.push_back(qcodex::localization::message(
                                "message.projection.uv_centre_projected_tangent_is_degenerate"));
                            continue;
                        }
                        const auto bitangent = unit(mul(cross(*n, *u), signs[0] < 0 ? -1.0f : 1.0f));
                        if (!bitangent) {
                            unavailable.push_back(
                                qcodex::localization::message("message.projection.uv_centre_bitangent_is_degenerate"));
                            continue;
                        }
                        Basis basis{
                            interpolate(
                                {mesh.positions[indices[0]], mesh.positions[indices[1]], mesh.positions[indices[2]]}),
                            mul(*u, input.axis_signs[0]),
                            mul(*bitangent, input.axis_signs[1]),
                            mul(*n, input.axis_signs[2])};
                        if (!std::ranges::all_of(basis.anchor, [](float v) {
                            return std::isfinite(v);
                        })) {
                            unavailable.push_back(qcodex::localization::message(
                                "message.projection.uv_centre_interpolated_anchor_is_non_finite"));
                            continue;
                        }
                        std::vector<std::size_t> support;
                        for (std::size_t i = 0; i < 3; ++i) {
                            if ((*weights)[i] > 1e-8f) {
                                support.push_back(indices[i]);
                            }
                        }
                        std::sort(support.begin(), support.end());
                        centers[root(parents, indices[0])].push_back({basis, std::move(support)});
                    }
                    for (auto &[component, hits] : centers) {
                        if ((hits.size() > 1 &&
                                std::ranges::any_of(hits,
                                    [](const auto &h) {
                            return h.support.size() == 3;
                        })) ||
                            std::ranges::any_of(hits.begin() + 1, hits.end(), [&](const auto &h) {
                            return h.support != hits[0].support || !same_basis(hits[0].basis, h.basis);
                        })) {
                            unavailable.push_back(qcodex::localization::message(
                                "message.projection.multiple_distinct_surfaces_cover_a_uv_centre"));
                            continue;
                        }
                        auto triangles = std::move(components.find(component)->second);
                        components.erase(component);
                        candidates.push_back({hits.front().basis, &mesh, std::move(triangles)});
                    }
                }
            }
            const auto source_count = candidates.size();
            std::vector<Basis> bases;
            localization::Text selection_note;
            if (source_count > input.outputs.size() && input.paired_caps) {
                std::vector<Basis> paired_value;
                diagnostics::Failure paired_failure;
                const bool paired = select_pairs(
                    candidates, islands, input.outputs.size(), input.axis_signs[2], paired_value, paired_failure);
                if (paired) {
                    bases = std::move(paired_value);
                    selection_note = localization::message(
                        "message.projection.distinct_poles_form_validated_closed_paired_cap_bodies_the_negative_tangent_handedness_negative",
                        {source_count});
                } else {
                    if (paired_failure.code != "preview_basis_unavailable") {
                        operation_failure = paired_failure;
                        return false;
                    }
                    unavailable.push_back(paired_failure.message);
                    for (const auto &c : candidates) {
                        bases.push_back(c.basis);
                    }
                }

            } else {
                for (const auto &c : candidates) {
                    bases.push_back(c.basis);
                }
            }
            const auto count = bases.size();
            std::optional<std::size_t> order_axis;
            if (count > 1) {
                const auto span = [&](std::size_t axis) {
                    float low = bases.front().anchor[axis], high = low;
                    for (const auto &b : bases) {
                        low = std::fmin(low, b.anchor[axis]);
                        high = std::fmax(high, b.anchor[axis]);
                    }
                    return high - low;
                };
                std::size_t axis = 0;
                for (std::size_t candidate = 1; candidate < 3; ++candidate) {
                    if (span(candidate) > span(axis)) {
                        axis = candidate;
                    }
                }
                if (span(axis) <= 1e-5f) {
                    unavailable.push_back(
                        qcodex::localization::message("message.projection.uv_query_anchors_are_coincident"));
                } else {
                    const auto total_key = [](float v) {
                        const auto bits = std::bit_cast<std::uint32_t>(v);
                        return bits & 0x80000000u ? ~bits : bits | 0x80000000u;
                    };
                    std::stable_sort(bases.begin(), bases.end(), [&](const auto &a, const auto &b) {
                        return total_key(a.anchor[axis]) < total_key(b.anchor[axis]);
                    });
                    order_axis = axis;
                }
            }
            localization::Text note;
            if ((count == input.outputs.size() || (count == 1 && input.duplicate_single)) && unavailable.empty()) {
                for (std::size_t i = 0; i < input.outputs.size(); ++i) {
                    const auto &f = input.outputs[i];
                    const auto &b = bases[(std::min)(i, count - 1)];
                    for (const auto &[name, value] : std::array<std::pair<const std::string *, V3>, 4>{
                             {{&f.anchor, b.anchor}, {&f.axis_u, b.u}, {&f.axis_v, b.v}, {&f.axis_w, b.w}}}) {
                        instance.params[*name] = std::vector<float>(value.begin(), value.end());
                    }
                }
                const auto axis = order_axis ? std::format("Some({})", *order_axis) : std::string{"None"};
                note = qcodex::localization::message(
                    "message.projection.preview_bases_uv_query_surfaces_position_and_axes_are_barycentric_interpolants_of_published",
                    {count, selection_note, axis, input.note});
            } else {
                localization::Text reason;
                for (const auto &e : unavailable) {
                    if (!reason.empty()) {
                        reason += "; ";
                    }
                    reason += e;
                }
                if (reason.empty()) {
                    reason = qcodex::localization::message("message.projection.query_coverage_is_absent_or_ambiguous");
                }
                note = qcodex::localization::message(
                    "message.projection.preview_bases_unavailable_uv_query_surfaces_for_outputs",
                    {count, input.outputs.size(), reason, input.note});
            }
            if (instance.matched) {
                instance.matched->notes.push_back(std::move(note));
            }

            return true;
        }
    } // namespace
} // namespace qcodex::materials::geometry
namespace qcodex::materials {
    bool apply_preview_geometry(const asset::ModelGeometry *model,
        std::span<const asset::ModelMaterialBinding> slots,
        std::uint32_t material_index,
        material::InstanceDesc &instance,
        diagnostics::Failure &operation_failure) {
        for (const auto &input : instance.preview_geometry) {
            if (!geometry::validate(input, operation_failure)) {
                return false;
            }

            if (!geometry::initialize(model, slots, material_index, instance, input, operation_failure)) {
                return false;
            }
        }

        return true;
    }
} // namespace qcodex::materials
