#include <qcodex/materials/binding_layout.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/materials/pass_planner.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace qcodex::materials {
    namespace {
        using namespace render;
        using ResourceMap = std::map<std::string, std::string>;
        diagnostics::Failure fail(localization::Text detail) {
            return {"invalid_content", qcodex::localization::message("message.pass-planner.material_scene", {detail})};
        }
        template<class T> void bytes(std::vector<std::byte> &out, const T &value) {
            const auto view = std::as_bytes(std::span(&value, 1));
            out.insert(out.end(), view.begin(), view.end());
        }
        bool divide(std::uint64_t value,
            std::uint32_t by,
            std::uint32_t &operation_output,
            diagnostics::Failure &operation_failure) {
            if (!by || value > std::uint64_t(UINT32_MAX) * by) {
                operation_failure =
                    fail(qcodex::localization::message("message.pass-planner.invalid_preparation_extent_or_workgroup"));
                return false;
            }
            operation_output = static_cast<std::uint32_t>(value / by + (value % by != 0));
            return true;
        }
        bool grid(VkExtent2D viewport,
            std::array<std::uint32_t, 2> ratio,
            VkExtent2D &operation_output,
            diagnostics::Failure &operation_failure) {
            if (!ratio[0] || !ratio[1]) {
                operation_failure =
                    fail(qcodex::localization::message("message.pass-planner.empty_preparation_grid_ratio"));
                return false;
            }
            std::uint32_t read_1;
            if (!divide(std::uint64_t(viewport.width) * ratio[0], ratio[1], read_1, operation_failure)) {
                return false;
            }
            std::uint32_t read_2;
            if (!divide(std::uint64_t(viewport.height) * ratio[0], ratio[1], read_2, operation_failure)) {
                return false;
            }
            operation_output = VkExtent2D{read_1, read_2};
            return true;
        }
        bool format(PreparationFormat f, VkFormat &operation_output, diagnostics::Failure &operation_failure) {
            switch (f) {
            case PreparationFormat::rgba8_unorm: {
                operation_output = VK_FORMAT_R8G8B8A8_UNORM;
                return true;
            }
            case PreparationFormat::r32_float: {
                operation_output = VK_FORMAT_R32_SFLOAT;
                return true;
            }
            case PreparationFormat::rgba32_float: {
                operation_output = VK_FORMAT_R32G32B32A32_SFLOAT;
                return true;
            }
            }
            operation_failure = fail(qcodex::localization::message("message.pass-planner.unknown_preparation_format"));
            return false;
        }
        bool format(AccumulationFormat f, VkFormat &operation_output, diagnostics::Failure &operation_failure) {
            switch (f) {
            case AccumulationFormat::rg11b10_ufloat: {
                operation_output = VK_FORMAT_B10G11R11_UFLOAT_PACK32;
                return true;
            }
            case AccumulationFormat::rgba16_float: {
                operation_output = VK_FORMAT_R16G16B16A16_SFLOAT;
                return true;
            }
            case AccumulationFormat::rgba8_unorm: {
                operation_output = VK_FORMAT_R8G8B8A8_UNORM;
                return true;
            }
            case AccumulationFormat::rg8_unorm: {
                operation_output = VK_FORMAT_R8G8_UNORM;
                return true;
            }
            }
            operation_failure = fail(qcodex::localization::message("message.pass-planner.unknown_accumulation_format"));
            return false;
        }
        void merge(std::vector<PassBinding> &into, const std::vector<PassBinding> &extra) {
            for (const auto &b : extra) {
                const auto i = std::ranges::find_if(into, [&](const auto &a) {
                    return a.group == b.group && a.binding == b.binding;
                });
                if (i == into.end()) {
                    into.push_back(b);
                } else {
                    *i = b;
                }
            }
        }
        std::vector<std::uint32_t> activity_keys(const SceneMaterial &m) {
            std::vector<std::uint32_t> keys;
            for (const auto &mesh : m.meshes) {
                if (mesh.activity_key && std::ranges::find(keys, *mesh.activity_key) == keys.end()) {
                    keys.push_back(*mesh.activity_key);
                }
            }
            return keys;
        }
        bool visible(const SceneMaterial &m) {
            return std::ranges::any_of(m.meshes, [](const auto &mesh) {
                return mesh.visible;
            });
        }
        bool independent(const Instance &i) {
            const auto depth = i.state.depth_stencil
                ? (!i.state.depth_stencil->depth_test          ? material::DepthMode::disabled
                          : i.state.depth_stencil->depth_write ? material::DepthMode::read_write
                                                               : material::DepthMode::read_only)
                : i.state.depth;
            return (i.state.alpha == AlphaMode::opaque || i.state.alpha == AlphaMode::cutout) &&
                i.state.blend == BlendEquation::disabled && depth == material::DepthMode::read_write;
        }
        PassSource source(
            const Instance &i, const std::string &phase, VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_4_BIT) {
            const auto &selected = i.program->phase(phase);
            const auto &accumulation = i.program->execution.accumulation;
            if (accumulation && accumulation->resolve.frame_sampled_targets &&
                (phase == accumulation->resolve.pass.phase ||
                    (accumulation->preparation && accumulation->preparation->resolve_compute &&
                        phase == accumulation->preparation->resolve_compute->phase))) {
                const auto sample_count = std::to_string(static_cast<std::uint32_t>(samples));
                return {i.program->execution.id + "/" + phase + "/samples" + sample_count,
                    std::make_shared<const std::string>(
                        "#define QCODEX_ACCUMULATION_SAMPLES " + sample_count + "\n" + selected.source.text)};
            }
            return {i.program->execution.id + "/" + phase,
                std::shared_ptr<const std::string>(i.program, &selected.source.text)};
        }
        bool same_source(const Instance &a, const Instance &b, const std::string &phase) {
            const auto &first = a.program->phase(phase);
            const auto &second = b.program->phase(phase);
            return first.source.text == second.source.text;
        }
        bool uniform_size(const std::optional<std::uint64_t> &size,
            const std::optional<std::vector<std::byte>> &data,
            diagnostics::Failure &operation_failure) {
            if (size != (data ? std::optional<std::uint64_t>(data->size()) : std::nullopt)) {
                operation_failure =
                    fail(qcodex::localization::message("message.pass-planner.phase_uniform_bytes_and_schema_disagree"));
                return false;
            }

            return true;
        }
        bool material_binding(const BoundMaterial &b,
            std::uint32_t index,
            const PassBinding *&operation_output,
            diagnostics::Failure &operation_failure) {
            const auto i = std::ranges::find_if(b.bindings, [&](const auto &r) {
                return r.group == 1 && r.binding == index;
            });
            if (i == b.bindings.end()) {
                operation_failure =
                    fail(qcodex::localization::message("message.pass-planner.resolve_material_binding_missing"));
                return false;
            }
            operation_output = &*i;
            return true;
        }
        bool same_resolve_texture(const TextureObservation &a, const TextureObservation &b) {
            if (a.dimension != b.dimension || a.full_view != b.full_view || a.availability != b.availability ||
                a.logical_ratio != b.logical_ratio || a.resident != b.resident) {
                return false;
            }
            return a.resource == b.resource ||
                (a.resident && !a.immutable_upload_key.empty() && !b.immutable_upload_key.empty() &&
                    a.immutable_upload_key == b.immutable_upload_key);
        }
        bool input_binding(const Instance &i,
            std::uint32_t index,
            const Binding *&operation_output,
            diagnostics::Failure &operation_failure) {
            const auto b = std::ranges::find_if(i.bindings, [&](const auto &b) {
                return b.binding == index;
            });
            if (b == i.bindings.end()) {
                operation_failure =
                    fail(qcodex::localization::message("message.pass-planner.resolve_input_binding_missing"));
                return false;
            }
            operation_output = &*b;
            return true;
        }
    } // namespace
    struct MaterialPassPlanner::Impl {
        struct Prepared {
            VkExtent2D grid{};
            ResourceMap resources;
            std::string extent;
            std::optional<std::string> uniform;
        };
        struct Group {
            std::size_t owner = 0;
            std::vector<std::size_t> writers, contributors;
            Prepared prepared;
            std::vector<std::string> targets;
            std::vector<PassColor> initial_targets;
            std::vector<PassBinding> resolve;
        };
        PassPlan plan;
        ProcessingContext context;
        std::vector<SceneMaterial> materials;
        std::stop_token cancel;
        std::vector<ProcessingGroup> descriptions;
        std::vector<Group> groups;
        std::map<std::uint64_t, Prepared> inputs;
        bool inputs_appended = false, opaque_appended = false, additive_appended = false, taken = false;
        bool check(diagnostics::Failure &operation_failure) const {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (taken) {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.pass-planner.scene_plan_has_been_transferred")));
            }
            return true;
        }
        bool resource(PassResource r, diagnostics::Failure &operation_failure) {
            if (r.id.empty() || std::ranges::any_of(plan.resources, [&](const auto &a) {
                return a.id == r.id;
            })) {
                operation_failure =
                    fail(qcodex::localization::message("message.pass-planner.duplicate_empty_resource_id", {r.id}));
                return false;
            }
            plan.resources.push_back(std::move(r));

            return true;
        }
        bool image(
            const std::string &id, const PassImage *&operation_output, diagnostics::Failure &operation_failure) const {
            const auto i = std::ranges::find_if(plan.resources, [&](const auto &r) {
                return r.id == id;
            });
            if (i == plan.resources.end() || !std::holds_alternative<PassImage>(i->value())) {
                operation_failure = fail(qcodex::localization::message("message.pass-planner.missing_image", {id}));
                return false;
            }
            operation_output = &std::get<PassImage>(i->value());
            return true;
        }
        bool uniform(std::string id, std::vector<std::byte> data, diagnostics::Failure &operation_failure) {
            return resource(
                {std::move(id), PassBuffer{data.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, std::move(data)}, true},
                operation_failure);
        }
        bool prepare(const std::string &prefix,
            std::array<std::uint32_t, 2> ratio,
            const std::vector<PreparationResource> &resources,
            const std::optional<std::vector<std::byte>> &params,
            bool metadata,
            Prepared &operation_output,
            diagnostics::Failure &operation_failure,
            const std::vector<TextureObservation> &resolve_views = {}) {
            Prepared p;
            VkExtent2D read_1;
            if (!grid(context.viewport, ratio, read_1, operation_failure)) {
                return false;
            }
            p.grid = std::move(read_1);
            p.extent = prefix + "/extent";
            std::vector<std::byte> extent;
            bytes(extent, std::array<std::uint32_t, 4>{context.viewport.width, context.viewport.height, 0, 0});
            bytes(extent, std::array<std::uint32_t, 4>{p.grid.width, p.grid.height, 0, 0});
            for (const auto &r : resources) {
                if (!check(operation_failure)) {
                    return false;
                }

                const auto id = prefix + "/resource/" + r.id;
                if (!p.resources.emplace(r.id, id).second) {
                    operation_failure =
                        fail(qcodex::localization::message("message.pass-planner.duplicate_preparation_resource"));
                    return false;
                }
                if (r.kind == PreparationKind::buffer) {
                    const auto pixels = std::uint64_t(p.grid.width) * p.grid.height;
                    if (!r.bytes_per_grid_pixel || r.bytes_per_grid_pixel % 4 ||
                        pixels > UINT64_MAX / r.bytes_per_grid_pixel) {
                        operation_failure = fail(
                            qcodex::localization::message("message.pass-planner.invalid_preparation_buffer_shape"));
                        return false;
                    }
                    if (!resource({id,
                                      PassBuffer{pixels * r.bytes_per_grid_pixel,
                                          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                          {},
                                          false}},
                            operation_failure)) {
                        return false;
                    }

                } else if (r.kind == PreparationKind::sampler) {
                    VkSamplerCreateInfo read_3;
                    if (!sampler_description(r.sampler, read_3, operation_failure)) {
                        return false;
                    }
                    if (!resource({id, std::move(read_3)}, operation_failure)) {
                        return false;
                    }

                } else {
                    VkFormat read_2;
                    if (!format(r.format, read_2, operation_failure)) {
                        return false;
                    }
                    vulkan::ImageDescription d{p.grid,
                        std::move(read_2),
                        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                            VK_IMAGE_USAGE_TRANSFER_DST_BIT};
                    if (r.kind == PreparationKind::texture2d_multisampled) {
                        d.samples = context.samples;
                        d.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
                    }
                    if (r.kind == PreparationKind::texture3d) {
                        d.type = VK_IMAGE_TYPE_3D;
                        d.depth = r.depth;
                    }
                    if (r.kind == PreparationKind::texture2d_array) {
                        d.array_layers = r.layers;
                        d.array_view = true;
                    }
                    if (!d.depth || !d.array_layers) {
                        operation_failure = fail(
                            qcodex::localization::message("message.pass-planner.empty_preparation_image_depth_layers"));
                        return false;
                    }
                    if (!resource({id, PassImage{d, {}}}, operation_failure)) {
                        return false;
                    }

                    if (metadata) {
                        bytes(extent,
                            std::array<std::uint32_t, 4>{p.grid.width,
                                p.grid.height,
                                d.type == VK_IMAGE_TYPE_3D ? d.depth : d.array_layers,
                                d.mip_levels});
                    }
                }
            }
            if (metadata) {
                for (const auto &v : resolve_views) {
                    bytes(extent, v.full_view);
                }
            }
            if (!uniform(p.extent, std::move(extent), operation_failure)) {
                return false;
            }

            if (params) {
                p.uniform = prefix + "/uniform";
                if (!uniform(*p.uniform, *params, operation_failure)) {
                    return false;
                }
            }
            operation_output = std::move(p);
            return true;
        }
        bool phase_bindings(const Prepared &p,
            const std::vector<PreparationBinding> &resources,
            std::vector<PassBinding> &operation_output,
            diagnostics::Failure &operation_failure) const {
            auto result = context.frame_bindings;
            merge(result, {{3, 0, p.extent}});
            if (p.uniform) {
                merge(result, {{3, 1, *p.uniform}});
            }
            for (const auto &b : resources) {
                const auto i = p.resources.find(b.resource);
                if (i == p.resources.end()) {
                    operation_failure = fail(qcodex::localization::message(
                        "message.pass-planner.phase_refers_to_undeclared_preparation_resource"));
                    return false;
                }
                merge(result, {{3, b.binding, i->second}});
            }
            operation_output = std::move(result);
            return true;
        }
        bool compute(const std::string &name,
            const Instance &i,
            const Prepared &p,
            const ComputePhase &phase,
            diagnostics::Failure &operation_failure,
            const std::vector<PassBinding> &extra = {}) {
            if (std::ranges::any_of(phase.workgroup, [](auto n) {
                return n == 0;
            })) {
                operation_failure = fail(qcodex::localization::message("message.pass-planner.empty_compute_workgroup"));
                return false;
            }
            std::vector<PassBinding> bindings;
            if (!phase_bindings(p, phase.bindings, bindings, operation_failure)) {
                return false;
            }
            merge(bindings, extra);
            std::uint32_t read_1;
            if (!divide(p.grid.width, phase.workgroup[0], read_1, operation_failure)) {
                return false;
            }
            std::uint32_t read_2;
            if (!divide(p.grid.height, phase.workgroup[1], read_2, operation_failure)) {
                return false;
            }
            plan.passes.push_back({name,
                PassCompute{
                    source(i, phase.phase, context.samples), phase.entry, {read_1, read_2, 1}, std::move(bindings)}});

            return true;
        }
        bool resolve_views(const SceneMaterial &m,
            std::vector<TextureObservation> &operation_output,
            diagnostics::Failure &operation_failure) const {
            std::vector<TextureObservation> result;
            for (const auto &r : m.instance->program->execution.accumulation->resolve.resources) {
                if (r.material_binding) {
                    const auto kind = r.resource.kind;
                    if (kind == MaterialResourceKind::sampler) {
                        continue;
                    }
                    const auto &t = m.bound.textures.at(*r.material_binding);
                    if (!t.resident || t.logical_ratio != std::array<float, 2>{1, 1}) {
                        operation_failure = fail(qcodex::localization::message(
                            "message.pass-planner.direct_resolve_texture_must_be_resident_and_unpadded"));
                        return false;
                    }
                    result.push_back(t);
                }
            }
            operation_output = std::move(result);
            return true;
        }
        bool same_group(const SceneMaterial &a,
            const SceneMaterial &b,
            bool &operation_output,
            diagnostics::Failure &operation_failure) const {
            const auto &ai = *a.instance;
            const auto &bi = *b.instance;
            auto ad = *ai.program->execution.accumulation;
            auto bd = *bi.program->execution.accumulation;
            // The geometry entry and main material belong to each writer. Shared
            // resources and all independent compute/fullscreen sources must agree.
            ad.fragment.clear();
            bd.fragment.clear();
            if (ad.preparation) {
                ad.preparation->geometry.fragment.clear();
            }
            if (bd.preparation) {
                bd.preparation->geometry.fragment.clear();
            }
            /** @brief 只归一共享合同比较副本的主材质局部索引，保留 optional 与数组长度。
             * @note phase 资源槽仍须相同；实际值、纹理视图和可用性在下文沿各自原索引核验。
             */
            const auto normalize_local_bindings = [](AccumulationProgram &descriptor) {
                for (auto &resource : descriptor.resolve.resources) {
                    if (resource.material_binding) {
                        *resource.material_binding = 0u;
                    }
                    std::ranges::fill(resource.texture_availability, 0u);
                }
            };
            normalize_local_bindings(ad);
            normalize_local_bindings(bd);
            if (ad != bd ||
                ai.program->instance_schema.accumulation_mode != bi.program->instance_schema.accumulation_mode ||
                ai.resolve_uniform != bi.resolve_uniform || ai.preparation_uniform != bi.preparation_uniform ||
                !same_source(ai, bi, "resolve")) {
                operation_output = bool(false);
                return true;
            }
            if (ad.path_screen && !same_source(ai, bi, "path_publish")) {
                operation_output = false;
                return true;
            }
            if (ad.preparation) {
                const auto &p = *ad.preparation;
                for (const auto &phase : {p.clear.phase, p.prefix.phase}) {
                    if (!phase.empty() && !same_source(ai, bi, phase)) {
                        operation_output = bool(false);
                        return true;
                    }
                }
                if (p.background && !same_source(ai, bi, p.background->phase)) {
                    operation_output = bool(false);
                    return true;
                }
                if (p.surface_inputs && !same_source(ai, bi, p.surface_inputs->phase)) {
                    operation_output = bool(false);
                    return true;
                }
                if (p.resolve_compute && !same_source(ai, bi, p.resolve_compute->phase)) {
                    operation_output = bool(false);
                    return true;
                }
            }
            const auto &first_resources = ai.program->execution.accumulation->resolve.resources;
            const auto &second_resources = bi.program->execution.accumulation->resolve.resources;
            for (std::size_t resource_index = 0; resource_index < first_resources.size(); ++resource_index) {
                const auto &r = first_resources[resource_index];
                const auto &paired = second_resources[resource_index];
                bool condition_read_3 = static_cast<bool>(r.material_binding);
                if (condition_read_3) {
                    const Binding *read_1;
                    if (!input_binding(ai, *r.material_binding, read_1, operation_failure)) {
                        return false;
                    }
                    const Binding *read_2;
                    if (!input_binding(bi, *paired.material_binding, read_2, operation_failure)) {
                        return false;
                    }
                    condition_read_3 = static_cast<bool>(read_1->value != read_2->value);
                    if (condition_read_3) {
                        const auto *first = std::get_if<TextureInput>(&read_1->value);
                        const auto *second = std::get_if<TextureInput>(&read_2->value);
                        if (first && second && first->texture && second->texture && first->view == second->view &&
                            first->dimension == second->dimension && first->fallback == second->fallback &&
                            same_resolve_texture(a.bound.textures.at(*r.material_binding),
                                b.bound.textures.at(*paired.material_binding))) {
                            condition_read_3 = false;
                        }
                    }
                }
                if (condition_read_3) {
                    operation_output = bool(false);
                    return true;
                }

                for (std::size_t index = 0; index < r.texture_availability.size(); ++index) {
                    const auto first_binding = r.texture_availability[index];
                    const auto second_binding = paired.texture_availability[index];
                    if (a.bound.textures.at(first_binding).availability !=
                        b.bound.textures.at(second_binding).availability) {
                        operation_output = bool(false);
                        return true;
                    }
                }
            }
            std::vector<TextureObservation> read_4;
            if (!resolve_views(a, read_4, operation_failure)) {
                return false;
            }
            std::vector<TextureObservation> read_5;
            if (!resolve_views(b, read_5, operation_failure)) {
                return false;
            }
            operation_output = std::ranges::equal(read_4, read_5, same_resolve_texture);
            return true;
        }
        bool validate_contribution(
            const SceneMaterial &m, const Group *group, diagnostics::Failure &operation_failure) const {
            const auto &i = *m.instance;
            const auto &c = *i.program->execution.contribution;
            std::set<std::uint32_t> locations(c.output_locations.begin(), c.output_locations.end()), bindings;
            std::set<std::string> names;
            if (c.group.empty() || c.vertex.empty() || c.fragment.empty() || c.targets.empty() ||
                c.targets.size() > 4 || !c.grid_scale[0] || !c.grid_scale[1] || locations.empty() ||
                locations.size() != c.output_locations.size() || *locations.rbegin() >= c.targets.size()) {
                operation_failure =
                    fail(qcodex::localization::message("message.pass-planner.invalid_contributor_descriptor"));
                return false;
            }
            for (const auto &b : c.buffers) {
                if (b.binding.binding < 2 || !bindings.insert(b.binding.binding).second ||
                    !names.insert(b.binding.resource).second || b.binding.resource.empty() || !b.bytes_per_grid_pixel ||
                    b.bytes_per_grid_pixel % 4 ||
                    (b.binding.access != PreparationAccess::storage_buffer_readonly &&
                        b.binding.access != PreparationAccess::storage_buffer_readwrite)) {
                    operation_failure = fail(
                        qcodex::localization::message("message.pass-planner.invalid_contributor_buffer_requirement"));
                    return false;
                }
            }
            if (!group) {
                return true;
            }
            const auto &owner = *materials[group->owner].instance;
            const auto &a = *owner.program->execution.accumulation;
            if (owner.program->instance_schema.accumulation_mode != AccumulationMode::opaque_processing ||
                a.targets != c.targets || !a.preparation) {
                operation_failure = fail(qcodex::localization::message(
                    "message.pass-planner.contributor_owner_mode_targets_preparation_disagree"));
                return false;
            }
            const auto &p = *a.preparation;
            if (p.grid_scale != c.grid_scale) {
                operation_failure =
                    fail(qcodex::localization::message("message.pass-planner.contributor_grid_differs_from_owner"));
                return false;
            }
            if (i.program->contribution_uniform) {
                const auto layout = owner.program->layouts.find("PreparationParams");
                if (layout == owner.program->layouts.end() || layout->second != *i.program->contribution_uniform) {
                    operation_failure = fail(qcodex::localization::message(
                        "message.pass-planner.contributor_uniform_field_schema_differs_from_owner"));
                    return false;
                }
            }
            for (const auto &b : c.buffers) {
                const auto r = std::ranges::find_if(p.resources, [&](const auto &r) {
                    return r.id == b.binding.resource;
                });
                if (r == p.resources.end() || r->kind != PreparationKind::buffer ||
                    r->bytes_per_grid_pixel != b.bytes_per_grid_pixel ||
                    std::ranges::find(p.accumulation_bindings, b.binding) == p.accumulation_bindings.end()) {
                    operation_failure = fail(qcodex::localization::message(
                        "message.pass-planner.contributor_buffer_shape_binding_access_differs_from_owner"));
                    return false;
                }
            }

            return true;
        }
        bool initialize(diagnostics::Failure &operation_failure) {
            if (!check(operation_failure)) {
                return false;
            }

            if (!context.viewport.width || !context.viewport.height) {
                operation_failure = fail(qcodex::localization::message("message.pass-planner.empty_viewport"));
                return false;
            }
            std::set<std::uint64_t> ids;
            std::map<std::string, std::size_t> by_group;
            for (std::size_t index = 0; index < materials.size(); ++index) {
                if (!check(operation_failure)) {
                    return false;
                }

                const auto &m = materials[index];
                if (!m.instance || !m.instance->program || !ids.insert(m.id).second) {
                    operation_failure = fail(
                        qcodex::localization::message("message.pass-planner.missing_program_or_duplicate_material_id"));
                    return false;
                }
                const auto &i = *m.instance;
                const auto &e = i.program->execution;
                const auto mode = i.program->instance_schema.accumulation_mode;
                if (e.contribution && (e.accumulation || !independent(i))) {
                    operation_failure = fail(qcodex::localization::message(
                        "message.pass-planner.contributor_requires_independent_opaque_cutout_primary"));
                    return false;
                }
                if (e.input_preparation) {
                    if (!independent(i)) {
                        operation_failure = fail(qcodex::localization::message(
                            "message.pass-planner.ordinary_inputs_require_opaque_cutout_read_write_depth"));
                        return false;
                    }
                    if (!uniform_size(e.input_preparation->uniform_size, i.preparation_uniform, operation_failure)) {
                        return false;
                    }

                    if (e.input_preparation->required_samples != static_cast<std::uint32_t>(context.samples)) {
                        operation_failure = fail(
                            qcodex::localization::message("message.pass-planner.ordinary_input_sample_count_differs"));
                        return false;
                    }
                }
                if (e.accumulation.has_value() != mode.has_value()) {
                    operation_failure = fail(qcodex::localization::message(
                        "message.pass-planner.mrt_descriptor_and_processing_mode_disagree"));
                    return false;
                }
                if (!e.accumulation) {
                    if (i.state.alpha == AlphaMode::accumulation || i.resolve_uniform ||
                        (i.preparation_uniform && !e.input_preparation)) {
                        operation_failure = fail(qcodex::localization::message(
                            "message.pass-planner.phase_values_without_processing_descriptor"));
                        return false;
                    }
                    continue;
                }
                const auto &a = *e.accumulation;
                if (a.required_samples && a.required_samples != static_cast<std::uint32_t>(context.samples)) {
                    operation_failure = {"source_unavailable", "Accumulation requires a different frame sample count"};
                    return false;
                }
                if (!a.sample_counts.empty() &&
                    std::ranges::find(a.sample_counts, static_cast<std::uint32_t>(context.samples)) ==
                        a.sample_counts.end()) {
                    operation_failure = {"source_unavailable", "Accumulation does not support this frame sample count"};
                    return false;
                }
                if (a.group.empty() || a.targets.empty() || a.targets.size() > 4) {
                    operation_failure =
                        fail(qcodex::localization::message("message.pass-planner.invalid_processing_group_targets"));
                    return false;
                }
                if (*mode == AccumulationMode::additive) {
                    const auto depth = i.state.depth_stencil
                        ? (!i.state.depth_stencil->depth_test          ? material::DepthMode::disabled
                                  : i.state.depth_stencil->depth_write ? material::DepthMode::read_write
                                                                       : material::DepthMode::read_only)
                        : i.state.depth;
                    if (i.state.alpha != AlphaMode::accumulation || i.state.blend != BlendEquation::additive ||
                        depth != material::DepthMode::read_only) {
                        operation_failure = fail(
                            qcodex::localization::message("message.pass-planner.additive_processing_state_disagrees"));
                        return false;
                    }
                } else if (!independent(i)) {
                    operation_failure = fail(qcodex::localization::message(
                        "message.pass-planner.surface_processing_requires_opaque_cutout_read_write_depth"));
                    return false;
                }
                if (!uniform_size(a.resolve.uniform_size, i.resolve_uniform, operation_failure)) {
                    return false;
                }

                if (a.preparation) {
                    if (!uniform_size(a.preparation->uniform_size, i.preparation_uniform, operation_failure)) {
                        return false;
                    }

                } else if (i.preparation_uniform && !e.input_preparation) {
                    operation_failure = fail(
                        qcodex::localization::message("message.pass-planner.preparation_bytes_without_descriptor"));
                    return false;
                }
                if (m.meshes.empty() || !i.accumulation_enabled) {
                    continue;
                }
                const auto previous = by_group.find(a.group);
                if (previous != by_group.end()) {
                    auto &group = groups[previous->second];
                    bool read_1;
                    if (!same_group(materials[group.owner], m, read_1, operation_failure)) {
                        return false;
                    }
                    if (!read_1) {
                        operation_failure = fail(qcodex::localization::message(
                            "message.pass-planner.conflicting_shared_processing_group", {a.group}));
                        return false;
                    }

                    group.writers.push_back(index);
                    descriptions[previous->second].visible_owner |= visible(m);
                } else {
                    by_group.emplace(a.group, groups.size());
                    Group group;
                    group.owner = index;
                    group.writers = {index};
                    groups.push_back(std::move(group));
                    descriptions.push_back({a.group, *mode, {}, visible(m)});
                }
            }
            for (std::size_t index = 0; index < materials.size(); ++index) {
                if (materials[index].instance->program->execution.contribution) {
                    const auto &m = materials[index];
                    const auto found = by_group.find(m.instance->program->execution.contribution->group);
                    Group *group = !m.meshes.empty() && found != by_group.end() ? &groups[found->second] : nullptr;
                    if (!validate_contribution(m, group, operation_failure)) {
                        return false;
                    }

                    if (group) {
                        group->contributors.push_back(index);
                    }
                }
            }
            for (auto &m : materials) {
                if (!context.wire && visible(m) && m.instance->program->execution.input_preparation) {
                    const auto &p = *m.instance->program->execution.input_preparation;
                    Prepared read_2;
                    if (!prepare(context.prefix + "/input/" + std::to_string(m.id),
                            p.grid_scale,
                            p.resources,
                            m.instance->preparation_uniform,
                            true,
                            read_2,
                            operation_failure)) {
                        return false;
                    }
                    inputs.emplace(m.id, std::move(read_2));
                }
            }
            for (std::size_t n = 0; n < groups.size(); ++n) {
                auto &g = groups[n];
                auto &d = descriptions[n];
                const auto &m = materials[g.owner];
                const auto &a = *m.instance->program->execution.accumulation;
                const auto prefix = context.prefix + "/group/" + a.group;
                for (const auto &required : a.resolve.frame_bindings) {
                    const auto binding = std::ranges::find_if(context.frame_bindings, [&](const auto &entry) {
                        return entry.group == 3 && entry.binding == required.binding;
                    });
                    if (binding == context.frame_bindings.end()) {
                        operation_failure = {
                            "source_unavailable", "Resolve frame resource is unavailable: " + required.resource};
                        return false;
                    }
                    const auto resource = std::ranges::find_if(plan.resources, [&](const auto &entry) {
                        return entry.id == binding->resource;
                    });
                    if (resource == plan.resources.end()) {
                        operation_failure = {
                            "source_unavailable", "Resolve frame resource is not declared: " + required.resource};
                        return false;
                    }
                    const bool sampler = required.access == PreparationAccess::sampler ||
                        required.access == PreparationAccess::nonfiltering_sampler;
                    if (sampler) {
                        if (!std::holds_alternative<VkSamplerCreateInfo>(resource->value())) {
                            operation_failure = {"source_unavailable",
                                "Resolve frame sampler has no sampler source: " + required.resource};
                            return false;
                        }
                    } else {
                        const auto *image = std::get_if<PassImage>(&resource->value());
                        const bool multisampled = required.access == PreparationAccess::texture2d_multisampled;
                        if (!image || image->description.type != VK_IMAGE_TYPE_2D || image->description.array_view ||
                            image->description.cube || !(image->description.usage & VK_IMAGE_USAGE_SAMPLED_BIT) ||
                            image->description.samples != (multisampled ? context.samples : VK_SAMPLE_COUNT_1_BIT)) {
                            operation_failure = {
                                "source_unavailable", "Resolve frame image shape disagrees: " + required.resource};
                            return false;
                        }
                    }
                }
                std::vector<TextureObservation> views;
                if (!resolve_views(m, views, operation_failure)) {
                    return false;
                }
                if (a.preparation) {
                    const auto &p = *a.preparation;
                    Prepared read_3;
                    if (!prepare(prefix,
                            p.grid_scale,
                            p.resources,
                            m.instance->preparation_uniform,
                            p.texture_view_metadata,
                            read_3,
                            operation_failure,
                            views)) {
                        return false;
                    }
                    g.prepared = std::move(read_3);
                    d.resources = g.prepared.resources;
                    const auto extent = p.geometry.extent == RasterExtent::grid ? g.prepared.grid : context.viewport;
                    if (p.geometry.extent == RasterExtent::grid && p.geometry.depth != PreparationDepth::disabled) {
                        operation_failure = fail(qcodex::localization::message(
                            "message.pass-planner.grid_preparation_cannot_use_full_viewport_depth"));
                        return false;
                    }
                    if (!resource({prefix + "/raster",
                                      PassImage{vulkan::ImageDescription{extent,
                                                    VK_FORMAT_R8_UNORM,
                                                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
                                                    VK_IMAGE_ASPECT_COLOR_BIT,
                                                    context.samples},
                                          {}}},
                            operation_failure)) {
                        return false;
                    }
                }
                for (std::size_t t = 0; t < a.targets.size(); ++t) {
                    if (a.source_initialization) {
                        const auto source_targets = context.accumulation_attachments.find(a.group);
                        if (source_targets == context.accumulation_attachments.end() ||
                            source_targets->second.size() != a.targets.size()) {
                            operation_failure = {
                                "source_unavailable", "Accumulation source attachments are unavailable"};
                            return false;
                        }
                        const auto &attachment = source_targets->second[t];
                        const PassImage *source_image = nullptr;
                        if (!image(attachment.image, source_image, operation_failure)) {
                            return false;
                        }
                        VkFormat source_format;
                        if (!format(a.targets[t], source_format, operation_failure)) {
                            return false;
                        }
                        const auto &description = source_image->description;
                        if (description.format != source_format || description.size.width != context.viewport.width ||
                            description.size.height != context.viewport.height ||
                            description.samples != context.samples ||
                            (description.usage & (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT)) !=
                                (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT) ||
                            !std::ranges::all_of(attachment.clear_value, [](float value) {
                            return std::isfinite(value);
                        })) {
                            operation_failure = {"source_unavailable",
                                "Accumulation source attachment shape or initialization is invalid"};
                            return false;
                        }
                        VkClearColorValue clear{};
                        std::ranges::copy(attachment.clear_value, clear.float32);
                        g.targets.push_back(attachment.image);
                        g.initial_targets.push_back({attachment.image,
                            "",
                            attachment.clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD,
                            clear});
                        g.resolve.push_back({1, BindingLayout::resolve_target(t), attachment.image});
                        continue;
                    }
                    const auto id = prefix + "/target/" + std::to_string(t);
                    g.targets.push_back(id);
                    g.initial_targets.push_back({id, "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}});
                    VkFormat read_4;
                    if (!format(a.targets[t], read_4, operation_failure)) {
                        return false;
                    }
                    if (!resource({id,
                                      PassImage{vulkan::ImageDescription{context.viewport,
                                                    std::move(read_4),
                                                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                                    VK_IMAGE_ASPECT_COLOR_BIT,
                                                    context.samples},
                                          {}}},
                            operation_failure)) {
                        return false;
                    }

                    g.resolve.push_back({1, BindingLayout::resolve_target(t), id});
                }
                if (m.instance->resolve_uniform) {
                    const auto id = prefix + "/resolve_uniform";
                    if (!uniform(id, *m.instance->resolve_uniform, operation_failure)) {
                        return false;
                    }

                    g.resolve.push_back({1, BindingLayout::resolve_parameters(a.targets.size()), id});
                }
                for (const auto &r : a.resolve.resources) {
                    std::string id;
                    if (r.material_binding) {
                        const PassBinding *read_5;
                        if (!material_binding(m.bound, *r.material_binding, read_5, operation_failure)) {
                            return false;
                        }
                        id = (*read_5).resource;
                    } else {
                        std::vector<std::byte> metadata;
                        for (auto binding : r.texture_availability) {
                            bytes(metadata, m.bound.textures.at(binding).availability);
                        }
                        if (metadata.size() != r.resource.size) {
                            operation_failure = fail(qcodex::localization::message(
                                "message.pass-planner.resolve_availability_size_differs"));
                            return false;
                        }
                        id = prefix + "/resolve_binding/" + std::to_string(r.resource.binding);
                        if (!uniform(id, std::move(metadata), operation_failure)) {
                            return false;
                        }
                    }
                    g.resolve.push_back({1, r.resource.binding, id});
                }
            }

            return true;
        }
        bool append_inputs(diagnostics::Failure &operation_failure) {
            if (!check(operation_failure)) {
                return false;
            }

            if (inputs_appended) {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.pass-planner.material_inputs_already_appended")));
            }
            inputs_appended = true;
            if (context.wire) {
                return true;
            }
            const auto first = plan.passes.size();
            for (const auto &m : materials) {
                const auto found = inputs.find(m.id);
                if (found != inputs.end()) {
                    const auto start = plan.passes.size();
                    const auto &p = *m.instance->program->execution.input_preparation;
                    const auto &prepared = found->second;
                    if (!compute("material inputs/" + std::to_string(m.id),
                            *m.instance,
                            prepared,
                            p.compute,
                            operation_failure)) {
                        return false;
                    }

                    if (p.classification) {
                        const auto &c = *p.classification;
                        PassGraphics pass;
                        pass.source = source(*m.instance, c.pass.phase);
                        pass.vertex = c.pass.vertex;
                        pass.fragment = c.pass.fragment;
                        pass.extent = prepared.grid;
                        std::vector<PassBinding> read_1;
                        if (!phase_bindings(prepared, c.pass.bindings, read_1, operation_failure)) {
                            return false;
                        }
                        pass.bindings = std::move(read_1);
                        pass.draws = {{}};
                        const auto &id = prepared.resources.at(c.target);
                        const PassImage *read_2;
                        if (!image(id, read_2, operation_failure)) {
                            return false;
                        }
                        const auto &d = (*read_2).description;
                        pass.state.samples = d.samples;
                        pass.state.colors = {{d.format}};
                        pass.colors = {{id, "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}}};
                        plan.passes.push_back({"material classification/" + std::to_string(m.id), std::move(pass)});
                    }
                    for (auto index = start; index < plan.passes.size(); ++index) {
                        plan.passes[index].activity_keys = activity_keys(m);
                    }
                }
            }
            for (std::size_t n = 0; n < groups.size(); ++n) {
                const auto &g = groups[n];
                const auto &m = materials[g.owner];
                const auto &p = m.instance->program->execution.accumulation->preparation;
                const auto start = plan.passes.size();
                if (descriptions[n].visible_owner && p && p->surface_inputs) {
                    if (!compute("material surface inputs/" + descriptions[n].group,
                            *m.instance,
                            g.prepared,
                            *p->surface_inputs,
                            operation_failure)) {
                        return false;
                    }
                }
                for (auto index = start; index < plan.passes.size(); ++index) {
                    plan.passes[index].activity_keys = activity_keys(m);
                }
            }
            for (auto index = first; index < plan.passes.size(); ++index) {
                plan.passes[index].surface_modes = 3;
            }

            return true;
        }
        bool depth(PassGraphics &pass, diagnostics::Failure &operation_failure) const {
            const PassImage *read_1;
            if (!image(context.opaque_depth, read_1, operation_failure)) {
                return false;
            }
            pass.state.depth_format = (*read_1).description.format;
            const PassImage *read_2;
            if (!image(context.opaque_depth, read_2, operation_failure)) {
                return false;
            }
            pass.state.stencil_format = ((*read_2).description.aspect & VK_IMAGE_ASPECT_STENCIL_BIT)
                ? pass.state.depth_format
                : VK_FORMAT_UNDEFINED;
            pass.depth = PassDepth{context.opaque_depth, VK_ATTACHMENT_LOAD_OP_LOAD, 0};

            return true;
        }
        bool hdr(PassGraphics &pass, diagnostics::Failure &operation_failure) const {
            pass.extent = context.viewport;
            pass.state.samples = context.samples;
            const PassImage *read_1;
            if (!image(context.hdr_samples, read_1, operation_failure)) {
                return false;
            }
            pass.state.colors = {{(*read_1).description.format}};
            pass.colors = {{context.hdr_samples, context.hdr_resolve, VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
            pass.draws = {{}};

            return true;
        }
        bool source_depth(PassGraphics &pass,
            const AccumulationFrameState &source,
            bool resolve,
            const std::optional<AccumulationDepthFormat> &expected_format,
            diagnostics::Failure &operation_failure) const {
            const auto &state = resolve ? source.resolve : source.producer;
            const auto reference = resolve ? source.resolve_stencil_reference : source.producer_stencil_reference;
            const auto front = resolve ? source.resolve_front : source.producer_front;
            if (!front || (*front != VK_FRONT_FACE_CLOCKWISE && *front != VK_FRONT_FACE_COUNTER_CLOCKWISE)) {
                operation_failure = {"source_unavailable", "Native front-face convention is unavailable or invalid"};
                return false;
            }
            if ((state.stencil && !reference) || (reference && *reference > 255)) {
                operation_failure = {"source_unavailable", "Native stencil reference is unavailable or invalid"};
                return false;
            }
            if (!graphics_depth_stencil(state, pass.state, operation_failure)) {
                return false;
            }
            pass.state.front = *front;
            if (state.depth_test || state.depth_write || state.stencil) {
                const PassImage *attachment = nullptr;
                if (!image(source.depth_stencil_image, attachment, operation_failure)) {
                    return false;
                }
                const auto &description = attachment->description;
                if (expected_format && *expected_format == AccumulationDepthFormat::d32_float_s8_uint &&
                    description.format != VK_FORMAT_D32_SFLOAT_S8_UINT) {
                    operation_failure = {"source_unavailable", "Native depth/stencil attachment format disagrees"};
                    return false;
                }
                if (description.size.width != context.viewport.width ||
                    description.size.height != context.viewport.height || description.samples != context.samples ||
                    !(description.usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) ||
                    ((state.depth_test || state.depth_write) && !(description.aspect & VK_IMAGE_ASPECT_DEPTH_BIT)) ||
                    (state.stencil && !(description.aspect & VK_IMAGE_ASPECT_STENCIL_BIT))) {
                    operation_failure = {"source_unavailable", "Native depth/stencil attachment shape disagrees"};
                    return false;
                }
                pass.state.depth_format = description.format;
                pass.state.stencil_format =
                    (description.aspect & VK_IMAGE_ASPECT_STENCIL_BIT) ? description.format : VK_FORMAT_UNDEFINED;
                pass.depth = PassDepth{source.depth_stencil_image, VK_ATTACHMENT_LOAD_OP_LOAD, 1};
            }
            for (auto &draw : pass.draws) {
                draw.stencil_reference = reference.value_or(0);
            }
            return true;
        }
        bool append_group(std::size_t n, diagnostics::Failure &operation_failure) {
            if (!check(operation_failure)) {
                return false;
            }

            if (context.wire || !descriptions[n].visible_owner) {
                return true;
            }
            const auto &g = groups[n];
            const auto &owner = materials[g.owner];
            const auto &a = *owner.instance->program->execution.accumulation;
            if (context.path_tracing && a.path_screen) {
                return true;
            }
            const AccumulationFrameState *source_state = nullptr;
            if (a.source_initialization) {
                const auto state = context.accumulation_states.find(a.group);
                if (state == context.accumulation_states.end()) {
                    operation_failure = {
                        "source_unavailable", "Native accumulation depth/stencil state is unavailable"};
                    return false;
                }
                source_state = &state->second;
                if (owner.instance->state.depth_stencil &&
                    *owner.instance->state.depth_stencil != source_state->producer) {
                    operation_failure = {
                        "source_unavailable", "Source producer depth/stencil state differs from its material"};
                    return false;
                }
                if (source_state->resolve_draws.empty() || source_state->resolve_vertex_layout.vertices.empty() ||
                    source_state->resolve_vertex_layout.attributes.empty()) {
                    operation_failure = {
                        "source_unavailable", "Native resolve geometry and frozen draw arguments are unavailable"};
                    return false;
                }
                if ((source_state->resolve_vertex_layout.topology != VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST &&
                        source_state->resolve_vertex_layout.topology != VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP) ||
                    source_state->resolve_vertex_layout.primitive_restart) {
                    operation_failure = {"source_unavailable", "Native resolve topology or strip-cut contract differs"};
                    return false;
                }
            }
            const auto name = descriptions[n].group;
            const auto &prepared = g.prepared;
            const auto start = plan.passes.size();
            if (a.preparation) {
                const auto &p = *a.preparation;
                for (const auto &fill : p.buffer_clears) {
                    plan.passes.push_back({name + "/fill/" + fill.resource,
                        PassBufferFill{prepared.resources.at(fill.resource), fill.value}});
                }
                for (const auto &clear : p.image_clears) {
                    plan.passes.push_back({name + "/clear/" + clear.resource,
                        PassImageClear{prepared.resources.at(clear.resource), clear.value}});
                }
                if (!p.clear.entry.empty()) {
                    if (!compute(name + "/clear", *owner.instance, prepared, p.clear, operation_failure)) {
                        return false;
                    }
                }
                for (auto writer : g.writers) {
                    const auto &m = materials[writer];
                    const auto &geometry = m.instance->program->execution.accumulation->preparation->geometry;
                    for (const auto &mesh : m.meshes) {
                        if (!mesh.preparation_draws.empty()) {
                            PassGraphics pass;
                            pass.source = source(*m.instance, "main");
                            pass.vertex = m.instance->program->execution.vertex;
                            pass.fragment = geometry.fragment;
                            pass.extent = geometry.extent == RasterExtent::grid ? prepared.grid : context.viewport;
                            pass.state = mesh.vertex_layout;
                            pass.state.samples = context.samples;
                            pass.state.cull = m.instance->state.two_sided ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT;
                            pass.state.sample_shading = geometry.frequency == Frequency::sample;
                            pass.state.depth_compare = VK_COMPARE_OP_GREATER_OR_EQUAL;
                            pass.state.depth_test = geometry.depth == PreparationDepth::opaque_readonly;
                            pass.state.depth_write = false;
                            pass.state.stencil.reset();
                            pass.state.depth_format = pass.state.stencil_format = VK_FORMAT_UNDEFINED;
                            if (pass.state.depth_test) {
                                if (!depth(pass, operation_failure)) {
                                    return false;
                                }
                            }
                            pass.state.colors = {{VK_FORMAT_R8_UNORM}};
                            pass.state.colors[0].blend.colorWriteMask = 0;
                            pass.colors = {{context.prefix + "/group/" + name + "/raster",
                                "",
                                VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                                {},
                                VK_ATTACHMENT_STORE_OP_DONT_CARE}};
                            std::vector<PassBinding> read_1;
                            if (!phase_bindings(prepared, geometry.bindings, read_1, operation_failure)) {
                                return false;
                            }
                            pass.bindings = std::move(read_1);
                            merge(pass.bindings, m.bound.bindings);
                            if (mesh.lightmap_coordinates) {
                                merge(pass.bindings, {{2, 3, *mesh.lightmap_coordinates}});
                            }
                            const auto &uniform =
                                mesh.preparation_draw_uniform ? mesh.preparation_draw_uniform : mesh.draw_uniform;
                            if (uniform) {
                                merge(pass.bindings, {{2, 0, *uniform}});
                            }
                            if (m.instance->program->execution.mesh_source_buffer && mesh.source_buffer) {
                                merge(pass.bindings, {{2, 2, *mesh.source_buffer}});
                            }
                            pass.draws = mesh.preparation_draws;
                            for (auto &draw : pass.draws) {
                                draw.stencil_reference = 0;
                            }
                            plan.passes.push_back({name + "/geometry/" + std::to_string(m.id), std::move(pass)});
                        }
                    }
                }
                if (!compute(name + "/prefix", *owner.instance, prepared, p.prefix, operation_failure)) {
                    return false;
                }

                if (p.background) {
                    PassGraphics pass;
                    if (!hdr(pass, operation_failure)) {
                        return false;
                    }

                    pass.source = source(*owner.instance, p.background->phase);
                    pass.vertex = p.background->vertex;
                    pass.fragment = p.background->fragment;
                    std::vector<PassBinding> read_2;
                    if (!phase_bindings(prepared, p.background->bindings, read_2, operation_failure)) {
                        return false;
                    }
                    pass.bindings = std::move(read_2);
                    auto &b = pass.state.colors[0].blend;
                    b.blendEnable = VK_TRUE;
                    b.srcColorBlendFactor = b.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
                    b.dstColorBlendFactor = VK_BLEND_FACTOR_SRC_COLOR;
                    b.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                    plan.passes.push_back({name + "/background", std::move(pass)});
                }
            }
            bool first = true;
            const auto write =
                [&](std::size_t index, bool contributor, diagnostics::Failure &callback_failure) -> bool {
                const auto &m = materials[index];
                const auto &e = m.instance->program->execution;
                for (const auto &mesh : m.meshes) {
                    if (mesh.visible) {
                        PassGraphics pass;
                        pass.source = source(*m.instance, "main");
                        pass.vertex = contributor ? e.contribution->vertex : e.vertex;
                        pass.fragment = contributor ? e.contribution->fragment : e.accumulation->fragment;
                        pass.extent = context.viewport;
                        pass.state = mesh.vertex_layout;
                        pass.state.samples = context.samples;
                        pass.state.sample_shading = e.frequency == Frequency::sample;
                        pass.state.colors.clear();
                        for (std::size_t t = 0; t < a.targets.size(); ++t) {
                            VkFormat read_1;
                            if (!format(a.targets[t], read_1, callback_failure)) {
                                return false;
                            }
                            pass.state.colors.push_back({std::move(read_1)});
                            auto attachment = g.initial_targets[t];
                            if (!first) {
                                attachment.load = VK_ATTACHMENT_LOAD_OP_LOAD;
                            }
                            pass.colors.push_back(std::move(attachment));
                        }
                        if (contributor) {
                            qcodex::render::GraphicsState read_4;
                            if (!graphics_state(*m.instance, std::move(pass.state), read_4, callback_failure)) {
                                return false;
                            }
                            pass.state = std::move(read_4);
                            pass.state.depth_test = true;
                            pass.state.depth_write = false;
                            pass.state.depth_compare = VK_COMPARE_OP_GREATER_OR_EQUAL;
                            pass.state.stencil.reset();
                            for (std::size_t t = 0; t < pass.state.colors.size(); ++t) {
                                pass.state.colors[t].blend.colorWriteMask =
                                    std::ranges::find(e.contribution->output_locations, t) !=
                                        e.contribution->output_locations.end()
                                    ? 0xf
                                    : 0;
                            }
                            std::vector<PreparationBinding> bindings;
                            for (const auto &b : e.contribution->buffers) {
                                bindings.push_back(b.binding);
                            }
                            std::vector<PassBinding> read_2;
                            if (!phase_bindings(prepared, bindings, read_2, callback_failure)) {
                                return false;
                            }
                            pass.bindings = std::move(read_2);
                        } else {
                            qcodex::render::GraphicsState read_5;
                            if (!graphics_state(*m.instance,
                                    std::move(pass.state),
                                    read_5,
                                    callback_failure,
                                    MaterialPass::accumulation)) {
                                return false;
                            }
                            pass.state = std::move(read_5);
                            if (a.preparation) {
                                std::vector<PassBinding> read_3;
                                if (!phase_bindings(
                                        prepared, a.preparation->accumulation_bindings, read_3, callback_failure)) {
                                    return false;
                                }
                                pass.bindings = std::move(read_3);
                            } else {
                                pass.bindings = context.frame_bindings;
                            }
                        }
                        if (!source_state && !depth(pass, callback_failure)) {
                            return false;
                        }

                        merge(pass.bindings, m.bound.bindings);
                        if (mesh.lightmap_coordinates) {
                            merge(pass.bindings, {{2, 3, *mesh.lightmap_coordinates}});
                        }
                        if (mesh.draw_uniform) {
                            merge(pass.bindings, {{2, 0, *mesh.draw_uniform}});
                        }
                        if (m.instance->program->execution.mesh_source_buffer && mesh.source_buffer) {
                            merge(pass.bindings, {{2, 2, *mesh.source_buffer}});
                        }
                        pass.draws = mesh.draws;
                        if (source_state) {
                            if (!source_depth(
                                    pass, *source_state, false, a.source_depth_stencil_format, callback_failure)) {
                                return false;
                            }
                        } else {
                            for (auto &draw : pass.draws) {
                                draw.stencil_reference = 0;
                            }
                        }
                        plan.passes.push_back(
                            {name + (contributor ? "/contribution/" : "/accumulation/") + std::to_string(m.id),
                                std::move(pass)});
                        first = false;
                    }
                }

                return true;
            };
            for (auto index : g.writers) {
                if (!write(index, false, operation_failure)) {
                    return false;
                }
            }
            for (auto index : g.contributors) {
                if (!write(index, true, operation_failure)) {
                    return false;
                }
            }
            if (a.preparation && a.preparation->resolve_compute) {
                if (!compute(name + "/resolve compute",
                        *owner.instance,
                        prepared,
                        *a.preparation->resolve_compute,
                        operation_failure,
                        g.resolve)) {
                    return false;
                }
            }
            PassGraphics pass;
            if (!hdr(pass, operation_failure)) {
                return false;
            }

            pass.source = source(*owner.instance, a.resolve.pass.phase, context.samples);
            pass.vertex = a.resolve.pass.vertex;
            pass.fragment = a.resolve.pass.fragment;
            pass.state.sample_shading = a.resolve.frequency == Frequency::sample;
            if (a.resolve.target_format) {
                VkFormat target_format;
                if (!format(*a.resolve.target_format, target_format, operation_failure)) {
                    return false;
                }
                if (pass.state.colors[0].format != target_format) {
                    operation_failure = {"source_unavailable", "Native resolve destination format disagrees"};
                    return false;
                }
            }
            if (source_state) {
                pass.state.vertices = source_state->resolve_vertex_layout.vertices;
                pass.state.attributes = source_state->resolve_vertex_layout.attributes;
                pass.state.topology = source_state->resolve_vertex_layout.topology;
                pass.state.primitive_restart = source_state->resolve_vertex_layout.primitive_restart;
                pass.draws = source_state->resolve_draws;
            }
            if (source_state &&
                !source_depth(pass, *source_state, true, a.source_depth_stencil_format, operation_failure)) {
                return false;
            }
            if (a.preparation) {
                std::vector<PassBinding> read_3;
                if (!phase_bindings(prepared, a.preparation->resolve_bindings, read_3, operation_failure)) {
                    return false;
                }
                pass.bindings = std::move(read_3);
            } else {
                pass.bindings = context.frame_bindings;
            }
            merge(pass.bindings, g.resolve);
            auto &b = pass.state.colors[0].blend;
            b.blendEnable = VK_TRUE;
            b.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR;
            b.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA;
            plan.passes.push_back({name + "/resolve", std::move(pass)});
            for (auto index = start; index < plan.passes.size(); ++index) {
                plan.passes[index].activity_keys = activity_keys(owner);
                plan.passes[index].surface_modes = 3;
            }

            return true;
        }
        bool append_groups(bool opaque, diagnostics::Failure &operation_failure) {
            if (!check(operation_failure)) {
                return false;
            }

            auto &appended = opaque ? opaque_appended : additive_appended;
            if (appended) {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.pass-planner.material_processing_stage_already_appended")));
            }
            appended = true;
            if (!inputs_appended) {
                diagnostics::fatal(localization::render(qcodex::localization::message(
                    "message.pass-planner.append_material_inputs_before_processing_groups")));
            }
            std::vector<std::size_t> order;
            for (std::size_t n = 0; n < groups.size(); ++n) {
                if ((descriptions[n].mode == AccumulationMode::opaque_processing) == opaque) {
                    order.push_back(n);
                }
            }
            std::ranges::sort(order, [&](auto a, auto b) {
                const auto &x = descriptions[a];
                const auto &y = descriptions[b];
                return x.mode != y.mode ? x.mode < y.mode : x.group < y.group;
            });
            for (auto n : order) {
                if (!append_group(n, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
    };
    MaterialPassPlanner::MaterialPassPlanner() : impl(std::make_unique<Impl>()) {}
    bool MaterialPassPlanner::open(PassPlan plan,
        ProcessingContext context,
        std::vector<SceneMaterial> materials,
        std::unique_ptr<MaterialPassPlanner> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        auto result = std::unique_ptr<MaterialPassPlanner>(new MaterialPassPlanner);
        auto &impl = *result->impl;
        impl.plan = std::move(plan);
        impl.context = std::move(context);
        impl.materials = std::move(materials);
        impl.cancel = cancel;
        if (!impl.initialize(operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    MaterialPassPlanner::~MaterialPassPlanner() = default;
    bool MaterialPassPlanner::append_inputs(diagnostics::Failure &operation_failure) {
        return this->impl->append_inputs(operation_failure);
    }
    bool MaterialPassPlanner::append_opaque_groups(diagnostics::Failure &operation_failure) {
        return this->impl->append_groups(true, operation_failure);
    }
    bool MaterialPassPlanner::append_additive_groups(diagnostics::Failure &operation_failure) {
        return this->impl->append_groups(false, operation_failure);
    }
    bool MaterialPassPlanner::append_scene_pass(RenderPass pass, diagnostics::Failure &operation_failure) {
        if (!this->impl->check(operation_failure)) {
            return false;
        }

        this->impl->plan.passes.push_back(std::move(pass));
        return true;
    }
    bool MaterialPassPlanner::surface_bindings(std::uint64_t material,
        std::vector<PassBinding> &operation_output,
        diagnostics::Failure &operation_failure) const {
        if (!this->impl->check(operation_failure)) {
            return false;
        }

        std::vector<PassBinding> result;
        if (this->impl->context.wire) {
            operation_output = std::move(result);
            return true;
        }
        const auto m = std::ranges::find_if(this->impl->materials, [&](const auto &m) {
            return m.id == material;
        });
        if (m == this->impl->materials.end()) {
            operation_failure = fail(qcodex::localization::message("message.pass-planner.unknown_surface_material"));
            return false;
        }
        const auto append = [&](const Impl::Prepared &p,
                                const std::vector<PreparationBinding> &resources,
                                diagnostics::Failure &callback_failure) -> bool {
            std::vector<PassBinding> b;
            if (!this->impl->phase_bindings(p, resources, b, callback_failure)) {
                return false;
            }
            for (auto &item : b) {
                if (item.group == 3) {
                    result.push_back(std::move(item));
                }
            }
            return true;
        };
        if (const auto found = this->impl->inputs.find(material); found != this->impl->inputs.end()) {
            if (!append(found->second,
                    m->instance->program->execution.input_preparation->main_bindings,
                    operation_failure)) {
                return false;
            }
        }
        if (m->instance->program->execution.accumulation && m->instance->accumulation_enabled) {
            const auto &a = *m->instance->program->execution.accumulation;
            if (a.preparation && !a.preparation->surface_bindings.empty()) {
                for (std::size_t n = 0; n < this->impl->groups.size(); ++n) {
                    if (this->impl->descriptions[n].group == a.group) {
                        if (!append(
                                this->impl->groups[n].prepared, a.preparation->surface_bindings, operation_failure)) {
                            return false;
                        }
                    }
                }
            }
        }
        operation_output = std::move(result);
        return true;
    }
    bool MaterialPassPlanner::groups(
        const std::vector<ProcessingGroup> *&operation_output, diagnostics::Failure &operation_failure) const {
        if (!this->impl->check(operation_failure)) {
            return false;
        }

        operation_output = &this->impl->descriptions;
        return true;
    }
    bool MaterialPassPlanner::path_sample_processing(
        std::optional<render::RaySampleProcessing> &operation_output, diagnostics::Failure &operation_failure) {
        auto &state = *this->impl;
        if (!state.check(operation_failure)) {
            return false;
        }
        std::optional<render::RaySampleProcessing> output;
        if (!state.context.path_tracing || state.context.wire) {
            operation_output = std::move(output);
            return true;
        }
        for (std::size_t n = 0; n < state.groups.size(); ++n) {
            if (!state.descriptions[n].visible_owner) {
                continue;
            }
            const auto &g = state.groups[n];
            const auto &owner = state.materials[g.owner];
            const auto &a = *owner.instance->program->execution.accumulation;
            if (!a.path_screen) {
                continue;
            }
            if (output || state.context.samples != VK_SAMPLE_COUNT_1_BIT || a.source_initialization || !a.preparation ||
                !a.preparation->resolve_compute || !owner.instance->program->ray_components ||
                state.descriptions[n].mode != AccumulationMode::opaque_processing) {
                operation_failure = {"source_unavailable",
                    "Camera-first-hit screen processing requires one explicit single-sample group"};
                return false;
            }
            const auto &p = *a.preparation;
            const auto resolved = g.prepared.resources.find(a.path_screen->resolved);
            if (resolved == g.prepared.resources.end()) {
                operation_failure = {
                    "source_unavailable", "Path screen resolved resource is not declared by its material"};
                return false;
            }
            render::RaySampleProcessing processing;
            processing.group = a.group;
            const auto prefix = state.context.prefix + "/path/screen";
            processing.split_states = prefix + "/states";
            processing.samples = prefix + "/samples";
            processing.depth = prefix + "/depth";
            processing.resolved = resolved->second;
            auto &raw_resources = state.descriptions[n].resources;
            const auto expose = [&](std::string name, const std::string &resource) {
                return raw_resources.emplace(std::move(name), resource).second;
            };
            if (!expose("path_samples", processing.samples) || !expose("path_depth", processing.depth)) {
                operation_failure = {"invalid_content", "Path screen raw resource names conflict with preparation"};
                return false;
            }
            for (std::size_t target = 0; target < g.targets.size(); ++target) {
                if (!expose("path_target_" + std::to_string(target), g.targets[target])) {
                    operation_failure = {"invalid_content", "Path screen target name conflicts with preparation"};
                    return false;
                }
            }
            const auto first = state.plan.passes.size();
            PassGraphics publish;
            publish.source = source(*owner.instance, "path_publish", state.context.samples);
            publish.vertex = a.path_screen->vertex;
            publish.fragment = a.path_screen->fragment;
            publish.extent = state.context.viewport;
            publish.state.cull = VK_CULL_MODE_NONE;
            publish.state.samples = VK_SAMPLE_COUNT_1_BIT;
            publish.colors = g.initial_targets;
            for (const auto target : a.targets) {
                VkFormat selected;
                if (!format(target, selected, operation_failure)) {
                    return false;
                }
                publish.state.colors.push_back({selected});
            }
            if (!state.phase_bindings(g.prepared, p.accumulation_bindings, publish.bindings, operation_failure)) {
                return false;
            }
            merge(publish.bindings, {{3, 17, processing.samples}});
            publish.draws = {{}};
            state.plan.passes.push_back({prefix + "/publish", std::move(publish), {}, 3});
            if (!state.compute(prefix + "/depth", *owner.instance, g.prepared, p.prefix, operation_failure) ||
                !state.compute(prefix + "/resolve",
                    *owner.instance,
                    g.prepared,
                    *p.resolve_compute,
                    operation_failure,
                    g.resolve)) {
                return false;
            }
            for (auto pass = state.plan.passes.begin() + static_cast<std::ptrdiff_t>(first);
                pass != state.plan.passes.end();
                ++pass) {
                if (auto *compute = std::get_if<PassCompute>(&pass->value)) {
                    merge(compute->bindings, {{0, 8, processing.depth}});
                }
                processing.complete.push_back(std::move(*pass));
            }
            state.plan.passes.erase(
                state.plan.passes.begin() + static_cast<std::ptrdiff_t>(first), state.plan.passes.end());
            output = std::move(processing);
        }
        operation_output = std::move(output);
        return true;
    }
    bool MaterialPassPlanner::take_plan(PassPlan &operation_output, diagnostics::Failure &operation_failure) {
        if (!this->impl->check(operation_failure)) {
            return false;
        }

        this->impl->taken = true;
        operation_output = std::move(this->impl->plan);
        return true;
    }
} // namespace qcodex::materials
