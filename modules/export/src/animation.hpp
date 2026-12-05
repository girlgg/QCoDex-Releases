#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "transaction.hpp"
#include <qcodex/animation/animation.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/export/contracts.hpp>
#include <qcodex/export/exporter.hpp>
namespace qcodex::catalog {
    class Service;
}
namespace qcodex::exporting::detail {
    struct AnimationExport {
        static constexpr std::string_view contract = "qcodex.animation";
        asset::SourceAnimation source;
        std::optional<asset::SourceSkeleton> bound;
        animation::Binding binding;
        std::vector<std::vector<asset::BoneTransform>> frames;
        std::vector<localization::Text> warnings;
        std::uint32_t frame_count() const {
            const auto &document = source.data.animation;
            return !document.numframes && !document.curves.empty() && document.sample_count() == 1
                ? 1 : document.numframes;
        }
        bool verify(const catalog::Service &,
            const source::SourceContext &,
            diagnostics::Failure &operation_failure,
            std::stop_token) const;
        bool inputs(std::string &operation_output, diagnostics::Failure &operation_failure) const;
    };
    bool prepare_animation(const SourceData &,
        const ExecuteRequest &,
        const AnimationConfiguration &,
        AnimationExport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool record_animation(
        const AnimationExport &, Transaction &, const std::filesystem::path &, diagnostics::Failure &operation_failure);

    bool write_animation_cast(const std::filesystem::path &,
        AnimationExport &,
        float,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool write_animation_fbx(const std::filesystem::path &,
        const AnimationExport &,
        float,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const ProgressSink & = {});
    bool write_animation_gltf(const std::filesystem::path &,
        const AnimationExport &,
        float,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::exporting::detail
