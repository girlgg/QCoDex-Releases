#pragma once

#include <qcodex/diagnostics/failure.hpp>
#include <filesystem>
#include <functional>
#include <stop_token>
#include <vector>

namespace qcodex::application {
    /// @brief GitHub 已公开、可校验的 Windows x64 便携包。
    struct ReleasePackage {
        std::string version, page_url, download_url, sha256;
        std::uint64_t size = 0;
        bool preview = false;
    };

    /// @brief 读取官方发布列表并按版本降序输出确实可下载的新版。
    bool newer_releases(std::string_view current,
        std::vector<ReleasePackage> &,
        bool &missing_package,
        diagnostics::Failure &,
        std::stop_token);

    /// @brief 使用官方发布的大小和摘要定位本地 ZIP，文件名可由用户改动。
    bool match_release_archive(const std::filesystem::path &,
        const std::vector<ReleasePackage> &,
        ReleasePackage &,
        diagnostics::Failure &,
        std::stop_token);

    /// @brief 在调用者线程下载到缓存，按实际完成字节报告进度。
    bool download_release(const ReleasePackage &,
        const std::filesystem::path &destination,
        const std::function<void(std::uint64_t, std::uint64_t)> &,
        diagnostics::Failure &,
        std::stop_token);
}
