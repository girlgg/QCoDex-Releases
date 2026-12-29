#include <qcodex/diagnostics/failure.hpp>
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stop_token>
#include <string>
#include <vector>

namespace qcodex::render {
    /**
     * @brief 一个环境贴图 mip 的尺寸与 RGBA16 字节存储。
     */
    struct EnvironmentMip {
        std::uint32_t width = 0, height = 0;
        std::vector<std::byte> rgba16;
    };
    /**
     * @brief 已准备环境背景、高光 mip 与漫反射球谐系数，保留来源摘要及原始字节数。
     */
    struct Environment {
        std::uint64_t source_bytes = 0;
        std::string source_sha256;
        EnvironmentMip background;
        std::vector<EnvironmentMip> specular;
        /// @note 漫反射值为 Irradiance/PI，实 SH 次序为 0,y,z,x,xy,yz,3z²-1,xz,x²-y²。
        std::array<std::array<float, 4>, 9> diffuse_sh{};
    };
    /// @note 沿用确定性视口卷积，只处理普通值，不持有文件、Qt、提供方或 GPU 状态。
    std::uint16_t environment_half(float);
    bool prepare_environment(std::span<const std::byte>,
        std::uint64_t workspace_bytes,
        Environment &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {},
        int studio = 0);
} // namespace qcodex::render
