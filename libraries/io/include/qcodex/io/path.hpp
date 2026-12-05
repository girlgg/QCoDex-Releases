#pragma once
#include <filesystem>
#include <string>
#include <string_view>
#include <qcodex/diagnostics/failure.hpp>

namespace qcodex::io {
    /**
     * @brief 严格把 UTF-8 转成 Windows UTF-16，非法编码通过诊断报告。
     */
    bool decode_utf8(std::string_view, std::wstring &, diagnostics::Failure &);
    /**
     * @brief 把 UTF-16 编码为 UTF-8，非法输入通过诊断报告。
     */
    bool encode_utf16(std::wstring_view, std::string &, diagnostics::Failure &);
    /**
     * @brief 从 UTF-8 文本构造 Windows 路径，校验编码。
     */
    bool decode_path(std::string_view, std::filesystem::path &, diagnostics::Failure &);
    /**
     * @brief 把原生路径编码为 UTF-8，不修改路径指向的文件。
     */
    bool encode_path(const std::filesystem::path &, std::string &, diagnostics::Failure &);
    /**
     * @brief 为 Windows 文件 API 构造调用路径，超出传统限制的绝对路径使用扩展命名空间。
     * @note 调用方继续使用原路径进行身份比较、呈现和序列化。
     */
    bool win32_file_path(const std::filesystem::path &, std::filesystem::path &, diagnostics::Failure &);
    /**
     * @brief 查询跟随链接的文件状态；不存在与查询失败分别表达。
     */
    bool query_status(const std::filesystem::path &, std::filesystem::file_status &, diagnostics::Failure &);
    /**
     * @brief 查询链接自身状态，不把不存在路径当成成功打开的文件。
     */
    bool query_link_status(const std::filesystem::path &, std::filesystem::file_status &, diagnostics::Failure &);
    bool resolve_path(const std::filesystem::path &, std::filesystem::path &, diagnostics::Failure &);
    /// @brief 创建路径及其缺失的父目录，成功时目录可用。
    bool create_directories(const std::filesystem::path &, diagnostics::Failure &);
    /**
     * @brief 比较实际文件身份；bool 输出为是否相同，函数返回值为查询状态。
     */
    bool same_file(const std::filesystem::path &, const std::filesystem::path &, bool &, diagnostics::Failure &);
    bool valid_utf8(std::string_view);
    /**
     * @brief 生成路径比较键，不据此替代原生文件身份核验。
     */
    std::filesystem::path path_key(const std::filesystem::path &);
    /// @brief 将规范路径键编码为拥有的 UTF-8 字符串，用作进程内不透明作用域。
    inline std::string path_scope(const std::filesystem::path &path) {
        const auto key = path_key(path).generic_u8string();
        return {reinterpret_cast<const char *>(key.data()), key.size()};
    }

    bool filename_equals(const std::filesystem::path &, std::wstring_view);
} // namespace qcodex::io
