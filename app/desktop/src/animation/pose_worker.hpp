#pragma once
#include <qcodex/animation/skinning.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/composition/model.hpp>
#include <qcodex/preview/scene_geometry.hpp>
#include <memory>
#include <qcodex/jobs/executor.hpp>

namespace qcodex::desktop {
    struct PoseRequest {
        std::uint64_t generation = 0, revision = 0;
        std::shared_ptr<const asset::SourceAnimation> animation;
        std::shared_ptr<const composition::ModelDocument> model;
        std::shared_ptr<const animation::Binding> binding;
        asset::AnimPlaybackMode mode = asset::AnimPlaybackMode::additive;
        float frame = 0, speed = 1;
        /// @brief 可见末帧与播放边界分别保存；原生 frame_count 的末采样有自己的帧间隔。
        float range_first = 0, range_last = 0, play_end = 0;
        bool playing = false, looping = true;
        std::stop_token bounds_cancel;
    };
    struct PoseResult {
        std::uint64_t generation = 0, revision = 0;
        float frame = 0;
        bool playing = false;
        /// @brief 仅正常播放推进记录跨越区间和回环次数；手动定位不产生跨越。
        bool traversed = false;
        float previous_frame = 0;
        std::uint64_t loops = 0;
        std::shared_ptr<const preview::GeometryPose> pose;
        std::optional<render::SpatialBounds> bounds;
        localization::Text bounds_error, skin_error, error;
    };
    /**
     * @brief 使用借用 Jobs Executor 排队有限姿态请求，保留最新代次与每文档包围盒。
     * @note submit / clear / take 由 GUI 线程调用；析构取消并结清在途工作，Executor 须更长寿。
     */
    class PoseWorker final {
    public:
        explicit PoseWorker(jobs::Executor &);
        ~PoseWorker();
        void submit(PoseRequest);
        void clear();
        std::optional<PoseResult> take();

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
