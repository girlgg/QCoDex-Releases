#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/composition/weapons.hpp>
#include <qcodex/catalog/service.hpp>
#include "../native/fastfile/package.hpp"
#include "weapon_records.hpp"
#include <map>
#include "roster_names.hpp"
#include <set>

namespace qcodex::asset_readers::ff25::weapons {
    namespace ff = native::fastfile;
    inline constexpr std::uint64_t mask = 0x7fffffffffffffff;
    inline constexpr std::array<std::uint32_t, 17> max_index = {
        15, 7, 15, 15, 15, 63, 63, 15, 63, 31, 127, 127, 63, 31, 7, 3, 7};
    std::optional<std::uint64_t> raw(const std::optional<std::string> &);
    bool zero(const std::optional<std::string> &);
    diagnostics::Failure invalid(localization::Text);
    bool require_slot_reference(const SlotReference &, diagnostics::Failure &);
    bool require_slot_reference(const ModelReference &, diagnostics::Failure &);
    struct Snapshot {
        SnapshotData data;
        asset::SourceReceipt source;
    };
    using ModelNames = std::map<std::uint64_t, std::vector<ModelCandidate>>;
    /** @brief 同一不可变来源图的武器记录索引；借用图内记录，所有者须保持图存活。 */
    struct SnapshotIndex {
        struct Record {
            std::size_t id;
            std::string object;
            const ff::zone::Record *record;
            ff::zone::View header;
            bool primary;
        };
        std::vector<Record> records;
        std::map<ff::zone::View, std::vector<std::size_t>> by_header;
        std::map<std::size_t, ff::zone::View> weapons;
        /// @brief 模型位置到来源序号和原生记录序号；同一位置保留首次记录语义。
        std::map<ff::zone::View, std::pair<std::size_t, std::size_t>> model_origins;
        /// @brief 定义来源串行读取时的原始记录投影；只属于同一固定目录视图，按实际容器容量计费。
        std::shared_ptr<memory::Budget> budget;
        mutable memory::Lease projection_charge;
        mutable std::map<std::size_t, WeaponRecord> projections;
        /// @brief 同一原生来源的不同武器可引用相同模型键，候选保留全部匹配项。
        mutable ModelNames candidates;
    };
    std::uint64_t projection_cost(const WeaponRecord &);
    /// @brief 计入候选引用及其私有定位载荷的来源级缓存开销。
    std::uint64_t candidate_cost(const std::vector<ModelCandidate> &);
    void index_snapshot(const ff::PackageGraph &, SnapshotIndex &);
    /// @brief 从已绑定的武器根读取显示名称键，并返回原始内名槽的字节偏移。
    bool name_key(const ff::PackageGraph &,
        ff::zone::View header,
        std::uint64_t &operation_output,
        std::size_t &internal_name_slot,
        diagnostics::Failure &operation_failure);
    bool snapshot(const ff::PackageGraph &,
        const catalog::CatalogEntry &,
        const ModelNames &,
        Snapshot &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const catalog::ReadSession *view = nullptr,
        bool selected_only = false,
        const SnapshotIndex *index = nullptr);
    bool defaults(const WeaponRecord &weapon,
        std::vector<SlotReference> &operation_output,
        diagnostics::Failure &operation_failure);
    struct ResolvedParts {
        std::vector<composition::WeaponComponent> parts;
        std::vector<std::string> ids, tags;
    };
    struct ModelResult {
        std::string name, id;
        localization::Text error;
        composition::RosterEvidence evidence = composition::RosterEvidence::proven_body;
    };
    bool components(const WeaponRecord &weapon,
        std::span<const SlotReference> slots,
        std::string_view configuration,
        bool is_default,
        const std::map<std::uint64_t, const WeaponRecord *> &records,
        const catalog::ReadSession &,
        std::string_view source,
        std::map<std::uint64_t, ModelResult> &cache,
        ResolvedParts &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        bool viewmodel = false);
    bool base_model(const WeaponRecord &,
        const ModelReference *&operation_output,
        diagnostics::Failure &operation_failure,
        bool viewmodel = false);
    bool supported_slots(
        const WeaponRecord &, std::vector<SlotReference> &operation_output, diagnostics::Failure &operation_failure);
    bool roster(const Snapshot &,
        const catalog::ReadSession &,
        const roster_names::Tables &labels,
        std::map<std::string, std::optional<std::uint64_t>> &label_keys,
        composition::Weapons &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const composition::RosterProgressSink &);
    struct Edited {
        composition::WeaponOptions options;
        ResolvedParts parts;
        std::optional<bool> dual_wield;
        std::array<composition::WeaponHandAnimations, 2> hand_animations;
    };
    /// @brief 限于单个武器快照的浏览计算。配件外观不同的候选不得共用解析结果。
    struct OptionCache {
        std::map<std::uint64_t, const WeaponRecord *> records;
        std::map<std::string, const WeaponRecord *> bodies;
        std::map<std::tuple<std::size_t, std::size_t, std::optional<std::uint64_t>>, composition::WeaponOption> options;
        std::string key;
    };
    bool edit(const Snapshot &,
        const catalog::ReadSession &,
        const asset::ProviderPayload &,
        const std::optional<std::vector<composition::WeaponSlotSelection>> &,
        bool prepare_parts,
        Edited &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        bool verify_inputs = true,
        bool viewmodel = false,
        std::optional<bool> dual_wield = {},
        OptionCache *browser = nullptr);
    bool assemble(composition::ModelSource,
        std::vector<std::shared_ptr<const asset::SourceModel>>,
        std::span<const std::string> tags,
        std::string name,
        composition::ModelDocument &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool assemble_geometry(composition::ModelSource,
        std::vector<asset::GeometryPreviewSource>,
        std::span<const std::string> tags,
        std::string name,
        composition::ModelDocument &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::asset_readers::ff25::weapons
