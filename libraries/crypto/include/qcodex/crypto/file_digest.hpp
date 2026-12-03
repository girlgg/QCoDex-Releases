#pragma once
#include <qcodex/io/read_only_file.hpp>
#include <functional>

namespace qcodex::crypto {
    /**
     * @brief 文件摘要读取进度，completed 和 total 的单位均为字节。
     */
    using HashProgress = std::function<void(std::uint64_t completed, std::uint64_t total)>;

    /**
     * @brief 直接读取原始文件 lease，读前和读后均核验观察值。
     * @return 完整读取并复核后返回 true 并发布摘要；失败或取消不修改输出字符串。
     * @note progress 可能已经报告消费前缀，不表示摘要已发布。
     */
    bool sha256_file(const io::ReadOnlyFile &,
        std::string &,
        diagnostics::Failure &,
        std::stop_token cancel = {},
        const HashProgress &progress = {});
} // namespace qcodex::crypto
