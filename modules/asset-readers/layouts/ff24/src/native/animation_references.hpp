#pragma once
#include "serialization/content.hpp"
#include <stop_token>

namespace qcodex::asset_readers::ff24::native {
    /** @brief 动画配置中的一条真实 typed 引用；header 是所属 Memory 内偏移，只在其存活期间有效。 */
    struct AnimationReference {
        std::string field;
        std::uint32_t kind = 0;
        std::uint64_t key = 0;
        std::size_t header = 0;
        /// @brief 本次分支的原生条件依据，不将槽序号命名为未经核验的动作名称。
        std::string condition;
        /// @brief 保存引用所属行的原字段；完整 AssetRef 必须由调用方的冻结目录解析。
        Bytes native_fields;
        /// @brief 仅真实 resolve_asset 指针生产者置真；header 此时是目标头，不是原键的字段位置。
        bool typed_pointer = false;
    };
    /** @brief 沿已读取布局投影动画包、手势、blendspace、动画节点和套装包的原序引用。
     * @note 只声明归属与条件，不把包选择当作片段解码；不按名称搜索或选取同键首来源。
     */
    bool animation_references(const serialization::Memory &,
        std::size_t header,
        std::uint32_t kind,
        std::vector<AnimationReference> &,
        diagnostics::Failure &,
        std::stop_token);
}
