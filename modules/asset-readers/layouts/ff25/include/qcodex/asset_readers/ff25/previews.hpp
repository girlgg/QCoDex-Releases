#pragma once
#include <qcodex/preview/binding.hpp>
namespace qcodex::asset_readers::ff25 {
    /**
     * @brief 返回提供方拥有的类型 / 预览合同声明，在装配时核对输入与视图。
     */
    std::vector<preview::Binding> preview_bindings();
}
