#pragma once
#include <cstdint>
#include <string>

namespace qcodex::settings {
    /**
     * @brief HTTP 传输参数；speed_limit_mib 为 MiB/s，0 表示不限速。
     */
    struct NetworkOptions {
        std::uint32_t concurrency = 4, speed_limit_mib = 0;
        std::string proxy_mode = "system", proxy_address, proxy_bypass;
        bool operator==(const NetworkOptions &) const = default;
    };
    /// @brief 自动图像补载偏好与网络参数分别建模；合用 downloads.json 单文件原子发布。
    struct DownloadOptions : NetworkOptions {
        bool automatic_images = true;
        bool operator==(const DownloadOptions &) const = default;
    };
}
