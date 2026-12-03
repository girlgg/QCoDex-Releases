#pragma once
#include <qcodex/sequences/scene.hpp>
#include <qcodex/preview/scene_geometry.hpp>
#include <qcodex/audio/output.hpp>

namespace qcodex::desktop {
    struct SequencePoseRequest {
        std::uint64_t revision = 0;
        std::shared_ptr<const sequence::Playback> playback;
        float time = 0;
        bool playing = false, looping = true;
        std::optional<std::uint32_t> inspected_bone;
        std::shared_ptr<const audio::Cursor> audio_cursor;
        std::uint32_t audio_rate = 0;
        std::optional<std::uint32_t> camera_bone;
    };
    struct SequencePoseResult {
        std::uint64_t revision = 0;
        float time = 0;
        bool playing = false;
        std::shared_ptr<const preview::GeometryPose> pose;
        std::optional<animation::BonePoseTrace> bone_trace;
        std::optional<asset::BoneTransform> camera;
        localization::Text error;
    };
    class SequenceWorker final {
    public:
        SequenceWorker();
        ~SequenceWorker();
        void submit(SequencePoseRequest);
        void clear();
        std::optional<SequencePoseResult> take();

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
