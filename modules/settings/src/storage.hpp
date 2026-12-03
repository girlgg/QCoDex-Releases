#pragma once
#include <qcodex/settings/repository.hpp>
namespace qcodex::settings::storage {
    /// @brief 按启动依赖加载；每组完整读取后才更新快照。
    enum class LoadGroup {
        common,
        shaders,
        desktop
    };
    bool read(const std::filesystem::path &, Snapshot &, diagnostics::Failure &, LoadGroup);
    /// @brief 已编码的配置；仅完整编码成功后交给 Repository 原子发布。
    struct EncodedSection {
        std::string name;
        std::string text;
    };
    bool encode(const Section &, EncodedSection &, diagnostics::Failure &);
}
