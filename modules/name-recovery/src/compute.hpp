#pragma once
#include <qcodex/recovery/search.hpp>
namespace qcodex::vulkan {
    class Buffer;
}
namespace qcodex::recovery {
    /// @brief 单个搜索计划独占的映射缓冲，按 fence 串行复用，不跨任务共享。
    struct Buffers {
        std::shared_ptr<vulkan::Buffer> input, output;
    };
    /// @brief 独占本轮绑定，GPU 处理前半片时调用方可同步处理另一半。
    bool dispatch(Buffers &,
        render::DeviceCache &,
        std::span<const names::Key>,
        std::span<const std::string>,
        std::span<const names::Key>,
        const std::function<void()> &,
        std::vector<std::uint32_t> &,
        diagnostics::Failure &,
        std::stop_token);
}
