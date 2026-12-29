#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/shader/compiler.hpp>
#include <qcodex/memory/budget.hpp>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <mutex>
namespace qcodex::shader {
    /// @brief 两级追加索引。磁盘记录仅在完整校验后进入当前编译器实例的查询表。
    struct DiskIndex {
        struct Extent {
            std::uint64_t offset = 0;
            std::uint32_t size = 0, volume = 0;
        };
        std::mutex mutex;
        /// @brief 同一分卷复用读句柄，定位和读取成对串行，解码与校验不持有此锁。
        std::mutex read_mutex;
        std::unordered_map<std::uint32_t, std::ifstream> readers;
        std::uint64_t cursor = 0;
        std::unordered_map<std::string, std::string> requests;
        std::unordered_map<std::string, Extent> artifacts;
    };
    bool read_artifact(DiskIndex &,
        const std::filesystem::path &,
        const std::shared_ptr<memory::Budget> &,
        std::string_view key,
        std::string_view source_hash,
        const Request &,
        SharedArtifact &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool write_artifact(DiskIndex &,
        const std::filesystem::path &,
        const Artifact &,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::shader
