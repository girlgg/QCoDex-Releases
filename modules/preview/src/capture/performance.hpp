#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/preview/prepared_scene.hpp>
#include <qcodex/preview/session.hpp>
#include "performance_report.hpp"
namespace qcodex::preview::performance {
    enum class Workload {
        steady,
        orbit,
        playback,
        shared_device,
        transitions
    };
    struct Configuration {
        std::uint32_t width = 1920, height = 1080, samples = 4, warmup = 120, frames = 600, repeats = 3;
        std::optional<std::uint32_t> cpu_workers, backend_workers;
        Workload workload = Workload::steady;
        std::string animation_asset;
        std::optional<asset::AnimPlaybackMode> animation_mode;
        std::vector<VkExtent2D> resize_extents;
        /// @brief transitions 的完整原始捕获配置；空文本表示未指定，不经过 DOM 重编码。
        std::string material_change_json;
        records::Configuration normalized;
    };
    bool read(std::string_view, Configuration &, diagnostics::Failure &);
    struct TransitionMaterials {
        std::shared_ptr<const pipeline::SceneGeometry> geometry;
        std::shared_ptr<const materials::PreparedImageUploads> images;
        std::string projection_json;
    };
    bool transitions(std::shared_ptr<preview::PreparedScene> &visible,
        std::shared_ptr<vulkan::Context>,
        jobs::Executor &,
        const TransitionMaterials &baseline,
        const std::optional<TransitionMaterials> &changed,
        pipeline::SceneView,
        std::shared_ptr<render::StagingBudget>,
        const Configuration &,
        const render::Matrix &,
        const render::Matrix &,
        const std::array<float, 3> &,
        const render::SceneLighting &,
        std::uint32_t,
        std::string &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool measure(std::span<preview::PreparedScene *>,
        std::shared_ptr<vulkan::Context>,
        const Configuration &,
        const preview::Snapshot &,
        std::shared_ptr<const asset::SourceAnimation>,
        const pipeline::SceneGeometry &,
        const render::Matrix &view_projection,
        const render::Matrix &inverse,
        const std::array<float, 3> &eye,
        const render::SceneLighting &,
        std::uint32_t display_flags,
        std::string &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::preview::performance
