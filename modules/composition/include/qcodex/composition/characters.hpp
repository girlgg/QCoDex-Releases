#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/asset/names.hpp>
#include <qcodex/composition/model.hpp>

namespace qcodex::composition {
    /**
     * @brief 提供方声明的角色部件槽，不从显示名称猜测绑定。
     */
    enum class CharacterSlot {
        head,
        head_frontend,
        body,
        body_frontend,
        viewhands,
        viewlegs,
        /// @brief 来源声明的可选附加模型，与头身共同核验和组装。
        auxiliary
    };
    /**
     * @brief 角色或武器部件解析的实际结果，分别保留缺定义、缺输入和未支持。
     */
    enum class ComponentStatus {
        resolved,
        unresolved,
        missing_definition,
        unsupported,
        missing_cdn
    };
    /**
     * @brief 名单关联采用的已证明正文或经核验哈希匹配证据。
     */
    enum class RosterEvidence {
        proven_body,
        verified_hash_match
    };
    /**
     * @brief 角色槽的原始引用、可用 AssetRef 和解析诊断。
     */
    struct CharacterComponent {
        CharacterSlot slot;
        std::optional<asset::AssetRef> asset;
        std::optional<std::uint64_t> reference;
        std::optional<std::string> name, asset_id;
        ComponentStatus status = ComponentStatus::unresolved;
        std::optional<asset::DataDiagnostic> diagnostic;
        RosterEvidence evidence = RosterEvidence::proven_body;
        std::string provenance;
        /// @brief 非空表示有序别名候选。reference 保留模型键，同槽同别名按来源行序存放。
        std::optional<std::uint64_t> alias_key;
    };
    /**
     * @brief 标准预览明确选定的头身及可选附加模型资产标识。
     */
    struct CharacterPair {
        std::string head_asset_id, body_asset_id;
        /// @brief 已配置并解析的附加模型；缺失配置为空，解析失败不发布整个组合。
        std::optional<std::string> auxiliary_asset_id;
        bool operator==(const CharacterPair &) const = default;
    };
    /**
     * @brief 实际可用的标准 / 变体头身组合及变体配置状态。
     */
    struct CharacterPreviews {
        std::optional<CharacterPair> standard, variant;
        bool variant_configured = false;
        bool operator==(const CharacterPreviews &) const = default;
    };
    /**
     * @brief 角色皮肤的稳定身份、名称证据和原生数组位置。
     */
    struct CharacterSkin {
        asset::DisplayNames names;
        std::string identity;
        std::optional<std::string> name;
        std::optional<std::uint32_t> array_index;
        bool default_for_gender = false;
        std::vector<CharacterComponent> components;
        CharacterPreviews previews;
        std::vector<asset::DataDiagnostic> diagnostics;
    };
    /**
     * @brief 带原始资产与输入摘要的角色名单条目。
     */
    struct Character {
        asset::AssetRef asset;
        std::string input_sha256;
        asset::DisplayNames names;
        std::string identity;
        std::optional<std::string> display_name, codename, gender, default_skin;
        std::uint64_t ordinal = 0;
        std::vector<CharacterSkin> skins;
        std::vector<asset::DataDiagnostic> diagnostics;
        RosterEvidence evidence = RosterEvidence::proven_body;
    };
    /**
     * @brief 某名单分支无法准备的原因及可行恢复说明。
     */
    struct RosterBlocked {
        std::string branch;
        localization::Text reason, recovery;
    };
    /**
     * @brief 角色名单及其全部来源收据、名称查找和目录代次。
     */
    struct Characters : asset::SourceReceipt {
        std::vector<asset::SourceReceipt> name_sources;
        std::vector<asset::DisplayNameLookup> name_lookups;
        asset::AssetRef anchor;
        std::uint64_t catalog_generation = 0;
        std::vector<Character> characters;
        std::vector<RosterBlocked> blocked;
        /// @brief 本次实际读取使用的显式 profile 及手部来源；不代表游戏当前 active mode。
        CharacterCustomization customization;
    };
    /**
     * @brief 名单读取阶段和进度，total 可未知。
     */
    struct RosterProgress {
        std::string phase;
        localization::Text message;
        std::uint64_t completed = 0;
        std::optional<std::uint64_t> total;
        std::optional<asset::DisplayNameCounts> display_counts;
    };
    using RosterProgressSink = std::function<void(const RosterProgress &)>;
    /**
     * @brief 提供方拥有的角色名单读取与组装合同，重读时继续核验来源和 lease。
     */
    class ICharacters {
    public:
        virtual ~ICharacters() = default;
        /// @brief 对一次新预览按提供方规则选择已核验的候选，返回值由调用方冻结。恢复文档时不重选。
        virtual CharacterPair next_preview(
            const asset::AssetRef &, const CharacterSkin &, const CharacterPair &pair) const {
            return pair;
        }
        virtual bool supports(const source::FormatIdentity &) const = 0;
        virtual std::vector<std::string> root_types(const source::FormatIdentity &) const = 0;
        /// @brief 汇总真实安装成员的根类型，不把导航代表解释为统一格式。
        std::vector<std::string> root_types(const source::SourceContext &context) const {
            std::vector<std::string> result;
            for (const auto &format : context.formats()) {
                for (const auto &type : root_types(format)) {
                    if (std::ranges::find(result, type) == result.end()) {
                        result.push_back(type);
                    }
                }
            }
            return result;
        }
        virtual bool read_asset(const source::SourceContext &,
            const asset::AssetRef &,
            Characters &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const RosterProgressSink &progress = {}) const = 0;
        /** @brief 重读明确选择的 profile 并核验可选手部完整来源；旧格式仅支持空配置。 */
        virtual bool read_asset(const source::SourceContext &context,
            const asset::AssetRef &root,
            const CharacterCustomization &customization,
            Characters &output,
            diagnostics::Failure &failure,
            std::stop_token stop,
            const RosterProgressSink &progress = {}) const {
            if (!customization.validate(failure)) {
                return false;
            }
            if (customization.profile || customization.viewhands) {
                failure = {"unsupported_character_customization",
                    "This provider has no verified character customization profile selection"};
                return false;
            }
            return read_asset(context, root, output, failure, stop, progress);
        }
        virtual bool read(const source::SourceContext &,
            std::string_view root,
            Characters &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const RosterProgressSink &progress = {}) const = 0;
        virtual bool preview(const source::SourceContext &,
            const CharacterSelection &,
            const asset::ModelReadOptions &,
            ModelDocument &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const RosterProgressSink &progress = {}) const = 0;
        virtual bool geometry_preview(const source::SourceContext &context,
            const CharacterSelection &selection,
            const asset::ModelReadOptions &options,
            ModelDocument &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            const RosterProgressSink &progress = {}) const {
            return preview(context, selection, options, operation_output, operation_failure, stop, progress);
        }
    };
}
