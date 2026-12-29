#pragma once
#include <string_view>
#include <optional>
namespace qcodex::pipeline {
    /// @brief 用户选择的帧编排实现，与绘制技术及来源格式独立。
    enum class Kind {
        qcodex,
        ff,
        bf
    };
    constexpr std::string_view name(Kind kind) {
        switch (kind) {
        case Kind::qcodex:
            return "qcodex";
        case Kind::ff:
            return "ff";
        case Kind::bf:
            return "bf";
        }
        return {};
    }
    constexpr std::optional<Kind> parse_kind(std::string_view value) {
        if (value == "qcodex") {
            return Kind::qcodex;
        }
        if (value == "ff") {
            return Kind::ff;
        }
        if (value == "bf") {
            return Kind::bf;
        }
        return std::nullopt;
    }
}
