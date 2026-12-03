#pragma once
#include <qcodex/material/bundle.hpp>
namespace qcodex::asset_readers {
    /**
     * @brief 借用显式登记的原生程序输入声明及共享本机程序规范。
     * @note 不解释或执行匹配规则；共享算法及 HLSL 继续由材质库拥有。
     */
    const material::Bundle &material_declarations();
}
