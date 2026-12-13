#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace qcodex::localization {
    /** @brief 语言包的持久 ID、母语名称和可匹配的 Windows 显示语言名称。 */
    struct Language {
        std::string id;
        std::string native_name;
        std::vector<std::string> windows_locales;
    };
    /** @brief 准备提交的语言内容，由应用持有直到设置成功保存。 */
    struct LanguageMessages {
        std::string id;
        std::map<std::string, std::string, std::less<>> entries;
    };
    /** @brief 持有语言包索引、英文词条以及当前桌面语言的词条。 */
    class Catalog final {
    public:
        Catalog();
        ~Catalog();
        Catalog(const Catalog &) = delete;
        Catalog &operator=(const Catalog &) = delete;

        /// @brief 绑定到进程前扫描目录并加载必需的英文包；失败时返回诊断。
        bool open(const std::filesystem::path &directory, diagnostics::Failure &failure);
        /// @brief 读取目标语言的全部模块；成功后输出可提交的词条，英文复用已加载的表。
        bool read_language(std::string_view id, LanguageMessages &messages, diagnostics::Failure &failure) const;
        /// @brief 提交已读入的桌面语言并释放上一语言的词条；并发查找仍可完成。
        void select_language(LanguageMessages messages);
        std::string lookup(std::string_view id, std::string_view language, int count) const;
        /// @brief 借用启动时扫描的语言信息；有效期覆盖绑定的进程会话。
        const std::vector<Language> &languages() const;

    private:
        struct Storage;
        std::unique_ptr<Storage> storage;
    };
    /** @brief 启动 / 关闭边界绑定应用持有的目录；工作期间不得替换或销毁。 */
    void bind_catalog(Catalog *catalog);
    const std::vector<Language> &languages();
    bool has_language(std::string_view id);
    /// @brief 按 Windows 显示语言顺序匹配清单声明的名称，找不到时使用英文。
    std::string match_languages(const std::vector<std::string> &candidates);
    /// @brief 准备桌面语言切换；输出仅在成功时可提交。
    bool read_language(std::string_view id, LanguageMessages &messages, diagnostics::Failure &failure);
    /// @brief 提交已准备的语言；用于桌面启动及设置保存成功后的切换。
    void select_language(LanguageMessages messages);
}
