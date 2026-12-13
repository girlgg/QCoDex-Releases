#pragma once
#include <qcodex/source/context.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/export/contracts.hpp>
#include <qcodex/preview/binding.hpp>
#include <memory>
namespace qcodex::asset_readers {
    struct FastFileLayouts;
    source::ProviderDescriptor reader_descriptor();
    /**
     * @brief 创建实际格式探测适配器集合，由调用方接管实现所有权。
     */
    std::vector<std::unique_ptr<source::IFormatAdapter>> create_format_adapters(const FastFileLayouts &);
    /**
     * @brief 返回提供方拥有的类型 / 导出合同声明，在装配时核对实际工厂。
     */
    std::vector<exporting::Binding> export_bindings();
    /**
     * @brief 返回提供方拥有的类型 / 预览合同声明，在装配时核对输入与视图。
     */
    std::vector<preview::Binding> preview_bindings();
}
