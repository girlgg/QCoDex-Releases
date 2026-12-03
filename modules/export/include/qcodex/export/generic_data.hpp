#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/export/contracts.hpp>
#include <istream>
#include <memory>

namespace qcodex::exporting {
    /**
     * @brief 完整文本正文的自有存储。
     */
    struct TextPayload {
        std::string text;
    }; // Complete UTF-8 body; no newline conversion.
    /**
     * @brief 共享不可变 JSON 正文文本的所有权；writer 核验完整语法并只调整呈现空白。
     */
    struct StructuredPayload {
        std::shared_ptr<const std::string> json_text;
    };
    /**
     * @brief 带声明长度和读取工厂的二进制原始正文能力。
     */
    struct BinaryPayload {
        std::uint64_t declared_bytes = 0;
        std::string representation;
        std::function<bool(std::unique_ptr<std::istream> &, diagnostics::Failure &)> open;
    };
    using GenericPayload = std::variant<TextPayload, StructuredPayload, BinaryPayload>;
    /**
     * @brief 通用导出输入的合同、版本、完整性和实际强类型正文。
     */
    struct GenericInput {
        std::string contract;
        std::uint32_t version = 1;
        bool complete = false;
        GenericPayload payload;
    };
    /**
     * @brief 格式导出的目标预留和记录能力，实际发布由其所属执行所有者管理。
     * @note 准备所有者核验来源和 lease；writer 只接收完整正文与输出事务，不另行查找来源资产。
     */
    class ExportOutput {
    public:
        virtual ~ExportOutput() = default;
        virtual bool reserve(const std::filesystem::path &,
            std::filesystem::path &operation_output,
            diagnostics::Failure &operation_failure) = 0;
        /// @brief 登记已写出的产物及格式拥有的完整 JSON 元数据。
        /// @param[in] metadata_json UTF-8 JSON 值；无元数据使用 null，发布所有者核验完整语法并保留未知字段。
        virtual bool record(const std::filesystem::path &,
            std::string_view role,
            diagnostics::Failure &operation_failure,
            std::string metadata_json) = 0;
    };
} // namespace qcodex::exporting
