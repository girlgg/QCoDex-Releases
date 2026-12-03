#pragma once
#include <qcodex/sequences/scene.hpp>
#include <map>
namespace qcodex::sequence {
    /**
     * @brief 已准备的原始模型、动画或组装来源及显示标签。
     */
    struct PreparedSource {
        std::shared_ptr<const asset::SourceModel> model;
        std::shared_ptr<const asset::SourceAnimation> animation;
        std::shared_ptr<const composition::ModelDocument> composition;
        std::string label;
    };
    /**
     * @brief 一次序列准备的身份、完整来源、共享场景与可用动画集合。
     */
    struct PreparedScene {
        source::FormatIdentity identity;
        std::string registration, scene_key;
        std::map<std::string, std::shared_ptr<const composition::ModelDocument>> bundles;
        std::map<std::string, std::shared_ptr<const asset::SourceAnimation>> animations;
        std::shared_ptr<const Scene> scene;
        std::shared_ptr<const Playback> playback;
    };
}
