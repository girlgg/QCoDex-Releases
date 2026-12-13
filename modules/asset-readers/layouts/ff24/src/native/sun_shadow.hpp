#pragma once

#include "serialization/content.hpp"
#include <qcodex/asset/scene.hpp>

namespace qcodex::asset_readers::ff24::native {
    /** @brief 已核验的分区阴影根项。树范围相对于分区的原字节流。 */
    struct SunShadowZoneRoot {
        std::uint32_t index, offset, size, extent, encoding;
    };

    /** @brief 分区阴影的原候选表及其拥有的原始字节流。 */
    struct SunShadowZone {
        std::vector<SunShadowZoneRoot> roots;
        Bytes payload;
        std::optional<asset::AssetRef> source;
        std::uint32_t declared_bytes = 0;
        std::uint16_t streaming_key = 0;
        std::uint8_t candidate = 0;

        /// @brief 036fce40 转换字节序后，02537d60 对 FF 组始终返回启用。
        bool unconditionally_active() const {
            return (streaming_key >> 8) == 0xffu;
        }
    };

    struct SunShadowStreamRoot {
        std::uint32_t index = 0;
        /// @brief 树跨度借用分区正文，来源指针借用传入的分区描述。
        std::array<std::pair<ByteSpan, const SunShadowZone *>, 4> trees;
    };

    /// @brief 读取分区 +0x98 的原始声明和范围。空引用返回空值。
    bool read_sun_shadow_zone(const serialization::Memory &memory,
        std::size_t zone,
        std::optional<SunShadowZone> &output,
        diagnostics::Failure &failure);

    /// @brief 将普通预览已取得且原生条件恒启用的树按原 0/1 优先、2 回退规则排列。
    bool select_sun_shadow_stream_roots(std::span<const SunShadowZone> zones,
        std::uint32_t root_count,
        std::uint32_t lanes,
        std::vector<SunShadowStreamRoot> &output,
        diagnostics::Failure &failure);

    /// @brief 从 World 的来源布局和阴影头计算源地图单位到 UV 与原轴向深度的仿射投影。
    bool sun_shadow_projection(const iw_fastfile::RecordLayout &layout,
        ByteSpan header,
        std::array<std::array<float, 4>, 3> &projection,
        float &span,
        diagnostics::Failure &failure);

    /**
     * @brief 将 World 内联树和实际选中的分区树转换为共享场景遮挡深度。
     * @note 空 World 输入返回空结果。场景发布时由调用者复核 World 与实际消费的分区来源。
     */
    bool read_world_sun_depth(const serialization::Memory &memory,
        std::size_t world,
        const asset::AssetRef &source,
        std::span<const SunShadowZone> zones,
        std::optional<asset::SceneProjectedSunDepth> &output,
        diagnostics::Failure &failure,
        std::stop_token stop);
}
