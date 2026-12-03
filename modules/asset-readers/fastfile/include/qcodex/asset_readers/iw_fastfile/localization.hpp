#pragma once
#include <string_view>

namespace qcodex::asset_readers::iw_fastfile {
    /** @brief 返回已核验 IW 语言包命名空间的语言；未知命名空间不推断。
     * @note eng / sch 的归属由相同本地化键的双语记录核验；此函数只解释命名空间，
     * 调用者仍须核验包、记录键和来源租约。音频包语言不等于实际语音语言。
     */
    inline std::string_view localization_language(std::string_view package) {
        const auto separator = package.find('_');
        const auto language = package.substr(0, separator);
        if (separator != std::string_view::npos && language == "eng") {
            return "en";
        }
        if (separator != std::string_view::npos && language == "sch") {
            return "zh-Hans";
        }
        return {};
    }
}
