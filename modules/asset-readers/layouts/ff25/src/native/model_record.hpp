#pragma once

#include "image_layout.hpp"
#include "feature_layouts.hpp"
#include "material_layout.hpp"
#include "physics_asset_layouts.hpp"
#include "techset_layout.hpp"
#include "xanim_layout.hpp"

#include <qcodex/asset_readers/ff25/model_layouts.hpp>
#include <qcodex/asset_readers/iw_fastfile/model_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_asset_layout.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_debug_layout.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_event_layout.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_fx_layout.hpp>
#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <qcodex/source/context.hpp>
#include <array>

namespace qcodex::asset_readers::ff25 {
    using ModelRecordLayout = iw_fastfile::RecordLayout;

    /// @brief 骨架固定头及其按声明次序访问的原生子体。
    struct ModelSkeletonLayout {
        enum class Action {
            array,
            asset,
            components,
            animation_auxiliary
        };
        enum class Count {
            fixed,
            ordinary,
            total,
            non_root,
            indexed,
            group_02,
            group_03,
            size
        };

        struct Child {
            Action action;
            Count count;
            std::size_t slot, stride, fixed_count;
            std::uint32_t kind, rva;
            bool gated;
        };

        ModelRecordLayout wire, base_matrix;
        std::uint32_t reader = 0;
        std::map<std::string, Child, std::less<>> children;
        std::vector<const Child *> order;

        /// @brief 获取布局装入时已核实的命名子体。
        const Child &child(std::string_view name) const {
            return children.find(name)->second;
        }
    };

    /// @brief 模型根引用的计数、子体形状和来源选择，槽的位置由 XModel 记录定义。
    struct ModelPayloadLayout {
        /// @brief 来源构建号精确命中时使用的定长子记录，优先于候选布局。
        const native::FeatureRecord *build_element = nullptr;
        std::uint32_t changelist = 0;
        const native::FeatureRecord *element = nullptr;
        std::optional<std::pair<native::fastfile::zone::WireLayout, const native::FeatureRecord *>> alternate;
        std::size_t count_offset = 0, count_width = 0, fixed_count = 0, stride = 0;
        std::uint32_t reader = 0;
        bool gated = false;
    };

    /// @brief 来源记录中的资产引用及原读者诊断地址。
    struct ModelAssetLayout {
        std::uint32_t kind = 0, reader = 0;
    };

    /// @brief 细分载荷的槽、计数及 32 位缩放和截位后实际读取的字节数。
    struct ModelSubdivisionInput {
        std::size_t slot = 0, count_slot = 0;
        std::uint32_t scale = 0, unit_bytes = 0, mask = 0;

        [[nodiscard]] std::size_t bytes(std::uint32_t count) const {
            return std::size_t((count * scale) & mask) * unit_bytes;
        }
    };

    /// @brief FF25 不含子读取的固定根，备选尺寸由原有 WireLayout 证据选择。
    struct ScalarRootLayout {
        /// @brief 有效构建精确匹配时使用的根字节数。
        std::uint32_t changelist = 0;
        std::size_t build_size = 0;
        std::size_t size = 0, alternate_size = 0, expanded_size = 0;
    };

    /// @brief FF25 固定头及按声明顺序读取的原始记录数组。
    struct RawArrayRootLayout {
        struct Array {
            std::size_t slot = 0, count_at = 0, stride = 0, alternate_stride = 0;
            bool signed_count = false, gated = false;
        };
        std::size_t size = 0;
        std::uint32_t stream = 0, rva = 0;
        std::vector<Array> arrays;
        /// @brief TAG0 类根类型和 DATA 对齐，用于以同一数组声明投影库内容。
        std::string tag0_payload_type;
        std::size_t tag0_data_alignment = 0;
    };

    /// @brief 原生声音头及声音存储和编码选择值。
    struct SoundLayout {
        /// @brief 同一声音根按来源构建解释的存储位；内联取值用于音频准备和原始字段投影。
        struct Storage {
            std::uint8_t mask = 0, inline_value = 0;

            bool inline_bytes(std::uint8_t flags) const {
                return (flags & mask) == inline_value;
            }
        };
        iw_fastfile::RecordLayout root;
        Storage default_storage;
        std::map<std::uint32_t, Storage> storage_builds;
        std::uint8_t codec_mask = 0, opus_codec = 0;
        std::uint32_t backing_inline_mask = 0;

