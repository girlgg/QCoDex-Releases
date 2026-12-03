#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/memory/budget.hpp>
#include <filesystem>
#include <memory>
#include <stop_token>
#include <string_view>

namespace qcodex::database {
    /**
     * @brief 导出规划使用的文件支持去重集合，独占连接，析构删除其 scratch 文件。
     * @note 串行使用；调用方提供可新建的临时路径。add 的业务输出仅在调用成功后有效。
     */
    class TemporarySet final {
    public:
        TemporarySet();
        static bool open(const std::filesystem::path &,
            std::shared_ptr<memory::Budget>,
            TemporarySet &,
            diagnostics::Failure &,
            std::stop_token = {});
        ~TemporarySet();
        TemporarySet(TemporarySet &&) noexcept;
        TemporarySet &operator=(TemporarySet &&) noexcept;
        bool add(std::string_view, bool &, diagnostics::Failure &);
        bool finish(diagnostics::Failure &);

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
        explicit TemporarySet(std::unique_ptr<Impl>);
    };
} // namespace qcodex::database
