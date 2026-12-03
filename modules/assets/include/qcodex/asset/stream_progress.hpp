#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace qcodex::asset {
    /**
     * @brief 来源流来自本地缓存或网络下载的实际阶段。
     */
    enum class StreamPhase {
        cache,
        download
    };
    /**
     * @brief 来源流进度，completed/total 为字节数，total 可未知。
     */
    struct StreamProgress {
        StreamPhase phase = StreamPhase::download;
        std::uint64_t completed = 0;
        std::optional<std::uint64_t> total;
        std::string current;
    };
    /// @note 在调用方读取 worker 上同步观察；进度不证明解码、来源或发布成功。
    using StreamProgressSink = std::function<void(const StreamProgress &)>;
}
