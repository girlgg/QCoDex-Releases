#pragma once
#include <qcodex/materials/programs.hpp>

namespace qcodex::materials::declarations {
    /// @brief 装载领域声明并按入口容量展开字段，同时保存各选择项拥有的字段名。
    bool load_assembly(const std::map<std::string, std::string_view, std::less<>> &files,
        Declaration &manifest,
        diagnostics::Failure &failure);
    /// @brief 按规范变体裁剪未使用的字段；目录读取时保留完整声明。
    bool specialize(Declaration &manifest, std::string_view variant, diagnostics::Failure &failure);
}
