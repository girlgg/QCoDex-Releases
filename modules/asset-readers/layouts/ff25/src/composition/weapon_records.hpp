#pragma once
#include <qcodex/serialization/json.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>
#include <memory>
#include <qcodex/asset/asset_ref.hpp>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace qcodex::asset_readers::ff25::weapons {
    /// @brief 原始引用读取中的已呈现诊断；取消和来源变化仍由调用状态报告。
    struct ReferenceDiagnostic {
        std::string code, message;
    };
    struct TargetOccurrence {
        std::uint32_t kind = 0;
        std::uint64_t ordinal = 0;
        std::string object_id, key;
    };
    /// @brief 来源数组项或实际槽的原始引用；补入槽信息不改变原始 index 和 target。
    struct SlotReference {
        std::optional<std::uint64_t> slot, index, selected_index;
        std::optional<std::uint32_t> target_kind;
        std::optional<std::string> offset, raw;
        std::vector<TargetOccurrence> target_occurrences;
        /// @brief 配装时按同槽引用确定的附件蓝图快照序号，切换附件后不继承。
        std::optional<std::uint64_t> appearance_ordinal;
        std::optional<ReferenceDiagnostic> error;
    };
    struct ModelOrigin {
        std::string path;
        std::optional<std::string> region;
        std::uint64_t ordinal = 0;
        std::string input_sha256;
    };
    struct ModelCandidate {
        std::string name, asset_id;
        /// @brief 预处理会话内从候选查询取得的完整引用，与当前冻结目录同寿命。
        std::shared_ptr<const asset::AssetRef> reference;
    };
    /// @brief 模型投影的原始键、已解析来源及冻结目录候选；显示名称不建立引用身份。
    struct ModelReference {
        std::string offset;
        std::optional<std::string> raw;
        std::optional<ModelOrigin> resolved_origin;
        bool resolved_in_graph = false;
        std::vector<ModelCandidate> catalog_candidates;
        std::optional<std::string> reference_kind, source_raw, reference_offset, usage;
        std::optional<ReferenceDiagnostic> resolution_error;
    };
    struct ReferenceArray {
        std::optional<std::string> reference;
        std::uint32_t count = 0;
        std::vector<SlotReference> entries;
        std::optional<ReferenceDiagnostic> error;
    };
    struct AttachmentArray {
        std::uint64_t slot = 0;
        std::optional<std::string> reference;
        std::uint32_t raw_count = 0, count = 0;
        std::vector<SlotReference> entries;
        std::optional<ReferenceDiagnostic> error;
    };
    struct WeaponMetadata {
        std::optional<std::uint8_t> native_class, inventory_type;
        std::vector<ModelReference> model_references;
    };
    struct WeaponData {
        std::optional<std::string> name_key;
        std::optional<WeaponMetadata> metadata;
        std::vector<AttachmentArray> attachment_arrays;
        std::vector<SlotReference> default_attachments;
        std::optional<std::string> verified_name;
        ReferenceArray blueprints;
        std::array<std::string, 2> hand_animation_keys;
    };
    struct AttachmentGuards {
        std::optional<std::string> model_choice, default_override, mount_tag, secondary_mount_tag;
        std::optional<std::uint8_t> byte_0x8eb;
        std::optional<bool> dual_wield;
    };
    struct AttachmentData {
        AttachmentGuards branch_guard_fields;
        /// @brief 仅对有原生开关的布局记录覆盖能力。键按附件自身列表的顺序保存。
        std::optional<bool> use_blueprint_models;
        std::vector<std::uint64_t> blueprint_keys;
        std::optional<ReferenceDiagnostic> blueprint_error;
        std::vector<ModelReference> model_references;
    };
    /// @brief 附件蓝图直接声明的两种模型键及其候选来源。
    struct AttachmentAppearance {
        ModelReference world, view;
    };
    struct ExtraAttachment {
        std::uint64_t offset = 0;
        std::optional<std::string> raw;
        std::uint32_t count = 0;
    };
    struct BlueprintGuards {
        std::optional<std::string> camo;
        std::vector<ExtraAttachment> extra_attachments;
    };
    struct BlueprintData {
        BlueprintGuards extra_guard_fields;
        std::vector<SlotReference> slots;
        ModelReference model_0x38;
    };
    /// @brief 一个实际注册的武器相关记录，ordinal 保留快照内引用身份，occurrence_ordinal 保留原注册位置。
    struct WeaponRecord {
        std::uint32_t kind = 0;
        std::uint64_t ordinal = 0;
        std::string object_id, key;
        std::uint64_t size = 0;
        std::string record_origin;
        std::uint64_t occurrence_ordinal = 0;
        std::optional<WeaponData> weapon;
        std::optional<AttachmentData> attachment;
        std::optional<BlueprintData> blueprint;
        std::optional<AttachmentAppearance> appearance;
    };
    struct SnapshotData {
        std::string source, source_id, input_sha256, source_revision;
        std::vector<WeaponRecord> records;
    };
    /// @brief native/ff25.weapon-assembly-source/1 的完整 JSON 记录，仍由提供方解释。
    struct AssemblySource {
        std::string input, selection, source, weapon_key;
    };
    template<class T> bool encode_record(const T &value, std::string &output, diagnostics::Failure &failure) {
        std::string encoded;
        if (const auto error = glz::write<qcodex::serialization::JsonWriteOptions{}>(value, encoded)) {
            failure = {"invalid_content", glz::format_error(error, encoded)};
            return false;
        }
        output = std::move(encoded);
        return true;
    }
    bool read_assembly_source(std::span<const std::uint8_t>, AssemblySource &, diagnostics::Failure &);
}
