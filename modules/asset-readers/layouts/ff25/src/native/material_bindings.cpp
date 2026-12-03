#include <qcodex/localization/message.hpp>
#include "material_bindings.hpp"
#include <algorithm>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        BindingSamplerReport sampler_report(const material::SamplerOverride &s) {
            BindingSamplerReport result;
            const auto address_name = [](material::Address value) {
                switch (value) {
                case material::Address::clamp:
                    return "clamp";
                case material::Address::repeat:
                    return "repeat";
                case material::Address::border_white:
                    return "border_white";
                default:
                    return "mirror";
                }
            };
            if (s.address_u) {
                result.address_u = address_name(*s.address_u);
            }
            if (s.address_v) {
                result.address_v = address_name(*s.address_v);
            }
            if (s.address_w) {
                result.address_w = address_name(*s.address_w);
            }
            if (s.filter) {
                result.filter = *s.filter == material::Filter::nearest ? "nearest" : "linear";
            }
            return result;
        }
    } // namespace
    bool bind_material_bank_image(std::span<const std::string> slots,
        std::vector<std::uint32_t> &images,
        std::uint32_t image,
        material::TextureView image_view,
        const material::SamplerOverride &sampling,
        NativeMaterialBindings &temporary,
        std::uint32_t &operation_output,
        MaterialError &operation_failure) {

        const auto found = std::find(images.begin(), images.end(), image);
        if (found != images.end()) {
            operation_output = static_cast<std::uint32_t>(found - images.begin());
            return true;
        }
        if (images.size() >= slots.size()) {
            operation_failure = MaterialInputError(MaterialFailure::unsupported_output_scope,
                "bank_alias_capacity",
                qcodex::localization::message(
                    "message.material-bindings.current_image_aliases_exceed_shader_bank_capacity"));
            return false;
        }
        const auto index = static_cast<std::uint32_t>(images.size());
        temporary.textures.insert_or_assign(slots[index], material::TextureRef{image, image_view, sampling});
        images.push_back(image);
        operation_output = std::move(index);
        return true;
    }
    bool bind_material_inputs(const CodProgramImages &images,
        const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &packet,
        const MaterialParameters &parameters,
        const MaterialDemand &demand,
        bool coverage,
        NativeMaterialBindings &output,
        MaterialError &failure) {
        NativeMaterialBindings temporary;
        if (!images.textures(raw, packet, demand, coverage, temporary, failure)) {
            return false;
        }
        for (const auto &[name, input] : parameters.inputs) {
            material::Value value;
            if (!input.read(raw, packet, value, failure)) {
                return false;
            }
            temporary.params.emplace(name, std::move(value));
        }
        if (!images.banks(raw, packet, temporary, failure)) {
            return false;
        }
        output = std::move(temporary);
        return true;
    }
    MaterialBindingsReport material_bindings_report(const NativeMaterialBindings &bindings) {
        MaterialBindingsReport result;
        for (const auto &[name, reference] : bindings.textures) {
            std::optional<std::string> view;
            if (reference.view) {
                const auto mode = *reference.view;
                view = mode == material::TextureView::srgb  ? "srgb"
                    : mode == material::TextureView::linear ? "linear"
                                                            : "native";
            }
            result.textures.emplace(
                name, BindingTextureReport{reference.image, std::move(view), sampler_report(reference.sampler)});
        }
        result.params = bindings.params;
        return result;
    }
} // namespace qcodex::asset_readers::ff25::native
