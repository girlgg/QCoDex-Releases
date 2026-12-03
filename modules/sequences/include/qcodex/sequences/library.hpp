#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/sequence/project.hpp>
#include <string_view>
#include <filesystem>
#include <stop_token>

namespace qcodex::sequence {
    /**
     * @brief 实际读取的序列文档和逐文档错误，不丢弃其他有效文档。
     * @note 只保存用户文档，不存目录缓存或预览 / GPU 状态。
     */
    struct Scan {
        std::vector<Document> documents;
        std::vector<localization::Text> errors;
    };
    bool canonical_project(const Project &, std::string &operation_output, diagnostics::Failure &operation_failure);
    bool canonical_source(
        const composition::ModelSource &, std::string &operation_output, diagnostics::Failure &operation_failure);
    /// @brief 解析完整来源 JSON 片段并校验选择；成功后才替换输出，不借用输入文本。
    bool parse_source(
        std::string_view, composition::ModelSource &operation_output, diagnostics::Failure &operation_failure);
    bool read_import(const std::filesystem::path &,
        Document &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
    /**
     * @brief 用户序列文档的读取、创建和原子保存入口，独立于缓存版本。
     */
    class Library final {
    public:
        explicit Library(std::filesystem::path root) : root(std::move(root)) {}

        bool scan(Scan &operation_output, diagnostics::Failure &operation_failure, std::stop_token = {}) const;
        bool read(std::string_view id,
            Document &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool create(std::string name,
            Project,
            Document &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool save(std::string_view id,
            const Project &,
            Document &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool rename(std::string_view id,
            std::string name,
            Document &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool remove(std::string_view id, diagnostics::Failure &operation_failure, std::stop_token = {}) const;

    private:
        bool path(
            std::string_view, std::filesystem::path &operation_output, diagnostics::Failure &operation_failure) const;
        bool check_root(
            bool create, std::filesystem::path &operation_output, diagnostics::Failure &operation_failure) const;
        bool replace(const Document &, diagnostics::Failure &operation_failure, std::stop_token) const;

        std::filesystem::path root;
    };
} // namespace qcodex::sequence
