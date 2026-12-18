#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/preview/session.hpp>

namespace qcodex::preview {
    /// @brief 冻结预览归档包含原生模型/动画元数据及逐 mesh 材质来源；材质选择项或输入布局变化时须重读来源。
    inline constexpr std::uint32_t document_format_version = 175;
    /**
     * @brief 预览文档格式版本、字节长度及完整内容摘要。
     */
    struct DocumentInfo {
        std::uint32_t version = document_format_version;
        std::uint64_t bytes = 0;
        std::string sha256;
    };
    /**
     * @brief 读取后的冻结预览快照与归档信息。
     */
    struct Document {
        std::shared_ptr<const Snapshot> snapshot;
        DocumentInfo info;
    };
    /**
     * @brief 把自包含冻结值写为预览文档，来源收据路径仅作元数据，不作为加载时隐式输入。
     */
    bool save_document(
        const std::filesystem::path &, const Snapshot &, DocumentInfo &, diagnostics::Failure &, std::stop_token = {});
    /**
     * @brief 从归档读取冻结值，所加载 lease 保护实际打开的归档物理输入。
     */
    bool read_document(const std::filesystem::path &, Document &, diagnostics::Failure &, std::stop_token = {});
} // namespace qcodex::preview
