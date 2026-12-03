#pragma once

#include <qcodex/source/provider.hpp>
#include <qcodex/source/context.hpp>
#include <memory>

namespace qcodex::asset_readers::ff24 {

    /**
     * @brief 创建此布局的资源格式探测器，不依赖游戏进程。
     */
    [[nodiscard]] std::unique_ptr<source::IFormatAdapter> create_format_adapter();

} // namespace qcodex::asset_readers::ff24
