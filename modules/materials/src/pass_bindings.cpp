#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/materials/pass_planner.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <limits>
#include <set>

namespace qcodex::materials {
    namespace {
        using namespace render;
        template<class T> void append_bytes(std::vector<std::byte> &out, const T &data) {
            const auto raw = std::as_bytes(std::span(&data, 1));
            out.insert(out.end(), raw.begin(), raw.end());
        }
        bool dimension(MaterialResourceKind kind,
            material::TextureDimension &operation_output,
            diagnostics::Failure &operation_failure) {
            switch (kind) {
            case MaterialResourceKind::texture2d: {
                operation_output = material::TextureDimension::d2;
                return true;
            }
            case MaterialResourceKind::texture2d_array: {
                operation_output = material::TextureDimension::d2_array;
                return true;
            }
            case MaterialResourceKind::texture3d: {
                operation_output = material::TextureDimension::d3;
                return true;
            }
            case MaterialResourceKind::texture_cube: {
                operation_output = material::TextureDimension::cube;
                return true;
            }
            default: {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.pass-bindings.material_binding_is_not_a_texture")};
                return false;
            }
            }
        }
        bool validate_dimension(const vulkan::ImageDescription &d,
            material::TextureDimension kind,
            diagnostics::Failure &operation_failure) {
            const bool cube = d.cube;
            const bool valid = kind == material::TextureDimension::cube
                ? cube && d.array_layers == 6 && d.type == VK_IMAGE_TYPE_2D
                : kind == material::TextureDimension::d3 ? d.type == VK_IMAGE_TYPE_3D
                : kind == material::TextureDimension::d2_array
                ? d.type == VK_IMAGE_TYPE_2D && !cube && (d.array_view || d.array_layers > 1)
                : d.type == VK_IMAGE_TYPE_2D && !cube && d.array_layers == 1 && !d.array_view;
            if (!valid || d.samples != VK_SAMPLE_COUNT_1_BIT || !(d.usage & VK_IMAGE_USAGE_SAMPLED_BIT)) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.pass-bindings.resident_texture_topology_or_usage_differs_from_material_input")};
                return false;
            }

