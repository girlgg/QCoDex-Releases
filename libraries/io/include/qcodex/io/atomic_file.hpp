#pragma once
#include <filesystem>
#include <span>
#include <stop_token>
#include <functional>
#include <qcodex/diagnostics/failure.hpp>

namespace qcodex::io {
    /**
     * @brief 将调用方已写完、flush 并关闭的同卷文件原子替换为目标；成功后原路径消失。
     * @note 调用方在重命名前释放拒绝删除的 lease；本函数检查取消，成功后不报告迟到取消。
     */
    bool publish_staged_file(const std::filesystem::path &staged,
        const std::filesystem::path &destination,
        diagnostics::Failure &,
        std::stop_token = {});
    /**
     * @brief 同步写入一段暂存字节；失败时调用方终止生产，不保留 span。
     */
    using StreamWriter = std::function<bool(std::span<const std::byte>, diagnostics::Failure &)>;
    /**
     * @brief 在调用期间通过 writer 逐段生产内容；writer 不能逃逸到异步操作。
     */
    using StreamProducer = std::function<bool(const StreamWriter &, diagnostics::Failure &)>;
    /**
     * @brief 原子重命名前复核来源或业务约束；false 阻止发布并提供诊断。
     */
    using PublishCheck = std::function<bool(diagnostics::Failure &)>;
    /**
     * @brief 写入同目录临时文件并原子替换目标。
     * @return 成功提交为 true；失败或取消提供诊断。
     * @note 同目录暂存写完、flush 并关闭后执行业务复核及重命名；提交范围仅为一个文件。
     * @note 在发布前检查取消与业务复核；原子重命名之后已提交，迟到取消不报告回滚。
     * @note 不提供多文件事务或所有文件系统的断电保证；失败清理暂存文件。
     */
    bool publish_atomically(const std::filesystem::path &,
        std::span<const std::byte>,
        diagnostics::Failure &,
        std::stop_token = {},
        const PublishCheck &check = {});
    /**
     * @brief 通过同步生产回调写临时文件，原子发布为新目标；不覆盖已存在的目标。
     */
    bool publish_new_atomically(const std::filesystem::path &,
        const StreamProducer &,
        diagnostics::Failure &,
        std::stop_token = {},
        const PublishCheck &check = {});
} // namespace qcodex::io
