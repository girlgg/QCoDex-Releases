#pragma once
#include <qcodex/io/read_only_file.hpp>
#include <memory>
namespace qcodex::asset_readers::iw_fastfile {
    /** @brief 按 FF24/25 已有头部估算目录解析驻留预算；只读头和元数据字段，不读取 BODY。
     * @param[out] bytes 包含容器扩容、原生目录和补丁目标的保守预算；单个超预算输入必须独占执行。
     */
    bool index_memory(const io::ReadOnlyFile &file,
        const io::ReadOnlyFile *patch,
        std::uint64_t &bytes,
        diagnostics::Failure &,
        std::stop_token);
}
