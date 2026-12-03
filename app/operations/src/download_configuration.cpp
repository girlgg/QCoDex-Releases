#include <qcodex/application/download_configuration.hpp>
namespace qcodex::application {
    void apply_download_configuration(const settings::NetworkOptions &options, http::Configuration &configuration) {
        configuration.concurrency = options.concurrency;
        configuration.proxy = options.proxy_mode == "direct" ? http::ProxyMode::direct
            : options.proxy_mode == "manual"                 ? http::ProxyMode::manual
                                                             : http::ProxyMode::system;
        configuration.proxy_address = options.proxy_address;
        configuration.proxy_bypass = options.proxy_bypass;
        configuration.bytes_per_second = std::uint64_t(options.speed_limit_mib) * 1'048'576;
    }
}
