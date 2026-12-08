#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "cdn.hpp"

namespace qcodex::asset_readers::ff25::native::cdn_cache {
    /** @brief 显式内存回收只移除未被读取持有的索引和回执，析构在缓存锁外执行。 */
    void trim_idle();
    /// @brief 完整 CDN 对象身份；字段按既有规范化 JSON 的键顺序声明，摘要不经过浮点值。
    struct Identity {
        std::string catalog, catalog_sha256, family;
        std::uint8_t flags = 0;
        std::string format_version, key, provider;
        std::size_t size = 0;
        bool operator==(const Identity &) const = default;
    };
    struct Descriptor {
        std::uint64_t key = 0;
        std::size_t wire_size = 0, decoded_size = 0;
        std::uint8_t flags = 0;
        Identity identity;
        std::string url;
    };
    /** @brief 同一次可用 mip 读取的有序缓存包目录及已打开索引。 */
    class ReadSession final {
    public:
        /// @brief 固定一次可用图像读取的包顺序；成功前保留原状态。
        bool prepare(const std::filesystem::path &, bool owned, diagnostics::Failure &, std::stop_token);
        /// @brief 读取结清后核验缓存包成员与已打开索引的来源版本。
        bool verify(diagnostics::Failure &, std::stop_token) const;

    private:
        struct Directory;
        std::shared_ptr<const Directory> directory;
        friend bool read(const std::filesystem::path &,
            const Streams &,
            const Descriptor &,
            bool owned,
            std::optional<CdnData> &,
            diagnostics::Failure &,
            std::stop_token,
            const ReadSession *);
    };
    bool read(const std::filesystem::path &,
        const Streams &,
        const Descriptor &,
        bool owned,
        std::optional<CdnData> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const ReadSession *session = nullptr);
    /**
     * @brief 合并当前已完成下载，封成新的只读原生包；不修改已有包或其来源租约。
     * @note 同目录使用有限合包窗口及跨进程写锁；全部文件关闭并核验后最后发布索引。
     * 单个调用取消不打断其他消费者；完整包提交后的取消不会删除已提交内容。
     * @return 本对象已有相同完整回执或本次新包提交成功时为 true。
     */
    bool publish(const std::filesystem::path &,
        const Descriptor &,
        std::span<const std::uint8_t> wire,
        std::span<const std::uint8_t> decoded,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::asset_readers::ff25::native::cdn_cache
