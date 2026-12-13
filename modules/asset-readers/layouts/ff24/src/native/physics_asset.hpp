#pragma once
#include "tag0.hpp"
#include <qcodex/asset_readers/iw_fastfile/physics_asset_layout.hpp>
#include <qcodex/asset/data.hpp>
#include <qcodex/asset/physics.hpp>

namespace qcodex::asset_readers::ff24::native::physics_asset {
    /// @brief cod23 原生 kind 0 反射库，其注册后的类型表用于已核验的 TCRF。
    inline constexpr std::uint64_t reflection_key = 0x13c03ce1aa6b24f5;

    /** @brief 读取物理系统中已核验的凸体面和刚体参考位置。
     * @note 载荷和反射库由调用方按真实来源读取；结果拥有自身顶点和索引。
     */
    bool read(const iw_fastfile::LegacyPhysicsPayloadLayout &layout,
        ByteSpan payload,
        ByteSpan library,
        const tag0::SourceDocument &reflection,
        asset::ModelPhysics &output,
        diagnostics::Failure &failure,
        std::stop_token stop);

    /// @brief 按载荷原生偏移显示 TAG0 块、ITEM、PTCH 与已核验的 DATA 引用槽。
    asset::DataValue payload_fields(const iw_fastfile::LegacyPhysicsPayloadLayout &, ByteSpan, std::stop_token);

    /** @brief 使用实际反射库展开物理资产的全部源 ITEM、结构和引用，不修补源字节。
     * @param[in] library 实际 kind 0 反射库载荷，用于核对已绑定的 TCRF 类型上下文。
     * @param[out] output 成功时拥有字段和字节，不借用输入。
     */
    bool payload_fields(ByteSpan payload,
        ByteSpan library,
        const tag0::SourceDocument &reflection,
        asset::DataValue &output,
        diagnostics::Failure &failure,
        std::stop_token stop);
}
