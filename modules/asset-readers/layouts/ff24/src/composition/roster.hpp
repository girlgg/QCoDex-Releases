#include <qcodex/cache/contracts.hpp>
#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "../catalog/records.hpp"
#include "roster_names.hpp"
#include <qcodex/catalog/service.hpp>
#include <qcodex/composition/characters.hpp>
#include <qcodex/composition/weapons.hpp>
#include <map>
#include <optional>
#include <set>
namespace qcodex::asset_readers::ff24::roster {
    using Memory = native::serialization::Memory;
    inline constexpr std::uint64_t mask = 0x7fffffffffffffff;
    /** @brief 仅从已核验来源读取人物键反查和武器直接名称，不解析组件、模型或图像。 */
    bool display_names(const catalog_detail::LoadedSource &,
        std::span<const asset::DisplayNameTarget>,
        const roster_names::Tables &,
        asset::SourceDisplayNames &,
        diagnostics::Failure &,
        std::stop_token);
    /** @brief 按来源复用原生准备，交付轻量组装名称及其输入租约。 */
    bool display_names(const std::shared_ptr<cache::ICache> &,
        const source::SourceContext &,
        std::span<const asset::DisplayNameTarget>,
        asset::SourceDisplayNames &,
        diagnostics::Failure &,
        std::stop_token,
        const catalog::IReferences &);
    /** @brief 从原生默认皮肤关联、皮肤 +0x08 或武器 +0x40 token 取得本地化键；无声明时返回零。 */
    bool localization_key(
        const catalog_detail::LoadedSource &, const asset::AssetRef &, std::uint64_t &, diagnostics::Failure &);
    bool entries(const catalog::ReadSession &,
        std::uint32_t,
        std::vector<catalog::CatalogEntry> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        std::optional<catalog::NameKeyFilter> key_filter = {});
    bool key(const Memory &,
        std::size_t,
        std::uint32_t,
        std::uint64_t &operation_output,
        diagnostics::Failure &operation_failure);
    bool direct_name(const Memory &,
        std::size_t,
        std::optional<std::string> &operation_output,
        diagnostics::Failure &operation_failure);
    std::uint64_t name_hash(std::string_view);
    std::string folded(std::string);
    class Names {
    public:
        Names() = default;
        static bool open(
            const Memory &, Names &operation_output, diagnostics::Failure &operation_failure, std::stop_token);
        std::optional<std::string> get(std::uint64_t) const;

    private:
        std::map<std::uint64_t, std::optional<std::string>> values;
    };
    class Models {
    public:
        Models() = default;
        static bool open(const catalog::ReadSession &,
            Models &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            bool referenced_only = false);
        bool character(composition::CharacterSlot,
            std::uint64_t,
            std::string,
            composition::CharacterComponent &operation_output,
            diagnostics::Failure &operation_failure,
            const asset::AssetRef *explicit_source = nullptr) const;
        bool weapon(composition::WeaponPartSlot,
            std::uint64_t,
            std::string,
            composition::WeaponComponent &operation_output,
            diagnostics::Failure &operation_failure) const;
        /** @brief typed9 实指针按同来源且相同已读对象绑定；占位引用才使用显式选择或全目录唯一实定义。 */
        bool native_character(const catalog_detail::LoadedSource &,
            std::size_t header,
            composition::CharacterSlot,
            std::string,
            composition::CharacterComponent &,
            diagnostics::Failure &,
            const asset::AssetRef *explicit_source = nullptr) const;
        bool native_weapon(const catalog_detail::LoadedSource &,
            std::size_t header,
            composition::WeaponPartSlot,
            std::string,
            composition::WeaponComponent &,
            diagnostics::Failure &,
            const asset::AssetRef *explicit_source = nullptr) const;

