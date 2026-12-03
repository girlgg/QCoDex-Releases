#pragma once
#include <qcodex/export/contracts.hpp>
namespace qcodex::asset_readers::ff24 {
    /**
     * @brief 返回提供方拥有的类型 / 导出合同声明，在装配时核对实际工厂。
     */
    std::vector<exporting::Binding> export_bindings();
}
