#include <qcodex/render/view_plan.hpp>
#include <qcodex/render/scene_source.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <algorithm>
#include <set>
namespace qcodex::render {
    bool view_shader_requests(const render::PassPlan &plan,
        std::vector<shader::Request> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        ViewShaderSelection selection) {
        // Compile only entries present in this instance's actual processing plan.
        // The backend coordinates independent CPU jobs; no worker waits on its lane.
        std::vector<shader::Request> requests;
        std::set<std::tuple<const std::string *, std::string, shader::Stage>> requested;
        const auto request = [&](const PassSource &src,
                                 const std::string &entry,
                                 shader::Stage stage,
                                 diagnostics::Failure &callback_failure) -> bool {
            if (cancel.stop_requested()) {
                callback_failure = diagnostics::cancellation_failure();
                return false;
            }
            if (!src.text) {
                callback_failure = diagnostics::Failure{"invalid_content", "Scene pass has no shader source"};
                return false;
            }
            const auto unit = scene_entry_source(src.text, entry, stage);
            if (requested.emplace(unit.get(), entry, stage).second) {
                requests.emplace_back(src.name, unit, entry, stage);
            }
            return true;
        };
        for (const auto &pass : plan.passes) {
            const bool reconstruction = pass.purpose == PassPurpose::opaque_depth ||
                pass.purpose == PassPurpose::opaque_samples || pass.purpose == PassPurpose::opaque_visibility;
            if (reconstruction != (selection == ViewShaderSelection::opaque_reconstruction)) {
                continue;
            }
            if (const auto *p = std::get_if<PassGraphics>(&pass.value)) {
                if (!request(p->source, p->vertex, shader::Stage::vertex, operation_failure)) {
                    return false;
                }

                if (!p->fragment.empty() &&
                    !request(p->source, p->fragment, shader::Stage::fragment, operation_failure)) {
                    return false;
                }

            } else if (const auto *compute = std::get_if<PassCompute>(&pass.value)) {
                if (!request(compute->source, compute->entry, shader::Stage::compute, operation_failure)) {
                    return false;
                }
            }
        }
        operation_output = std::move(requests);
        return true;
    }

} // namespace qcodex::render
