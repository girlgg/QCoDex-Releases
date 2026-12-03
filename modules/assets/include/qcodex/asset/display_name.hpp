#pragma once
#include <qcodex/asset/source.hpp>
#include <string>
#include <string_view>

namespace qcodex::asset {
    /**
     * @brief 仅为显示截取最后一个路径分隔符之后的文本，不修改来源标签、键或骨骼 identifier。
     * @note 只影响显示，来源标签、键及骨骼 identifier 保留完整值。
     */
    inline std::string display_name(std::string_view name) {
        const auto split = name.find_last_of("/\\");
        return std::string(split == std::string_view::npos ? name : name.substr(split + 1));
    }
    /** @brief 合并一条已核验语言的名称证据；同语言冲突保持诊断，成功证据不被其他失败候选覆盖。
     * @note 空语言只保留未绑定证据；不推断语言，不改变原始键或来源引用。
     */
    inline void merge_display_name(DisplayNames &names,
        std::string_view language,
        std::optional<DisplayNameText> text,
        std::optional<DataDiagnostic> error = {}) {
        if (!language.starts_with("zh") && !language.starts_with("en")) {
            if (text && !text->text.empty() && !error) {
                names.unbound.push_back(std::move(*text));
            }
            return;
        }
        auto &translation = language.starts_with("zh") ? names.chinese : names.english;
        auto &diagnostic = language.starts_with("zh") ? names.chinese_error : names.english_error;
        if (diagnostic && diagnostic->code == "localize_language_conflict") {
            return;
        }
        if (error || !text || text->text.empty()) {
            if (!translation) {
                diagnostic = error ? std::move(error)
                                   : std::optional{DataDiagnostic{
                                         "localize_text_missing", "Localization record has no nonempty display text"}};
            }
            return;
        }
        if (translation && translation->text != text->text) {
            translation.reset();
            diagnostic = DataDiagnostic{"localize_language_conflict",
                "The same localization key has conflicting text in the requested language"};
            return;
        }
        translation = std::move(text);
        diagnostic.reset();
    }
    /**
     * @brief 按指定语言选择已确认文本；目标语言缺失时回退内部名和原始键。
     * @note 只返回展示副本，不修改名称证据、来源引用或组装绑定。
     */
    inline std::string preferred_display_name(
        const DisplayNames &names, std::string_view fallback = {}, std::string_view language = "zh") {
        const bool chinese = language.starts_with("zh");
        const auto &first = chinese ? names.chinese : names.english;
        if (first && !first->text.empty()) {
            return first->text;
        }
        return names.internal_name.empty() ? std::string(fallback) : names.internal_name;
    }

}