    private:
        bool remember(catalog::CatalogEntry, diagnostics::Failure &operation_failure) const;
        const catalog::ReadSession *view = nullptr;
        std::stop_token stop;
        mutable std::map<std::uint64_t, catalog::CatalogEntry> values;
        mutable std::map<std::uint64_t, std::set<std::string>> alternatives;
        mutable std::set<std::uint64_t> resolved;
    };
    /** @brief 当前来源的不可变记录、名称反查与按需模型绑定；模型查找结果在来源根之间复用。 */
    struct PreparedSource {
        std::shared_ptr<const catalog_detail::LoadedSource> records;
        Names names;
        Models models;
    };
    bool characters(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &,
        const catalog::ReadSession &,
        std::string_view,
        composition::Characters &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const composition::RosterProgressSink &,
        const asset::AssetRef *selected = nullptr,
        std::string_view skin = {},
        const PreparedSource *prepared = nullptr,
        const composition::CharacterCustomization &customization = {},
        const asset::AssetRef *explicit_head = nullptr,
        const asset::AssetRef *explicit_body = nullptr);
    bool weapons(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &,
        const catalog::ReadSession &,
        composition::Weapons &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const composition::RosterProgressSink &,
        const asset::AssetRef *selected = nullptr,
        const PreparedSource *prepared = nullptr,
        std::span<const asset::AssetRef> frozen_models = {});
    /** @brief 实际配置重读的模型模式与每个部件原类别；空类别表示原生主体。 */
    struct WeaponConfigurationDetails {
        bool viewmodel = false;
        std::vector<std::optional<std::size_t>> model_categories;
    };
    /** @brief 由实际类别来源形成 base→0..15→16bits 的原生 DObj 顺序；手部存在时先创建手部。 */
    bool weapon_model_order(const WeaponConfigurationDetails &,
        std::optional<std::size_t> viewhands,
        std::vector<std::size_t> &,
        diagnostics::Failure &);
    /**
     * @brief 按冻结武器根和原生候选表读取附件选项，应用显式槽覆盖后重新准备部件。
     * @param[in] selections 原类别 0..15 使用 1 基候选索引（0 清除）；位类别展开为槽 16..31 的 0/1。
     * @param[out] appearance 仅成功时有效；保留无几何基骨架与每一部件的原生字段依据。
     * @note 不从候选表首项推定默认装备；未覆盖槽保留所选原生蓝图、已证装备映射或零配置。
     */
    bool weapon_configuration(const catalog_detail::LoadedSource &,
        const catalog::ReadSession &,
        const composition::WeaponSelection &,
        std::span<const composition::WeaponSlotSelection> selections,
        composition::WeaponAppearance &appearance,
        composition::WeaponOptions &options,
        diagnostics::Failure &,
        std::stop_token,
        WeaponConfigurationDetails *details = nullptr);
    /** @brief 同一组原始骨架的挂接所有者与依赖帧；索引保持来源部件次序。 */
    struct WeaponMountPlan {
        std::vector<std::optional<std::pair<std::size_t, std::size_t>>> anchors;
        /// @brief 挂点相对其真实所有骨的原生局部框架，ordinary / extra 骨挂点为恒等值。
        std::vector<asset::BoneTransform> anchor_frames;
        std::vector<std::optional<asset::BoneTransform>> references;
        /// @brief 已确定参考帧的部件依赖顺序，只控制骨架构造，不改变来源部件次序。
        std::vector<std::size_t> order;
        std::optional<asset::SkeletonData> skeleton;
        std::vector<std::vector<std::uint32_t>> bone_maps;
        std::vector<composition::AnimationScope> scopes;
        /// @brief 原生 DObj 模型顺序的首次稳定 ID 映射；保留未被选中但实际存在的同 ID 骨骼。
        std::vector<std::uint32_t> animation_bones;
        std::vector<asset::DataDiagnostic> diagnostics;
        /// @brief 静态挂接、参考帧与骨骼映射完整；不表示运行时控制或辅助程序已执行。
        bool complete = false;
    };
    /**
     * @brief 从全部选定骨架的原标签/父链形成唯一owner计划，并按依赖计算原坐标参考帧。
     * @param[in] skeletons 借用到调用结束；空指针表示已有具体来源诊断的缺失骨架。
     * @param[out] output 成功时有效；complete=false保留具体歧义、缺失、不兼容或循环诊断。
     * @note canonical skeleton、bone_maps及scopes仅在complete=true时完整；原始部件次序保持不变。
     */
    bool weapon_mounts(std::span<const asset::SkeletonData *const> skeletons,
        std::span<const std::string> tags,
        WeaponMountPlan &output,
        diagnostics::Failure &,
        std::stop_token,
        std::optional<std::size_t> viewhands = {},
        std::span<const std::size_t> native_order = {});
    /** @brief 已证 body→head 零标签模型的静态层级、放置和原始骨骼映射。 */
    struct CharacterMountPlan {
        asset::SkeletonData skeleton;
        /// @brief 仅在头部根实际折入身体时保留依赖；独立根保持原样。
        std::optional<composition::PartMount> head_mount;
        std::vector<asset::BoneTransform> references;
        std::vector<std::vector<std::uint32_t>> bone_maps;
        std::vector<composition::AnimationScope> scopes;
        std::vector<std::uint32_t> animation_bones;
        std::vector<asset::DataDiagnostic> diagnostics;
        bool hierarchy_complete = false;
    };
    /** @brief 复用原始骨架，按 685e390 的 body/head 次序与 48c6a40 的零标签查重构造映射。
     * @note 只发布层级、放置及原始 joint 映射；原生辅助声明仍由各部件来源持有。
     */
    bool character_mounts(
        std::span<const asset::SkeletonData *const>, CharacterMountPlan &, diagnostics::Failure &, std::stop_token);
    bool assemble_character(const composition::CharacterSelection &,
        std::shared_ptr<const asset::SourceModel>,
        std::shared_ptr<const asset::SourceModel>,
        composition::ModelDocument &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool assemble_weapon(composition::ModelSource,
        std::vector<std::shared_ptr<const asset::SourceModel>>,
        std::span<const std::string>,
        std::string,
        composition::ModelDocument &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        std::span<const std::size_t> native_order = {});
} // namespace qcodex::asset_readers::ff24::roster
