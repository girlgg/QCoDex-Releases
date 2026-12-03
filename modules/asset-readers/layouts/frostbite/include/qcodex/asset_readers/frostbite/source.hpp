#pragma once
#include <qcodex/preview/binding.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/source/context.hpp>
namespace qcodex::asset_readers::frostbite {
    /** @brief 已接入的原生类型与共享预览器合同。 */
    std::vector<preview::Binding> preview_bindings();

    /** @brief 创建 Frostbite 安装布局 / TOC 格式适配；不依赖游戏进程或研究数据。 */
    std::unique_ptr<source::IFormatAdapter> create_format_adapter();
    /** @brief 创建 TOC、bundle、CAS 与 EBX 身份目录读取器；具体渲染及导出能力独立声明。 */
    std::unique_ptr<asset::ISourceAdapter> create_source_adapter();
}
