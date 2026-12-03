#pragma once
#include <qcodex/material/bundle.hpp>
namespace qcodex::material_library {
    /// @brief 借用内置声明视图；与完整资源包共享进程生命周期的只读文本。
    const material::Bundle &material_declarations();
    /// @brief 借用完整内置资源包；静态存储存活至进程结束，复制 Bundle 只复制视图和元数据。
    const material::Bundle &material_bundle();
}
