#pragma once

#include "record_layout.hpp"
#include <array>

namespace qcodex::asset_readers::iw_fastfile {
    inline constexpr std::string_view physics_debug_mesh_field = "worldMeshDebugData";
    inline constexpr std::string_view physics_debug_groups[] = {"generalWorldMeshDebugDrawBuffers",
        "characterWorldMeshDebugDrawBuffers",
        "itemWorldMeshDebugDrawBuffers",
        "weaponWorldMeshDebugDrawBuffers",
        "miscWorldMeshDebugDrawBuffers"};
    inline constexpr std::string_view physics_debug_rows[] = {"vertices", "indices", "areas"};
    inline constexpr std::string_view physics_debug_samples[] = {"pmoveSamplePositions",
        "pmoveSampleHitCounts",
        "pmoveSampleTimes",
        "bulletSamplePositions",
        "bulletSampleHitCounts",
        "bulletSampleAverageTimes"};
    inline constexpr std::string_view physics_debug_ff24_children[] = {physics_debug_mesh_field,
        physics_debug_samples[0],
        physics_debug_samples[1],
        physics_debug_samples[2],
        physics_debug_samples[3],
        physics_debug_samples[4],
        physics_debug_samples[5]};

    /// @brief 在所属结构内读取已声明的调试缓冲区。宽度、步长和对齐以字节计。
    struct PhysicsDebugBuffer {
        enum class Element {
            vec3,
            u16,
            f32,
            u8
        };
        std::string_view name;
        std::size_t count_offset = 0, slot = 0, stride = 0, alignment = 0;
        Element element = Element::u8;
    };

    /// @brief 两版物理调试资产共用的结构合同，样本缓冲仅在带已知采样字段的根声明。
    struct PhysicsDebugLayouts {
        RecordLayout root, mesh, row, bounds;
        std::size_t mesh_alignment = 0;
        std::array<PhysicsDebugBuffer, std::size(physics_debug_rows)> row_buffers;
        std::array<PhysicsDebugBuffer, std::size(physics_debug_samples)> sample_buffers;
        bool has_samples = false;
    };

    /// @brief 读取并校验一版物理调试布局，保留声明文本供来源修订计算。
    bool read_physics_debug_layouts(const std::filesystem::path &config,
        const std::filesystem::path &executable_directory,
        std::string_view filename,
        bool has_samples,
        std::string &text,
        PhysicsDebugLayouts &output,
        diagnostics::Failure &failure);
}
