#pragma once
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace qcodex::localization {
    /** @brief 应用装配的语言 ID、本地名称和只读 QM 路径（可使用 Qt 资源路径）。 */
    struct Language {
        std::string id;
        std::string native_name;
        std::string path;
    };
    /** @brief 加载后只读的 Qt 翻译目录；应用在工作线程启动前创建，结清工作后销毁。 */
    class Catalog final {
    public:
        explicit Catalog(std::vector<Language> languages);
        ~Catalog();
        Catalog(const Catalog &) = delete;
        Catalog &operator=(const Catalog &) = delete;
        std::string lookup(std::string_view id, std::string_view language, int count) const;
        const std::vector<Language> &languages() const;

    private:
        struct Storage;
        std::unique_ptr<Storage> storage;
    };
    /** @brief 启动 / 关闭边界绑定应用持有的目录；工作期间不得替换或销毁。 */
    void bind_catalog(const Catalog *catalog);
    const std::vector<Language> &languages();
    bool has_language(std::string_view id);
    /** @brief 用 QLocale 解释 OS 偏好；产品把所有中文变体映射到 zh-Hans，未支持则英文。 */
    std::string match_languages(const std::vector<std::string> &candidates);
}
