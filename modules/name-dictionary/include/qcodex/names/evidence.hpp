#pragma once
#include <qcodex/localization/message.hpp>
#include <string>
#include <string_view>
#include <exception>
#include <optional>
#include <vector>
namespace qcodex::names {
    /**
     * @brief 文件内直接名称、核验哈希匹配或外部映射的证据种类。
     */
    enum class EvidenceKind {
        direct,
        verified_hash_match,
        external_mapping
    };
    inline std::string_view evidence_kind(EvidenceKind value) {
        switch (value) {
        case EvidenceKind::direct:
            return "direct";
        case EvidenceKind::verified_hash_match:
            return "verified_hash_match";
        case EvidenceKind::external_mapping:
            return "external_mapping";
        }
        std::terminate();
    }
    /**
     * @brief 名称证据的域、原始键、核验规则和输入摘要，与词库标签分别记录。
     */
    struct Evidence {
        std::string name;
        EvidenceKind kind = EvidenceKind::direct;
        std::string domain, logical_key, rule, input_sha256;
    };
    /**
     * @brief 显示 / 回退名称与歧义标记及全部有效证据，不修改资产身份。
     */
    struct ResolvedName {
        std::optional<std::string> fallback_name, display_name;
        bool ambiguous = false;
        std::vector<Evidence> evidence;
    };
}
