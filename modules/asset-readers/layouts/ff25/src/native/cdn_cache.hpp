#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "cdn.hpp"

namespace qcodex::asset_readers::ff25::native::cdn_cache {
    /** @brief 显式内存回收只移除未被读取持有的索引，析构在缓存锁外执行。 */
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
    /// @brief 仅在可写的应用缓存中导入旧包，原版安装和离线着色器读取禁止调用。
    bool migrate(const std::filesystem::path &, const Streams &, diagnostics::Failure &, std::stop_token);
    /// @brief 将已解码验证的下载按容量追加到原生槽位，提交后不响应迟到的取消。
    bool publish(const std::filesystem::path &,
        const Descriptor &,
        std::span<const std::uint8_t> wire,
        std::span<const std::uint8_t> decoded,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::asset_readers::ff25::native::cdn_cache
