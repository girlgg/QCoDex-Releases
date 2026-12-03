#pragma once
#include <qcodex/settings/downloads.hpp>
#include <qcodex/http/http.hpp>
namespace qcodex::application {
    /// @brief 将已校验的网络参数应用到 HTTP 装配值；MiB/s 转为字节/秒，保留其他运行参数，不执行网络请求。
    void apply_download_configuration(const settings::NetworkOptions &, http::Configuration &);
}
