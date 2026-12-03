#pragma once
#include <qcodex/localization/message.hpp>
#include <string>
#include <string_view>
#include <initializer_list>
namespace qcodex::asset {
    /**
     * @brief 领域数据局部不可用的错误码与说明，与整个调用的失败状态分开保存。
     */
    struct DataDiagnostic {
        std::string code;
        localization::Text message;
        bool operator==(const DataDiagnostic &) const = default;
    };
    /// @note 只有内容失败可隔离；取消、输入变化、IO、分配限制及实现缺陷仍中止整个请求。
    inline bool isolatable_content_error(std::string_view code) {
        for (const auto value : {"semantic_unknown",
                 "dependency_unresolved",
                 "unsupported_layout",
                 "unsupported_asset",
                 "unsupported_geometry",
                 "unsupported_skin",
                 "invalid_geometry",
                 "invalid_content",
                 "invalid_input",
                 "object-bounds",
                 "input_missing",
                 "missing_input",
                 "missing_dependency",
                 "missing_stream",
                 "no_geometry_declared",
                 "migration_pending",
                 "unimplemented-reader",
                 "geometry_unavailable",
                 "skeleton_unavailable",
                 "required_input_missing",
                 "unsupported_material",
                 "shader_unavailable",
                 "unsupported_shader"}) {
            if (code == value) {
                return true;
            }
        }
        return false;
    }
}
