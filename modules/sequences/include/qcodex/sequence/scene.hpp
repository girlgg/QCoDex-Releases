#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/sequence/project.hpp>

namespace qcodex::sequence {
    /**
     * @brief 序列对象和其不可变组装模型的共享所有权。
     */
    struct ObjectSource {
        std::uint64_t id;
        std::shared_ptr<const composition::ModelDocument> model;
    };
    /**
     * @brief 对象在统一骨架中的来源位置、映射和动画范围。
     */
    struct ObjectRig {
        std::uint64_t id = 0;
        std::size_t source = 0;
        std::optional<std::uint32_t> root;
        std::vector<std::uint32_t> bone_map, bones;
        std::vector<composition::AnimationScope> scopes;
        asset::BoneTransform local, reference;
        std::optional<std::uint32_t> mount_bone;
    };
    /**
     * @brief 组装完成的共享骨架与全部来源所有权，verify 继续核验原始输入。
     * @note 只保存普通组装值，组装和播放实现属于 Sequences。
     */
    struct Scene {
        asset::SkeletonData skeleton;
        std::vector<ObjectSource> sources;
        /// @note 父对象先于子对象排列，不依赖文档原始次序。
        std::vector<ObjectRig> objects;
        /// @brief 可供整个组装绑定的原生骨骼索引；挂载到同标识父骨的根由父骨驱动。
        std::vector<std::uint32_t> binding_bones;
        /// @brief 合并层级的父骨索引，包含对象根与武器等跨对象挂接。
        std::vector<std::optional<std::uint32_t>> bone_parents;
        std::vector<asset::DataDiagnostic> diagnostics;
        bool verify(diagnostics::Failure &operation_failure) const {
            for (const auto &source : sources) {
                if (!source.model) {
                    operation_failure = diagnostics::Failure{"invalid_sequence",
                        qcodex::localization::message("message.scene.sequence_model_source_missing")};
                    return false;
                }
                if (!source.model->verify(operation_failure)) {
                    return false;
                }
            }
            return true;
        }
    };
}
