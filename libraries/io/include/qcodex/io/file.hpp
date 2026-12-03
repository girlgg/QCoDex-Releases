#pragma once
#include <qcodex/io/read_only_file.hpp>
#include <limits>
#include <functional>
#include <string_view>

namespace qcodex::io {
    /**
     * @brief 整文件读取；maximum_bytes 在分配前检查，默认仅受容器容量限制，不按扩展名选择访问策略。
     * @note 路径重载在调用期间持有强只读租约；所有重载读取后 verify，通过后才替换输出。
     */
    bool load_file(const ReadOnlyFile &,
        std::vector<std::byte> &,
        diagnostics::Failure &,
        std::uint64_t maximum_bytes = (std::numeric_limits<std::size_t>::max)(),
        std::stop_token = {});
    bool load_file(const std::filesystem::path &,
        std::vector<std::byte> &,
        diagnostics::Failure &,
        std::uint64_t maximum_bytes = (std::numeric_limits<std::size_t>::max)(),
        std::stop_token = {});
    /**
     * @brief 整文件严格读取 UTF-8，剥离一个起始 UTF-8 BOM，不猜 ANSI 或 UTF-16；保留换行和内嵌 NUL。
     * @note 上限计入 BOM 字节；非法编码、超限、读取或核验失败不替换输出。
     */
    bool load_text_utf8(const ReadOnlyFile &,
        std::string &,
        diagnostics::Failure &,
        std::uint64_t maximum_bytes = (std::numeric_limits<std::size_t>::max)(),
        std::stop_token = {});
    bool load_text_utf8(const std::filesystem::path &,
        std::string &,
        diagnostics::Failure &,
        std::uint64_t maximum_bytes = (std::numeric_limits<std::size_t>::max)(),
        std::stop_token = {});
    /** @brief 普通覆盖写入并关闭，不保证原子性、不隐式 flush；失败可能留下部分文件。 */
    bool save_file(
        const std::filesystem::path &, std::span<const std::byte>, diagnostics::Failure &, std::stop_token = {});
    /** @brief 校验 UTF-8 后普通覆盖保存原字节，不添加 BOM、不转换换行；原子替换使用 publish_atomically。 */
    bool save_text_utf8(const std::filesystem::path &, std::string_view, diagnostics::Failure &, std::stop_token = {});
    /** @brief 消费借用的分块字节；span 仅在同步回调期间有效，false 终止且须填写诊断。 */
    using BlockConsumer = std::function<bool(std::uint64_t, std::span<const std::byte>, diagnostics::Failure &)>;
    /**
     * @brief 使用调用方非空缓冲区遍历指定字节范围，最后一块可短于缓冲区；不分配整文件内存。
     * @note 回调已消费的块不会回滚；失败时 scratch 可能已部分改写。来源最终发布前由业务 verify。
     */
    bool read_blocks(const ReadOnlyFile &,
        std::uint64_t offset,
        std::uint64_t size,
        std::span<std::byte> scratch,
        const BlockConsumer &,
        diagnostics::Failure &,
        std::stop_token = {});
}
