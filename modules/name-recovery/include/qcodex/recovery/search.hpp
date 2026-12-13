#pragma once
#include <qcodex/names/dictionary.hpp>
#include <memory>
#include <set>
#include <atomic>
#include <filesystem>
namespace qcodex::render {
    class DeviceCache;
}
namespace qcodex::recovery {
    /// @brief 一个格式域和资产类型的去重语料，目标仅含未解决名称键。
    struct Corpus {
        std::set<std::string> seeds;
        std::set<names::Key> targets;
    };
    /// @brief 搜索命中，交付后仍需独立复算和核对资产。
    struct Hit {
        names::Key key;
        std::string name;
    };
    /// @brief 启动时冻结的计算范围，类型名或类型 ID 可留空。
    struct Options {
        std::string type, suffix;
        unsigned workers = 4, tail_limit = 256, rounds = 3;
    };
    /// @brief 后台任务共享的控制和计数，暂停只在分片边界生效。
    struct Progress {
        Options options;
        std::optional<names::Identity> expected;
        std::filesystem::path cache;
        std::atomic_uint64_t resumed = 0, groups = 0, completed = 0;
        std::atomic_bool paused = false;
        std::atomic_uint64_t cpu = 0, gpu = 0, targets = 0, hits = 0;
        std::atomic_bool fallback = false;
    };
    /// @brief 字节规则由提供方声明，仅在普通资产域的 ASCII 片段使用分段计算。
    using Hash = names::Key (*)(std::string_view);
    /// @brief 已完成的正向前缀区间与命中组合序号，只在完整分片后保存。
    struct Resume {
        std::uint64_t next = 0;
        std::vector<std::uint64_t> indices;
        std::function<void()> save;
    };
    /// @brief 按目标大小选择直接枚举或反推，设备为空时仅使用 CPU。
    bool search(const Corpus &,
        Hash,
        render::DeviceCache *,
        Progress &,
        Resume &,
        std::vector<Hit> &,
        diagnostics::Failure &,
        std::stop_token);
}