        /// @brief 选有效目录元数据对应的存储位；未登记构建沿用默认声明。
        const Storage &storage(std::uint32_t changelist) const {
            const auto found = storage_builds.find(changelist);
            return found != storage_builds.end() ? found->second : default_storage;
        }
    };

    /// @brief 原生会话和原始投影共用的 FF25 布局快照。
    struct ModelLayouts final : source::FormatLayout {
        ModelRecordLayout model, lod, surface_set, surface, shared_buffer, rigid_group, subdivision, rigid_auxiliary;
        ModelSkeletonLayout skeletal;
        const native::FeatureRecord *model_components = nullptr;
        std::map<std::string, ModelPayloadLayout, std::less<>> model_payloads;
        std::map<std::string, ModelAssetLayout, std::less<>> model_assets;
        ModelAssetLayout lod_surface;
        const native::FeatureField *material_slot = nullptr;
        std::array<ModelSubdivisionInput, 4> subdivision_inputs;
        std::uint32_t subdivision_stream = 0, subdivision_reader = 0;
        std::uint16_t subdivision_surface_flags = 0;
        std::uint8_t subdivision_lod_mask = 0;
        std::size_t translation_scale_mask_bytes = 0;
        ModelRecordLayout meshlet;
        iw_fastfile::RecordLayout rawfile;
        iw_fastfile::RecordLayout string_table, string_table_row;
        SoundLayout sound;
        ImageLayout image;
        AnimationLayout animation;
        AnimationLayout cod25_animation;
        std::uint32_t cod25_animation_changelist = 0;

        /// @brief 依据所属 FF 的有效构建号选择动画根及其读取顺序。
        const AnimationLayout &animation_for(std::uint32_t changelist) const {
            return cod25_animation_changelist && changelist == cod25_animation_changelist ? cod25_animation : animation;
        }

        native::MaterialLayouts material;
        TechsetLayouts techset;
        TechsetLayouts cod25_techset;
        std::uint32_t cod25_techset_changelist = 0;

        /// @brief 按着色器所属 FF 的有效构建选择程序记录布局。
        const TechsetLayouts &techset_for(std::uint32_t changelist) const {
            return cod25_techset_changelist && changelist == cod25_techset_changelist ? cod25_techset : techset;
        }

        iw_fastfile::PhysicsEventLayouts physics_events;
        iw_fastfile::PhysicsDebugLayouts physics_debug;
        iw_fastfile::PhysicsAssetLayouts physics_asset;
        native::physics_layout::Layouts physics_tag0;
        iw_fastfile::PhysicsFxLayouts physics_fx;
        native::FeatureLayouts features;
        std::size_t string_table_aux_stride = 0, string_table_index_stride = 0;
        struct StringTableValue {
            std::uint8_t stride = 8;
            bool string = true;
        };
        std::array<StringTableValue, 256> string_table_values{};
        std::map<std::uint32_t, ScalarRootLayout> scalar_roots;
        std::map<std::uint32_t, RawArrayRootLayout> array_roots;
        std::uint32_t rawfile_plain_suffix = 0;
        std::uint32_t shared_buffer_inline_mask = 0;
        iw_fastfile::ModelDataLayout model_projection{};
        diagnostics::Failure failure;
        diagnostics::Failure rawfile_failure;
        diagnostics::Failure string_table_failure;
        diagnostics::Failure scalar_roots_failure, array_roots_failure;
        diagnostics::Failure sound_failure;
        diagnostics::Failure image_failure;
        diagnostics::Failure animation_failure;
        diagnostics::Failure material_failure;
        diagnostics::Failure techset_failure;
        diagnostics::Failure physics_events_failure;
        diagnostics::Failure physics_debug_failure;
        diagnostics::Failure physics_asset_failure;
        diagnostics::Failure physics_fx_failure;
        diagnostics::Failure feature_failure;
    };
    inline constexpr std::array<std::string_view, 4> string_table_row_children{
        "indices_0", "indices_1", "indices_2", "values"};
    inline constexpr std::array<std::string_view, 2> string_table_children{"records", "auxiliary"};

    enum class ModelChild {
        name,
        block_58,
        scriptable,
        skeleton,
        physics,
        character_collision_bounds,
        packed_80,
        materials,
        lods,
        array_98,
        buffer_records,
        material_rows,
        material_animation,
        record_c0,
        bounds,
        record_d0
    };
    enum class SurfaceSetChild {
        surfaces,
        geometry_buffer,
        instance_buffer
    };
    enum class SurfaceChild {
        geometry_buffer,
        instance_buffer,
        rigid_groups,
        subdivision,
        rigid_auxiliary
    };
}
