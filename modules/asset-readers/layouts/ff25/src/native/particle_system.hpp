#pragma once
#include "fastfile/package.hpp"
#include "models.hpp"
#include <qcodex/asset/scene.hpp>
#include <qcodex/material/program_inputs.hpp>
#include <qcodex/asset_readers/iw_fastfile/world_effects.hpp>

namespace qcodex::asset_readers::ff25::native {
    class MaterialReader;
    class CdnStore;
    /// @brief 读取独立粒子根、可执行子定义及其真实图像，生成共享模型及动态放置的预览场景。
    bool particle_preview(const source::SourceContext &,
        const asset::AssetRef &,
        const fastfile::PackageLoader &,
        const catalog::IReferences *,
        const material::IProgramInputsResolver &,
        CdnStore &,
        const asset::SceneReadOptions &,
        asset::GeometryPreviewSource &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 检查已物化的单个定义，保留不可绘制的组件及其诊断，不解析外部候选。
    bool inspect_particle_components(const fastfile::PackageGraph &,
        fastfile::zone::View,
        std::uint64_t,
        asset::ParticleRecord &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 从目录发生项直接读取定义及有序引用，不打开地图或加载图像。
    bool inspect_particles(const source::SourceContext &,
        const asset::AssetRef &,
        const fastfile::PackageLoader &,
        const catalog::IReferences *,
        const material::IProgramInputsResolver *,
        std::shared_ptr<const asset::SourceRecord> &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 原生系统引用。读取期间借用已固定的包图及引用槽。
    struct EffectReference {
        fastfile::zone::View owner;
        /// @brief 目录根没有引用槽，owner 本身即经过发生项核验的定义。
        std::optional<std::size_t> slot;
        std::uint64_t key;
    };
    struct ParticleInspection;
    /// @brief 先解析每个引用槽再按本图的实际 View 共享定义，返回与输入等长的表内序号。
    bool read_particle_definitions(const fastfile::PackageGraph &,
        std::span<const EffectReference>,
        std::uint64_t table,
        MaterialReader &,
        asset::SceneGeometry &,
        const ModelStreamReader &stream,
        std::vector<std::uint64_t> &ids,
        diagnostics::Failure &,
        std::stop_token,
        const SceneModelCoverage *target = nullptr,
        asset::ParticleDependencies *report = nullptr,
        ParticleInspection *inspection = nullptr);
}
