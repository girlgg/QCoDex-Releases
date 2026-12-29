#pragma once
#include <memory>
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/composition/characters.hpp>

namespace qcodex::composition {
    /**
     * @brief 武器模型主体或附件槽的明确种类。
     */
    enum class WeaponPartSlot {
        weapon_right,
        attachment
    };
    /**
     * @brief 武器部件原始引用与实际解析结果。
     */
    struct WeaponComponent {
        WeaponPartSlot slot = WeaponPartSlot::attachment;
        std::string reference;
        std::optional<std::string> name, asset_id;
        ComponentStatus status = ComponentStatus::unresolved;
        std::optional<asset::DataDiagnostic> diagnostic;
        RosterEvidence evidence = RosterEvidence::proven_body;
        std::string provenance;
        std::optional<asset::AssetRef> asset;
    };
    /** @brief 外观选择的原生依据，零配置、默认装备与明确蓝图分别声明。 */
    enum class WeaponAppearanceOrigin {
        unspecified,
        native_zero,
        default_equipment,
        blueprint
    };
    /**
     * @brief 一种武器外观选择及其部件和可用预览配置。
     */
    struct WeaponAppearance {
        std::string selection;
        std::optional<localization::Text> name;
        std::vector<WeaponComponent> parts;
        std::optional<WeaponSelection> preview;
        WeaponAppearanceOrigin origin = WeaponAppearanceOrigin::unspecified;
    };
    /**
     * @brief 带原始资产与名称证据的武器名单条目。
     */
    struct Weapon {
        asset::AssetRef asset;
        asset::DisplayNames names;
        std::string family;
        std::optional<std::string> display_name, classification;
        std::optional<WeaponAppearance> default_appearance;
        std::vector<WeaponAppearance> default_variants, blueprints;
        std::vector<asset::DataDiagnostic> diagnostics;
        RosterEvidence evidence = RosterEvidence::proven_body;
    };
    /**
     * @brief 武器名单、来源修订及所有输入收据和阻止原因。
     */
    struct Weapons {
        source::FormatIdentity identity;
        std::string input_sha256;
        std::vector<Weapon> weapons;
        std::vector<RosterBlocked> blocked;
        std::vector<asset::SourceReceipt> sources;
        std::optional<names::SnapshotState> name_dictionary;
        std::vector<asset::DisplayNameLookup> name_lookups;
        /// @note 包含被阻止来源已观察的输入，不只记录成功收据。
        std::shared_ptr<const asset::ISourceLease> lease;
        bool verify(diagnostics::Failure &operation_failure) const {
            if (lease) {
                if (!lease->verify(operation_failure)) {
                    return false;
                }
            }
            for (const auto &source : sources) {
                if (source.lease && source.lease != lease) {
                    if (!source.lease->verify(operation_failure)) {
                        return false;
                    }
                }
            }
            return true;
        }
    };
    /**
     * @brief 一个配置选项的稳定 ID、模型选择和不可用原因。
     */
    struct WeaponOption {
        std::string id;
        localization::Text label;
        std::vector<std::string> model_asset_ids;
        std::optional<localization::Text> unavailable;
    };
    /**
     * @brief 武器附件槽、当前选择及其提供方声明选项。
     */
    struct WeaponSlot {
        std::string id;
        localization::Text label;
        std::string selected;
        std::vector<WeaponOption> options;
        std::optional<localization::Text> unavailable;
    };
    /**
     * @brief 保留来源私有配置载荷和 lease 的附件选项结果。
     */
    struct WeaponOptions {
        source::FormatIdentity identity;
        asset::ProviderPayload source;
        std::vector<WeaponSlot> attachment_slots;
        std::shared_ptr<const asset::ISourceLease> lease;
    };
    /// @brief 按外观选择键保存可浏览的配件槽。配置预览仍核验原始来源。
    struct AppearanceSlots {
        std::string selection;
        std::vector<WeaponSlot> slots;
        std::string error_code;
        localization::Text error;
    };
    /// @brief 武器根未生成外观时的原生字段证据。未声明与已读到空键分开记录。
    struct WeaponEvidence {
        std::string reason;
        bool metadata = false;
        std::optional<std::uint64_t> base, viewmodel;
        std::uint32_t other_models = 0, fixed = 0, candidates = 0, blueprints = 0, invalid = 0;
        /// @brief 非零模型字段及未解析引用的位置、原始值和诊断码，不推断未知用途。
        std::vector<std::string> fields;
    };
    /** @brief 一项原生武器定义；默认槽位缺口单独报告，不把模型预览作为读取前提。 */
    struct WeaponDefinition {
        WeaponEvidence evidence;
        Weapons source;
        std::optional<WeaponOptions> defaults;
        std::optional<diagnostics::Failure> defaults_failure;
        std::vector<AppearanceSlots> appearances;
    };
    /**
     * @brief 提供方拥有的武器名单、配置和组装能力合同。
     */
    class IWeapons {
    public:
        virtual ~IWeapons() = default;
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
        /** @brief 读取原生关系及显示名称来源。 */
        virtual bool read_asset(const source::SourceContext &,
            const asset::AssetRef &,
            Weapons &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const RosterProgressSink &progress = {}) const = 0;
        virtual bool read(const source::SourceContext &,
            Weapons &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const RosterProgressSink &progress = {}) const = 0;
        virtual bool preview(const source::SourceContext &,
            const WeaponSelection &,
            const asset::ModelReadOptions &,
            ModelDocument &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const RosterProgressSink &progress = {}) const = 0;
        virtual bool geometry_preview(const source::SourceContext &context,
            const WeaponSelection &selection,
            const asset::ModelReadOptions &options,
            ModelDocument &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            const RosterProgressSink &progress = {}) const {
            return preview(context, selection, options, operation_output, operation_failure, stop, progress);
        }
        virtual bool options(const source::SourceContext &,
            const WeaponSelection &,
            WeaponOptions &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const RosterProgressSink &progress = {}) const = 0;
        virtual bool preview_configuration(const source::SourceContext &,
            const WeaponConfiguration &,
            const asset::ModelReadOptions &,
            ModelDocument &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const RosterProgressSink &progress = {}) const = 0;
        virtual bool geometry_preview_configuration(const source::SourceContext &context,
            const WeaponConfiguration &selection,
            const asset::ModelReadOptions &options,
            ModelDocument &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            const RosterProgressSink &progress = {}) const {
            return preview_configuration(
                context, selection, options, operation_output, operation_failure, stop, progress);
        }
    };
}