            return true;
        }
    } // namespace
    MaterialPassBindings::MaterialPassBindings(render::PassPlan &target) : plan(target) {
        resource_index.reserve(plan.resources.size());
        for (std::size_t index = 0; index < plan.resources.size(); ++index) {
            resource_index.try_emplace(plan.resources[index].id, index);
        }
    }
    bool MaterialPassBindings::append(PassResource resource, diagnostics::Failure &operation_failure) {
        if (!resource_index.try_emplace(resource.id, plan.resources.size()).second) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.pass-bindings.duplicate_scene_resource", {resource.id})};
            return false;
        }
        plan.resources.push_back(std::move(resource));
        return true;
    }
    bool MaterialPassBindings::image_resource(
        const std::string &id, const PassResource *&operation_output, diagnostics::Failure &operation_failure) const {
        const auto found = resource_index.find(id);
        if (found == resource_index.end() ||
            !std::holds_alternative<PassImage>(plan.resources[found->second].value())) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.pass-bindings.resident_scene_image_missing", {id})};
            return false;
        }
        operation_output = &plan.resources[found->second];
        return true;
    }
    bool MaterialPassBindings::bind(const Instance &instance,
        std::string prefix,
        const ResidentResolver &resolver,
        BoundMaterial &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!instance.program) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.pass-bindings.material_instance_has_no_program")};
            return false;
        }
        BoundMaterial result;
        std::map<std::uint32_t, SamplerState> samplers;
        std::set<std::uint32_t> seen;
        const auto &schema = instance.program->execution;
        for (const auto &input : instance.bindings) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto definition = std::ranges::find_if(schema.resources, [&](const auto &r) {
                return r.binding == input.binding;
            });
            if (definition == schema.resources.end() || !seen.insert(input.binding).second) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.pass-bindings.undeclared_or_duplicate_material_binding")};
                return false;
            }
            auto id = prefix + "/binding/" + std::to_string(input.binding);
            if (const auto *value = std::get_if<std::vector<std::byte>>(&input.value)) {
                if (definition->kind != MaterialResourceKind::uniform || definition->size != value->size()) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.pass-bindings.material_uniform_type_size_differs_from_schema")};
                    return false;
                }
                if (!append({id, PassBuffer{value->size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, *value}, true},
                        operation_failure)) {
                    return false;
                }

            } else if (const auto *state = std::get_if<SamplerState>(&input.value)) {
                if (definition->kind != MaterialResourceKind::sampler) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.pass-bindings.material_sampler_type_differs_from_schema")};
                    return false;
                }
                samplers.emplace(input.binding, *state);
                VkSamplerCreateInfo read_3;
                if (!sampler_description(*state, read_3, operation_failure)) {
                    return false;
                }
                if (!append({id, std::move(read_3)}, operation_failure)) {
                    return false;
                }

            } else {
                const auto &texture = std::get<TextureInput>(input.value);
                material::TextureDimension kind;
                if (!dimension(definition->kind, kind, operation_failure)) {
                    return false;
                }
                if (texture.dimension != kind) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.pass-bindings.texture_input_dimension_differs_from_declared_layout")};
                    return false;
                }
                TextureObservation observed;
                observed.dimension = kind;
                observed.availability = {0, UINT32_MAX, 0, 0};
                const auto resident = texture.texture && resolver ? resolver(texture) : std::nullopt;
                if (resident) {
                    if (resident->dimension != kind) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message(
                                "message.pass-bindings.resident_texture_dimension_differs_from_declared_layout")};
                        return false;
                    }
                    id = resident->resource;
                    const PassResource *read_1;
                    if (!image_resource(id, read_1, operation_failure)) {
                        return false;
                    }
                    const auto &d = std::get<PassImage>(read_1->value()).description;
                    if (!validate_dimension(d, kind, operation_failure)) {
                        return false;
                    }

                    if (!resident->logical_extent.width || !resident->logical_extent.height || !d.size.width ||
                        !d.size.height) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message(
                                "message.pass-bindings.resident_texture_has_an_empty_logical_physical_extent")};
                        return false;
                    }
                    observed.logical_ratio = {float(resident->logical_extent.width) / d.size.width,
                        float(resident->logical_extent.height) / d.size.height};
                    observed.availability = {
                        1, resident->source_mip.value_or(UINT32_MAX), d.mip_levels, resident->source_mip_count};
                    observed.resident = true;
                } else {
                    vulkan::ImageDescription d{
                        {1, 1}, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
                    if (kind == material::TextureDimension::d3) {
                        d.type = VK_IMAGE_TYPE_3D;
                    }
                    if (kind == material::TextureDimension::d2_array) {
                        d.array_view = true;
                    }
                    if (kind == material::TextureDimension::cube) {
                        d.cube = true;
                        d.array_layers = 6;
                    }
                    std::vector<std::byte> texels;
                    for (std::uint32_t layer = 0; layer < d.array_layers; ++layer) {
                        append_bytes(texels, texture.fallback);
                    }
                    if (!append(
                            {id, PassImage{d, {{0, 0, d.array_layers, std::move(texels)}}}, true}, operation_failure)) {
                        return false;
                    }
                }
                const PassResource *read_2;
                if (!image_resource(id, read_2, operation_failure)) {
                    return false;
                }
                const auto &d = std::get<PassImage>(read_2->value()).description;
                observed.resource = id;
                if (resident && read_2->immutable) {
                    observed.immutable_upload_key = resident->immutable_upload_key;
                }
                observed.full_view = {
                    d.size.width, d.size.height, d.type == VK_IMAGE_TYPE_3D ? d.depth : d.array_layers, d.mip_levels};
                result.textures.emplace(input.binding, std::move(observed));
            }
            result.bindings.push_back({1, input.binding, std::move(id)});
        }
        for (const auto &resource : schema.resources) {
            std::vector<std::byte> data;
            if (resource.kind == MaterialResourceKind::texture_metrics) {
                for (const auto &pair : resource.pairs) {
                    const auto &t = result.textures.at(pair.texture);
                    std::array<float, 4> metrics{t.logical_ratio[0], t.logical_ratio[1], 0, 0};
                    if (pair.sampler) {
                        const auto &s = samplers.at(*pair.sampler);
                        if ((s.address_u == material::Address::border_white && metrics[0] != 1.0f) ||
                            (s.address_v == material::Address::border_white && metrics[1] != 1.0f)) {
                            operation_failure = diagnostics::Failure{"unsupported_content",
                                "White texture borders require matching logical and Vulkan image extents on the addressed axes."};
                            return false;
                        }
                        metrics[2] = static_cast<float>(s.address_u);
                        metrics[3] = static_cast<float>(s.address_v);
                    }
                    append_bytes(data, metrics);
                }
            } else if (resource.kind == MaterialResourceKind::texture_view_metadata ||
                resource.kind == MaterialResourceKind::texture_availability) {
                for (auto binding : resource.textures) {
                    const auto &t = result.textures.at(binding);
                    append_bytes(data,
                        resource.kind == MaterialResourceKind::texture_view_metadata ? t.full_view : t.availability);
                }
            } else {
                if (!seen.contains(resource.binding)) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.pass-bindings.missing_material_binding")};
                    return false;
                }
                continue;
            }
            const auto id = prefix + "/binding/" + std::to_string(resource.binding);
            if (!append({id, PassBuffer{data.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, std::move(data)}, true},
                    operation_failure)) {
                return false;
            }

            result.bindings.push_back({1, resource.binding, id});
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::materials
