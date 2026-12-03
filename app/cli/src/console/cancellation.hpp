#pragma once
#include <stop_token>
#include <functional>
#include <memory>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/jobs/task.hpp>
#include <qcodex/catalog/contracts.hpp>
#include <iosfwd>

namespace qcodex::cli {
    void wait_for_task(jobs::TaskView, std::stop_token, std::ostream &progress);
    /** @brief 串行呈现普通目录操作的进度，最多每 100 毫秒更新同一阶段；输出流须覆盖回调寿命。 */
    catalog::CatalogProgressSink catalog_progress(std::ostream &);
    class ConsoleCancellation final {
    public:
        ConsoleCancellation() = default;
        bool initialize(diagnostics::Failure &, std::stop_token parent = {});
        ~ConsoleCancellation();
        ConsoleCancellation(const ConsoleCancellation &) = delete;
        ConsoleCancellation &operator=(const ConsoleCancellation &) = delete;
        std::stop_token token() const;

    private:
        std::stop_source source;
        std::unique_ptr<std::stop_callback<std::function<void()>>> parent, console;
        bool registered = false;
    };
} // namespace qcodex::cli
