#include "workbench.hpp"
#include <qcodex/pipeline/bf_programs.hpp>
#include <qcodex/render/scene_source.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <algorithm>
#include <set>
namespace qcodex::render {
    std::vector<ViewPassStep> view_pass_sequence(
        const ViewPassRequest &request, const std::array<std::string, 5> &gbuffers) {
        const auto &frame = request.frame;
        const auto &prefix = request.prefix;
        const bool deferred = frame.technique == Technique::deferred;
        const auto stencil = request.stencil;
        const auto hdr = prefix + "/hdr";
        std::vector<ViewPassStep> result{ViewContribution::inputs};
        auto clear = model_background(frame, prefix, stencil, request.frame_bindings);
        auto alternatives = alternative_skies(frame, prefix, clear);
        if (frame.sky_atlas && frame.sky_atlas->panorama) {
            pipeline::bind_bf_panorama(clear, prefix);
        }
        RenderPass background{prefix + "/clear", std::move(clear)};
        background.purpose = PassPurpose::view_clear;
        result.emplace_back(std::move(background));
        for (auto &alternative : alternatives) {
            result.emplace_back(std::move(alternative));
        }

        if (deferred) {
            for (const auto &image : gbuffers) {
                result.emplace_back(RenderPass{image + "/clear", PassImageClear{image, {0, 0, 0, 0}}});
            }
            const auto &receiver = request.receiver;
            if (!receiver.source_material.empty()) {
                const auto &source = receiver.source_material;
                result.emplace_back(RenderPass{source + "/clear", PassImageClear{source, {0, 0, 0, -1}}});
            }
            result.emplace_back(ViewContribution::gbuffer);
            if (!receiver.normal.empty()) {
                for (const auto *overlay :
                    {&receiver.normal, &receiver.smoothness, &receiver.base_color, &receiver.metalness}) {
                    if (!overlay->empty()) {
                        result.emplace_back(RenderPass{*overlay + "/clear", PassImageClear{*overlay, {0, 0, 0, 0}}});
                    }
                }
                result.emplace_back(ViewContribution::receiver_overlay);
            }
            result.emplace_back(
                deferred_lighting_pass(prefix, frame.extent, hdr, request.frame_bindings, gbuffers, receiver));
            result.emplace_back(ViewContribution::residual);
        }
        result.emplace_back(ViewContribution::opaque);
        if (frame.water_coverage && !frame.map_water_transmission) {
            result.emplace_back(water_pass(frame, prefix, stencil));
        }
        result.emplace_back(depth_reconstruction(frame, prefix, request.sample_grid, false));
        result.emplace_back(depth_reconstruction(frame, prefix, request.sample_grid, true));
        result.emplace_back(visibility_reconstruction(frame, prefix, request.sample_grid));
        result.emplace_back(ViewContribution::opaque_groups);
        if (request.opaque_snapshot || frame.map_water_transmission) {
            result.emplace_back(RenderPass{prefix + "/opaque-snapshot", PassImageCopy{hdr, prefix + "/scene"}, {}, 3});
        }
        for (auto &pass : water_transmission_passes(frame, prefix, stencil)) {
            result.emplace_back(std::move(pass));
        }
        result.emplace_back(ViewContribution::additive_groups);
        result.emplace_back(ViewContribution::composite);
        result.emplace_back(ViewContribution::transparent);
        result.emplace_back(ViewContribution::wire);
        for (auto &pass : scene_effect_passes(frame, prefix)) {
            result.emplace_back(std::move(pass));
        }
        result.emplace_back(display_composite(frame, prefix));
        return result;
    }
}
