#pragma once
#include <qcodex/recovery/search.hpp>
#include <qcodex/names/service.hpp>
#include <qcodex/catalog/service.hpp>
namespace qcodex::jobs {
    class Executor;
}
namespace qcodex::application {
    /// @brief 本轮提交的候选样例，来源和复算过的规范键分别保留。
    struct RecoveryExample {
        names::Key key = 0;
        std::string domain, name;
        bool inferred = false;
    };
    /// @brief 本次推算实际产生的提交及有界样例。
    struct RecoveryReport {
        names::Addition publication;
        std::uint64_t inferred = 0, evidence = 0;
        std::vector<RecoveryExample> examples;
    };
    /// @brief 从安装的冻结目录提取目标，重新定位命中并提交给当前词库。
    RecoveryReport recover_names(jobs::Executor &,
        const catalog::Service &,
        const names::DictionaryService &,
        const source::SourceContext &,
        render::DeviceCache *,
        recovery::Progress &,
        std::stop_token);
}
