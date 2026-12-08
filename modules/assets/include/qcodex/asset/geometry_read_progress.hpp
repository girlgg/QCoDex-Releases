#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace qcodex::asset {
    /// @brief 读取地图或模型时实际执行的阶段，与网络单次传输的字节进度独立。
    enum class GeometryReadPhase {
        source,
        model_geometry,
        surfaces,
        static_models,
        placements,
        dependency_candidates,
        dependency_directories,
        materials,
        material_inputs,
        images,
        vertex_inputs,
        map_environment,
        map_lighting,
        verification
    };

    /// @brief 当前阶段处理的条目数；只有范围已确定时才发布总量。
    struct GeometryReadProgress {
        GeometryReadPhase phase;
        std::uint64_t completed = 0;
        std::optional<std::uint64_t> total;
        /// @brief 正在处理的相对文件名等用户可见说明，可为空。
        std::string current;
    };

    /// @note 在同步读取期间从工作线程通知，计数表示处理进度，发布仍须来源验证。
    using GeometryReadProgressSink = std::function<void(const GeometryReadProgress &)>;
}
