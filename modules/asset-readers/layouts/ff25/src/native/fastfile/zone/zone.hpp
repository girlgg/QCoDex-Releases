#pragma once
#include "../asset_directory.hpp"
#include <qcodex/localization/message.hpp>
#include "../transport.hpp"
#include <qcodex/asset/diagnostic.hpp>
#include <qcodex/memory/budget.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/asset_readers/iw_fastfile/model_reads.hpp>
#include <qcodex/asset_readers/iw_fastfile/observed_field.hpp>
#include <bit>
#include <atomic>
#include <bitset>
#include <algorithm>
#include <compare>
#include <functional>
#include <limits>
#include <map>
#include <mutex>
#include <set>
#include <type_traits>
#include <utility>
#include <tuple>

namespace qcodex::asset {
    struct RecordBatch;
}
namespace qcodex::asset_readers::iw_fastfile {
    struct SourceWord;
}

namespace qcodex::asset_readers::ff25::native {
    struct FeatureField;
    struct FeatureRecord;
}

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    inline constexpr std::uint64_t token_mask = 0x0fffffffffffffff, name_mask = 0x7fffffffffffffff;
    inline constexpr std::uint64_t unnamed_identity = 0x0ea6a6eaed15195b;
    inline constexpr std::size_t max_allocation = 256ull << 20, max_session = 2ull << 30;
    /**
     * @brief 私有 arena 中的逻辑范围身份，不是宿主地址或传输偏移。
     * @note 只有本提供方解释 owner/allocation；公开资产服务不暴露此句柄。
     * offset/size 是 allocation 内的字节范围。
     */
    struct View {
        std::uint64_t owner = 0;
        std::size_t allocation = 0, offset = 0, size = 0;
        auto operator<=>(const View &) const = default;
    };
    using BindingKey = std::pair<std::size_t, std::size_t>;
    struct Slot {
        View parent;
        std::size_t field = 0;
        std::uint64_t key = 0;
        std::uint32_t rva = 0;
    };
    struct SharedEntry {
        std::optional<View> object;
        std::size_t allocation_size = 0;
        bool loaded = false;
    };
    /** @brief 未知状态的原生键投影；registry保留low63，shared/names使用不同的low60规则。 */
    enum class StateKeySpace : std::uint8_t {
        registry,
        shared,
        names
    };
    /** @brief 未知结构的精确成员证据；紧凑原始字节与负筛代替逐窗口键数组。
     * @note 负筛命中必须再比较原始 qword；两种掩码及 shared 的高位条件保持独立。
     * 已核验根身份的注册类型单独区分，其余未知载荷继续逐窗口检查。
     */
    struct StateKeyGap {
        ~StateKeyGap();
        localization::Text reason;
        mutable std::atomic<std::uint64_t> queries{0}, scans{0}, scanned_bytes{0};
        Bytes serialized;
        std::vector<std::uint64_t> filter;
        std::uint64_t root_key = 0;
        /// @brief 已与目录键交叉核验的根注册类型及键偏移；不认证其余未知载荷。
        std::optional<std::pair<std::uint32_t, std::size_t>> root_identity;
        bool contains(std::uint64_t key, StateKeySpace, std::optional<std::uint32_t> registry_kind = {}) const;
        /**
         * @brief 保留完整原字节和根身份；可为短寿命字段闭包省去预建负筛。
         * @param[in] eager_filter 为假时 contains 直接使用相同精确窗口扫描与已计费结果表。
         * @note 只省略加速结构，不省略候选字节、共享高位条件或注册类型判断。
         */
        bool prepare(ByteSpan,
            std::uint64_t,
            std::size_t,
            diagnostics::Failure &,
            std::stop_token,
            std::optional<std::pair<std::uint32_t, std::uint64_t>> root_registration = {},
            bool eager_filter = true,
            const ModelLayouts *layout = nullptr);
        /// @brief 包括预留精确结果表；发布后查询只替换已有槽位，不增加分配或arena额度。
        std::size_t retained_bytes() const;

    private:
        struct Proof {
            std::uint64_t key = 0;
            std::optional<std::uint32_t> registry_kind;
            StateKeySpace space = StateKeySpace::registry;
            bool occupied = false, affected = false;
        };
        mutable std::mutex proof_mutex;
        mutable std::vector<Proof> proofs;
    };
    /// @brief 同一冻结目录连续未读记录的联合负筛。阳性仍按原序核验独立证据。
    struct GapFilter {
        static constexpr std::size_t width = 128;
        std::vector<std::uint64_t> bits;
        bool build(std::span<const std::shared_ptr<const StateKeyGap>>, std::stop_token);
        bool excludes(std::uint64_t token) const;
    };
    enum class ReferenceEffects {
        value,
        nested
    };
    // Independently observed wire alternatives, selected by a complete metadata
    // extent and identity check. These are not executable or game-version profiles.
    enum class WireLayout : std::size_t {
        operator_tail,
        modifier_tables,
        material_sfx_table,
        scalar_roots,
        sound_tag_manager,
        sound_master_preset,
        ambient_element,
        threat_type,
        threat_type72,
        hyperpose_features,
        camera,
        camera_compact_tail,
        camera_root1280,
        compass,
        compass_root1232,
        objective_root360,
        nameplate,
        nameplate_expanded,
        techniqueset,
        movie,
        perk,
        perk_root232,
        character_root240,
        camo_root1296,
        weapon_tunables,
        codcaster_data,
        xanimset_parameters,
        soundbank_properties,
        map_entity_zone_root288,
        /// @brief 2424B实体根与384B私有子头。子头额外嵌入两个24B描述符。
        map_entities_root2424,
        world_draw,
        world_transient,
        environment_tail,
        weatherlayer_root1448,
        metabone_selectors,
        sound_full_occlusion_pairs,
        sound_filter_stride36,
        vehicle_tunables_root728,
        world_transient_shape80,
        world_transient_cells112,
        world_transient_cell_rows96,
        world_transient_descriptors3872,
        /// @brief Trzone 的 136B 私有表使用 8B 间接索引及 112B 子头，独立于根的 392/400B。
        world_transient_table112,
        vm_composite,
        vm_composite_counts118,
        weapon_inline_metadata,
        compact_attachment,
        blueprint_attachment_arrays,
        attachment_blueprint,
        footstep_sound_groups,
        scriptable_root,
        behavior_constants,
        xanim_graph,
        xanim_tree,
        cinematic_motion,
        cinematic_motion_compact,
        moving_platform,
        moving_platform_root296,
        sfx_data,
        postfx_bundle,
        scriptable_material_pairs,
        scriptable_extra_event,
        particle_byte_buffers,
        ragdoll,
        conversation_rows,
        sound_project_settings,
        sound_project_compact,
        deployable_weapon_config,
        impact_table_rows,
        shockwave_tail,
        vehicle_components,
        /// @brief MP vehicle 的 13,712 B 根及扩展处理段。
        vehicle_root13712,
        vehicle_root13768,
        gametype_root1040,
        nameplate_root1120,
        suit_animation_row1224,
        suit_root10016,
        suit_fields,
        postfx_nvt_image,
        chatter_event_buffer,
        sight_shape,
        vfx_package_body,
        model_bounds_descriptor,
        animation_package_data,
        animation_package_data1662,
        weather_root,
        weather_state,
        /// @brief SP weatherstate 使用 440 B 根和位于 +0x68 的 184 B 描述。
        weather_state440,
        foliage_vfx_table,
        foliage_impact_table,
        terrain,
        /// @brief 地形的 1016 字节根；共享主体后移 8 字节，材质描述行扩展为 52 字节。
        terrain_root1016,
        /// @brief 1016 字节地形根下独立出现的 128 / 164 字节地表与层布局。
        terrain_surface128,
        /// @brief Gobo 的 48 字节根，+8 借用共享 40 字节缓冲头。
        gobo_root48,
        /// @brief ComMap 的 520 字节子体，+0x58/+0x60 为 u64 计数与 Gobo 描述符表。
        com_map_body520,
        fx_transient,
        vhm_data,
        streaming_metadata,
        ai_impact_table,
        /// @brief 已核验的 MP aispline 在根 +0x38/+0x58 使用 16 B 原始行。
        ai_spline_raw16,
        /// @brief SP tacgraph 根的计数数组使用 176 B 记录，后四个槽后移 0x28。
        tacgraph_rows176,
        vehicle_compact_body,
        behavior_compact_body,
        weapon_compact_tunables,
        attachment_inline_scalars,
        /// @brief 当前原生附件的 0x6f0 字节根与分段引用布局。
        attachment_root1776,
        /// @brief 0x6f8 字节附件根及对应的流内字段顺序。
        attachment_root1784,
        weapon_compact_metadata,
        weapon_expanded_metadata,
        /// @brief 0x1690 字节武器根及独立移动的计数和引用槽。
        weapon_root5776,
        /// @brief 0x230 字节武器蓝图根及双引用槽。
        blueprint_root560,
        weapon_wearable_tail,
        fire_reactive_package,
        sound_tag_registry_compact,
        suit_compact_fields,
        volumetric_heightmap,
        timelapse_sky,
        /// @brief MP当前64B timelapsesky根，尾表保留逐行4B映射输入。
        timelapse_root64,
        water_system,
        /// @brief 含材质槽及152B内嵌输入的256B WaterSystem根。
        water_root256,
        /// @brief 含168B输入和独立40B输入表的264B WaterSystem根。
        water_root264,
        world_cluster,
        /// @brief 主体为 0xc528 字节、后段字段前移八字节的 World 声明；必须完整核验资产区间。
        world_compact_root,
        /// @brief 0xc538 字节 World；材质与图像槽分别在 +0x7690/+0x7698，之后字段后移八字节。
        world_rootc538,
        /// @brief FF25 MP 的 0xbeb0 World 主体，天气头缩短并重排其后的字段。
        world_rootbeb0,
        /// @brief SoundBankTransient 的 72 字节根与 +0x38 条目计数，保留旧 64 字节配方。
        soundbank_root72,
        /// @brief 原生 MapInfo 的 256 字节根；子字段偏移沿用 240 字节布局。
        mapinfo_root256,
        /// @brief 16B固定出生影响根；另一布局为112B并带修饰参数表。
        spawn_influencer_root16,
        /// @brief 原生 NameplateSettings 的 768 字节根与后段字段位置。
        nameplate_root768,
        /// @brief PostFxBundle 的 0x179f8 字节根；图像字段沿用展开布局。
        postfx_root179f8,
        /// @brief 原生武器参数的 0x4fa0 字节根，保留已核验的引用字段。
        weapon_tunables_root20384,
        /// @brief Scriptable HUD 联合体新增 +8 的原生资源引用，根扩展为 192 字节。
        scriptable_hud192,
        /// @brief GameMode 在 +0x20 插入 8 字节标量，后续原生引用整体后移。
        game_mode_root384,
        /// @brief GameMode 的 392 字节根，末尾原生引用位于 +0x178。
        game_mode_root392,
        /// @brief OperatorSkin 的 216 字节根，+0x80 起的尾部引用沿新布局读取。
        operator_skin_root216,
        /// @brief 武器蓝图属性块前新增 8 字节标量，根扩展为 0x218 字节。
        blueprint_root536,
        /// @brief 已由原生整根读取与空子闭包核验的扩展标量大小。
        expanded_scalar_roots,
        /// @brief Gesture 的 520 字节根；+0xd0 后的引用整体后移 8 字节。
        gesture_root520,
        /// @brief CinematicMotion 的 1336 字节根与 +0x4f0、+0x518 引用。
        cinematic_motion_root1336,
        /// @brief SfxPkg 的 0x880 字节子体，含独立的 0x200 字节表。
        sfx_body880,
        /// @brief 112 字节材质根保留原引用顺序，technique 判别值及后续字段整体前移 8 字节。
        material_root112,
        /// @brief ParticleSystem 的 48 字节标签组头。
        particle_tagged_group48,
        /// @brief ParticleSystem 标签 74 的 128 字节正文。
        particle_tag74_body128,
        /// @brief ParticleSystem 标签 76 的 112 字节正文。
        particle_tag76_body112,
        /// @brief MapInfo 264 字节根在 +0x100 声明一个附加字符串。
        mapinfo_root264,
        // 当前 sndmodifier 根固定读取 216 字节并移动尾部引用槽。
        modifier_root216,
        // 存在信封引用的原生声音库表使用后移的 16 字节修改器槽。
        soundbank_envelope_properties,
        // 现装 VectorField 的两个载荷联合分支入口均前移 8 字节。
        vector_field_payload_offsets,
        // 现装 PbgPostFxBundle 使用 0x17a18 字节根和五个尾部图像引用。
        postfx_root17a18,
        /// @brief 224 字节 Scriptable 根在 +0x80 保存可空的独立表引用，后续字段后移。
        scriptable_root224,
        /// @brief 声音 HDR 包络的 32 字节根及两组样本表。
        sound_hdr_envelope_root32,
        /// @brief XModel 的 48 字节私有块只有两组定长行，元素计数移至 +0x28。
        model_packed48,
        /// @brief 脚步贴花根为 6680 字节，每组同时携带材质和粒子引用。
        footstep_decal_root6680,
        /// @brief Weather 根为 168 字节，曲线描述及后续资源槽提前 16 字节。
        weather_root168,
        /// @brief 新版 MP WeatherState 使用 440 字节根，曲线描述位于 +0x40，内嵌状态位于 +0x60。
        weather_state440_mp,
        /// @brief WaterVis 根扩展至 528 字节，图像和粒子槽后移 8 字节。
        water_vis_root528,
        /// @brief 地图实体体积贴花 112 字节行，材质与遮罩在行首。
        map_entity_decal112,
        /// @brief MapEnts 私有 24 字节行的 +0x10 载荷以字节为计数单位。
        map_entity_byte_payload,
        /// @brief MapEnts 的原水动态表使用 932 字节行。
        map_entity_water_rows932,
        /// @brief 新版 SndBreathState 根为 40 字节，原统计行与引用行分别序列化。
        sound_breath_state_root40,
        /// @brief MP Camera 的 1472 字节根及七组原参数表。
        camera_root1472,
        /// @brief 场景灯与粒子灯共用的 +0x18 附属块采用现版 MP 的 88 字节布局。
        light_auxiliary88,
        /// @brief 现版 MP 武器参数根为 0x5568 字节，包含重定位后的原引用表。
        weapon_tunables_root21864,
        /// @brief 现版 MP 的 XAnimSetState 保留 144 字节根，尾表采用 24 字节行。
        xanim_state_tail24,
        /// @brief 现版 MP 动画事件表及选择项 4、8、10、16 的扩展载荷。
        xanim_event_expanded_mp,
        /// @brief 144 字节根的过渡行也可从 +0x28 读取事件数。
        xanim_transition_count28,
        /// @brief 现版 MP SightConfig 的数组采用 168 字节行和 +0x38 选择项。
        sight_shape_row168,
        /// @brief 现版 MP 的 72 字节 TimeLapseSky 根重排采样、标识和图像表。
        timelapse_tables_reordered,
        /// @brief 现版 MP CinematicMotion 的 1400 字节根。
        cinematic_motion_root1400,
        /// @brief 现版 MP SfxPackage 的 0x890 字节子块和重定位的尾表。
        sfx_body890,
        /// @brief 现版 MP Mayhem 的 128 字节根及三组缓冲表。
        mayhem_root128,
        /// @brief 现版 MP 的 Scriptable 选择项 0x5b 包含 32 字节原始载荷。
        scriptable_event91_body32,
        /// @brief 现版 MP 的 176 字节 AI Interaction 根将数据表移到 +0x90。
        ai_interaction_root176,
        count
    };
    using WireLayoutMask = std::bitset<static_cast<std::size_t>(WireLayout::count)>;
    using WireLayoutHints = std::map<std::uint32_t, std::pair<WireLayoutMask, WireLayoutMask>>;
    struct Reference {
        std::uint64_t key = 0, extra = 0;
        bool has_extra = false, inline_data = false;
        std::optional<View> materialized;
        std::uint32_t pass = 0;
        bool remember = false, registered_cache = false, materialize_existing = false;
        std::optional<Slot> slot;
        std::optional<std::string> state_dependency;
    };
    struct AssetReference {
        std::uint32_t kind = 0;
        std::uint64_t key = 0;
        std::optional<View> name;
        std::size_t before = 0;
        std::optional<std::uint32_t> address_query;
        std::optional<asset::DataDiagnostic> unresolved;
        /// @brief 有界缺口已排除目标注册，外部提供者仍须独立核验。
        bool verified_miss = false;
    };
    struct Record {
        std::size_t ordinal = 0;
        std::uint32_t type_hash = 0, kind = 0;
        std::uint64_t key = 0;
        std::optional<std::uint64_t> name_key;
        std::optional<View> header;
        std::optional<asset::DataDiagnostic> diagnostic;
        /// @brief 停止读取的 BODY 坐标。仅记录原诊断对应的有界尝试。
        std::optional<std::size_t> read_stop;
        /// @brief 当前记录无可用布局，且失败直接来自其元数据范围；不是前序状态缺口。
        bool terminal_extent_failure = false;
        /// @brief 完成当前发生项读取后才公布的 BODY 区间。
        struct BodyRange {
            std::uint64_t begin, end;
        };
        std::optional<BodyRange> body_range;
    };
    struct RegistryFrontier {
        std::size_t gap_count = 0;
        std::shared_ptr<const StateKeyGap> tail;
    };
    struct Asset {
        std::uint32_t kind = 0;
        std::optional<View> header;
        bool success = false;
        std::optional<std::size_t> completion;
        RegistryFrontier registry_frontier;
    };
    struct BufferDescriptor {
        std::uint32_t alignment = 0;
        std::int32_t stream = 16;
        std::uint32_t flags = 0;
    };
    struct RegistryDefaults {
        std::vector<std::uint64_t> identities;
        std::vector<std::uint32_t> header_bytes;
        std::optional<std::uint64_t> identity(std::uint32_t kind) const;
        std::optional<std::size_t> image_header_bytes(std::uint32_t kind) const;
    };
    struct RegistryEntry {
        std::size_t completion;
        View header;
        RegistryFrontier frontier;
    };
    struct RegistryIndex {
        std::map<std::uint64_t, std::vector<RegistryEntry>> entries;
        std::vector<std::pair<std::size_t, diagnostics::Failure>> failures;
        std::optional<diagnostics::Failure> error;
    };
    struct NativeSpan {
        std::size_t start = 0, length = 0;
        std::uint32_t stream = 0;
        std::optional<std::size_t> asset;
        std::string role;
        std::optional<View> object;
    };
    struct Capture {
        std::vector<NativeSpan> spans;
        std::vector<std::pair<View, View>> aliases;
        bool suspended = false;
        std::map<std::size_t, std::vector<std::size_t>> by_asset, by_allocation;
        std::map<View, std::size_t> roots;
    };
    struct NativeLink {
        std::size_t slot = 0;
        View target;
        std::string relation;
        std::optional<std::size_t> copy_event;
    };
    struct NativeEdges {
        std::vector<NativeLink> children;
        std::vector<std::pair<std::size_t, AssetReference>> references;
    };
    /// @brief 解压正文中脚本表的源坐标，文本范围包括实际NUL。
    struct ScriptTableSlot {
        std::uint64_t pointer = 0;
        std::size_t offset = 0, length = 0;
    };
    struct ScriptTable {
        std::uint64_t pointer = 0;
        std::size_t count = 0, slots_offset = 0, end = 0;
        std::vector<ScriptTableSlot> slots;
    };
    /// @brief 字段低字和独立transport高字及其解压后BODY坐标。
    struct ScriptFieldSource {
        std::uint32_t field_word = 0, transport_word = 0;
        std::size_t transport_offset = 0;
    };
    using iw_fastfile::ObservedField;
    using ObservedFields = std::map<BindingKey, ObservedField>;
    /// @brief 本读取器确认的内嵌原生结构。宽度由子视图给出，位置相对父结构。
    struct ObservedStructure {
        View child;
        std::string_view name;
        /// @brief 非零时，子视图是此步落在父记录内的等宽数组。
        std::size_t array_stride = 0;
        std::span<const iw_fastfile::SourceWord> parent_words;
    };
    using ObservedStructures = std::map<View, std::map<std::size_t, ObservedStructure>>;
    using ObservedLayouts = std::map<View, std::span<const iw_fastfile::SourceWord>>;

    struct Storage {
        std::uint64_t owner = 0;
        std::vector<Bytes> allocations;
        std::map<BindingKey, std::vector<View>> bindings;
        /// @brief 字段使用已提交的模型原生视图坐标，重试仅保留成功读取的分支。
        std::map<BindingKey, iw_fastfile::ModelFieldRead> model_fields;
        /// @brief 按视图保存已成功提交的目标读取单元的字段位置和编码。
        ObservedFields observed_fields;
        ObservedStructures observed_structures;
        /// @brief 已读取的结构及其布局字段，借用本会话固定的输入配置。
        ObservedLayouts observed_layouts;
        /// @brief 记录已核验的同尺寸候选布局，供当前来源的字段读取消除歧义。
        std::map<View, bool> configured_record_variants;
        /// @brief 目标读取单元在 stream 11 分配、没有读取盘面字节的范围。
        std::set<std::size_t> observed_initializations;
        std::map<BindingKey, AssetReference> asset_references;
        /// @brief 本 FF 脚本字符串表的原始 CString 视图；不冒充运行时字符串编号。
        std::vector<View> script_strings;
        std::shared_ptr<const ScriptTable> script_table;
        std::map<BindingKey, ScriptFieldSource> map_script_fields;
        /// @brief scr-u32 字段及独立物理高字组合成的完整来源身份。
        std::map<BindingKey, std::uint64_t> script_string_sources;
        std::map<BindingKey, std::string> binding_dependencies;
        std::map<BindingKey, asset::DataDiagnostic> unresolved_bindings;
        std::map<std::uint64_t, View> name_pool;
        std::map<std::uint64_t, SharedEntry> shared_cache;
        std::vector<std::shared_ptr<const StateKeyGap>> state_key_gaps;
        std::optional<localization::Text> shared_unbounded_gap, registry_unbounded_gap;
        /// @brief 名称首次登记时已存在的有界缺口数，此前有无界缺口时不记录。
        std::map<std::uint64_t, std::size_t> name_gap_limits;
        std::map<std::uint64_t, bool> verified_names, verified_shared;
        std::map<std::uint64_t, std::string> unverified_names;
        std::map<std::pair<std::uint64_t, std::size_t>, bool> unverified_allocations;
        std::vector<Asset> assets;
        std::optional<Capture> native;
        std::set<View> default_clones;
        std::map<View, View> default_redirects;
        // An uninterpreted range may write any native state namespace. This does
        // not invalidate inline data; consumers of that state must prove visibility.
        std::optional<localization::Text> state_gap;
        // The transport key map belongs to this FF, unlike the shared cache and
        // typed asset registry. Previous files cannot write this map.
        std::optional<localization::Text> name_gap;
        // Completion serials are session-local. A proven later registry writer can
        // close its own key; first-write name/shared pools cannot use this rule.
        std::size_t state_floor = 0;
    };
    const localization::Text *registry_entry_gap(const Storage &,
        std::uint64_t key,
        std::optional<RegistryFrontier> after = {},
        std::optional<std::uint32_t> registry_kind = {});
    template<class T> T decode(ByteSpan bytes) {
        static_assert(std::is_integral_v<T> || std::is_floating_point_v<T>);
        static_assert(sizeof(T) <= 8);
        std::uint64_t bits = 0;
        for (std::size_t n = 0; n < sizeof(T); ++n) {
            bits |= std::uint64_t(bytes[n]) << (8 * n);
        }
        if constexpr (std::is_floating_point_v<T>) {
            if constexpr (sizeof(T) == 4) {
                return std::bit_cast<T>(static_cast<std::uint32_t>(bits));
            } else {
                return std::bit_cast<T>(bits);
            }
        } else {
            return std::bit_cast<T>(static_cast<std::make_unsigned_t<T>>(bits));
        }
    }
    bool name_identity(ByteSpan terminated,
        std::uint64_t &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {});
    bool asset_identity(std::uint32_t kind,
        ByteSpan header,
        const ModelLayouts *layout,
        std::uint64_t &operation_output,
        diagnostics::Failure &operation_failure);
    /// @brief 已有原生资产根身份字段位置；无名称的类型返回空值。
    std::optional<std::size_t> asset_identity_offset(std::uint32_t kind, std::size_t size, const ModelLayouts *);
    std::optional<std::uint32_t> type_kind(std::uint32_t hash);
    std::optional<std::uint32_t> indexed_type_kind(std::uint16_t index);
    /// @brief 根据真实物化范围选择 StreamingInfo 引用声明中对应的目录记录。
    const FeatureRecord *streaming_directory_layout(
        const FeatureField &directory, std::size_t metadata_bytes, diagnostics::Failure &);
    bool supports(std::uint32_t kind);
    /// @brief 原生 dispatcher 确认拒绝作为顶层发生项加载的类型。
    bool rejects_top_level(std::uint32_t kind);
    /// @brief 具备顶层原始字段观察所需的实际原生读取器。
    bool supports_observation(std::uint32_t kind);

    struct Scope {
        enum class Mode {
            complete,
            through,
            through_exact,
            through_if_present,
            isolated,
            available,
            /// @brief 地图图像依赖的包内投影。只解析独立内联的图像，遇到池依赖由调用方整包有序重试。
            image_records
        };
        Mode mode = Mode::complete;
        std::uint32_t type_hash = 0;
        bool capture = false;
        std::size_t ordinal = 0;
        bool isolate_failures = false;
        bool previous_unprepared = false;
        /// @brief 同一来源的额外目标类型，共用一次有序解析及各类型原有完成边界。
        std::vector<std::uint32_t> additional_types;
        /// @brief 字段请求所需的最后原始序号；有序准备到此即止，不读取后续已独立核验字段。
        std::optional<std::size_t> last_ordinal;
        /// @brief 仅为所选发生项记录字段与原始位置；继续使用普通的范围读取和依赖完成边界。
        bool observe_fields = false;
        /// @brief 仅在同步读取期间借用，禁止写入返回的会话。
        asset::RecordBatch *batch = nullptr;

        /// @brief ScriptBundle 按独立分配的根视图记录字段，允许一次有序读取覆盖包内同类型发生项。
        bool observe_type() const {
            return batch && mode == Mode::available && observe_fields && type_hash == 0xc8f5d7e2 && !capture &&
                isolate_failures && !previous_unprepared && !last_ordinal && additional_types.empty();
        }
    };
    /** @brief 验证模型名称字符串的终止、长度和 UTF-8；空字符串不输出名称。 */
    bool model_name_text(ByteSpan, std::optional<std::string> &, diagnostics::Failure &);
    class Context;
    /** @brief 独立核验的模型名称字段；不声明骨架、物理、材质或整条记录已经准备。 */
    struct ModelNameField {
        std::size_t ordinal = 0;
        std::uint64_t key = 0;
        std::string text;
    };
    /** @brief 一条真实 gamemodeinit 或 streaminginfo 发生项投影出的请求名称。 */
    struct SourceRequestField {
        std::size_t ordinal = 0;
        std::uint32_t type_hash = 0;
        std::uint64_t key = 0;
        std::vector<std::string> names;
    };
    /** @brief 无前序来源最后一轮的起始布局和逐记录成功位图，仅在同一解析范围复用。 */
    struct LayoutReplay {
        WireLayoutHints hints;
        std::string verified;
    };
    /** @brief 同一已核验来源的不可变目录准备；单记录解析独立复制必要状态，不重复遍历全目录。 */
    struct PreparedDirectory {
        std::shared_ptr<const Context> context;
        std::vector<Record> records;
        std::uint64_t bytes = 0;
        /// @brief 同一无前置来源已结构核验的布局约束；不保存临时记录或注册状态。
        mutable std::mutex layout_mutex;
        mutable WireLayoutHints layout_hints;
    };
    bool prepare_directory(ByteSpan,
        AssetDirectory &,
        std::shared_ptr<const PreparedDirectory> &,
        diagnostics::Failure &,
        std::stop_token);
    /**
     * @brief 结构读取实际消费外部资产头时使用的同步回调；类型和 key 来自已访问的原生资产引用。
     * @note 返回字节仅在当前解析调用内借用；提供方请求拥有来源和 lease，不导入共享池或登记顺序。
     */
    /// @brief 借用已绑定的资产头及其所属来源的布局，随读取上下文有效。
    struct AssetHeader {
        ByteSpan bytes;
        const ModelLayouts *layouts = nullptr;
    };
    using AssetHeaderReader = std::function<bool(std::uint32_t, std::uint64_t, AssetHeader &, diagnostics::Failure &)>;
    class Session {
    public:
        /**
         * @brief 只投影来源请求的实际发生项；成功的独立字段不发布原生池或完整记录准备。
         * @param[out] independent 全部字段在未知前序边界下独立闭合时为真；否则输出为空，调用者须一次有序准备。
         * @note 原 unit 仍核验 header 身份与完整物理范围；命名资产、默认重定向、地址查询及未验证共享绑定不走快路径。
         */
        static bool read_source_request_fields(WireInput,
            const AssetDirectory &,
            const PreparedDirectory &,
            std::vector<SourceRequestField> &,
            bool &independent,
            diagnostics::Failure &,
            std::stop_token,
            std::shared_ptr<const RegistryDefaults>);
        /**
         * @brief 同一冻结输入的模块名称闭包；完整 unit 只用于核验名称池，不发布部分原生资产。
         * @note bool 输出仅在全部所需字段和同 key 定义已闭合时为真；否则调用者仍执行原有有序读取。
         * 结果拥有文本，不借用临时 Context、Module 或字段 View。
         */
        static bool read_source_request_names(WireInput,
            const AssetDirectory &,
            const PreparedDirectory &,
            std::vector<SourceRequestField> &,
            bool &,
            diagnostics::Failure &,
            std::stop_token,
            std::shared_ptr<const RegistryDefaults>,
            memory::Budget &,
            memory::Lease &,
            std::uint64_t);
        /** @brief 按元数据投影模型身份和name+8；仅未决字段共用一次有序前缀。
         * @param[in] prepared_directory 同一已核验输入的目录准备，本次调用只恢复一次。
         * @param[in] prepare_ordered 独立Context销毁后，仅在需要有序前缀时同步请求覆盖指定末序号的原生会话。
         * @param[out] operation_output 成功时替换为非空名称；失败不发布部分结果。
         * @note 独立字段的临时unit始终回滚，不产生可复用的完整记录或前缀状态。
         */
        static bool read_model_names(WireInput,
            const AssetDirectory &,
            std::shared_ptr<const PreparedDirectory> prepared_directory,
            std::vector<ModelNameField> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            std::shared_ptr<const RegistryDefaults> defaults,
            const std::function<bool(std::size_t, std::shared_ptr<const Session> &, diagnostics::Failure &)> &
                prepare_ordered);
        /// @brief 有序类型投影的完成边界（末记录之后的序号），含原生附加注册类型，不含显式截断。
        static std::size_t ordered_end(std::span<const Record>, const Scope &);
        static bool parse(WireInput,
            const AssetDirectory &,
            std::shared_ptr<const Session> &operation_output,
            diagnostics::Failure &operation_failure,
            Scope = {},
            std::vector<std::shared_ptr<const Session>> previous = {},
            std::stop_token cancel = {},
            std::shared_ptr<const RegistryDefaults> defaults = {},
            std::string source_origin = {},
            std::shared_ptr<const PreparedDirectory> prepared_directory = {},
            const AssetHeaderReader &asset_headers = {},
            LayoutReplay *replay = nullptr);
        static bool unavailable(std::vector<std::shared_ptr<const Session>>,
            localization::Text state_gap,
            std::shared_ptr<const Session> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token);
        /// @brief 借用拥有型arena或稳定BODY页；按需IO使用本次调用的取消标记。
        bool bytes(View,
            ByteSpan &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        bool subview(View,
            std::size_t at,
            std::size_t size,
            View &operation_output,
            diagnostics::Failure &operation_failure) const;
        bool owns(View view) const {
            return view.owner == this->data.owner;
        }
        /// @brief 查询已提交的原生读取结果是否使用同尺寸候选布局。
        bool configured_record_variant(View view) const {
            return data.configured_record_variants.contains(view);
        }
        bool resolve(View,
            std::size_t field,
            std::optional<View> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
        bool assigned_asset(View,
            std::size_t field,
            std::optional<View> &operation_output,
            diagnostics::Failure &operation_failure) const;
        std::optional<View> default_redirect(View) const;
        bool assets_by_identity(std::uint32_t kind,
            std::uint64_t key,
            std::optional<View> &operation_output,
            diagnostics::Failure &operation_failure,
            std::optional<std::size_t> before = {},
            bool unique = false) const;
        bool record(
            std::size_t ordinal, const Record *&operation_output, diagnostics::Failure &operation_failure) const;
        std::span<const Record> records() const {
            return std::span(captured_records).first(parsed);
        }
        const std::vector<Record> &directory_records() const {
            return captured_records;
        }
        std::size_t consumed_bytes() const {
            return this->consumed;
        }
        bool complete() const {
            return is_complete;
        }
        /// @brief 查询实际注册可见性；不可见时reason给出该对象的缺口，不以会话首个错误替代。
        bool registry_visible(View, bool &visible, localization::Text &reason, diagnostics::Failure &failure) const;
        bool storage_verified(View view) const {
            return !this->data.unverified_allocations.contains({view.owner, view.allocation});
        }
        /// @brief 本Session新建arena和借用描述符字节；稀疏BODY页与前序证据各由其拥有者独立计费。
        std::uint64_t allocated_bytes() const {
            return owned_bytes + borrowed.capacity() * sizeof(decltype(borrowed)::value_type);
        }
        /// @brief 借用本会话使用的稀疏 BODY，供读取图估计退休成本；会话销毁前有效。
        const SparseBody *sparse_body() const {
            return input.sparse.get();
        }
        const Storage &storage() const {
            return this->data;
        }
        std::vector<std::pair<std::size_t, NativeSpan>> native_prefix() const;
        bool native_spans(View,
            std::vector<std::pair<std::size_t, NativeSpan>> &operation_output,
            diagnostics::Failure &operation_failure) const;
        bool native_range(View,
            std::optional<std::pair<std::size_t, std::size_t>> &operation_output,
            diagnostics::Failure &operation_failure) const;
        /// @brief 会话实际解析的有效 FF 正文，在会话存活期间借用。
        const WireInput &wire_body() const {
            return input;
        }
        bool native_edges(View, NativeEdges &operation_output, diagnostics::Failure &operation_failure) const;

    private:
        friend class Context;
        std::optional<RegistryFrontier> registry_frontier(std::uint32_t, std::uint64_t, View) const;
        struct AssetIndex {
            struct Failure {
                std::size_t asset;
                diagnostics::Failure error;
            };
            std::map<std::uint64_t, std::vector<std::size_t>> keys;
            std::vector<Failure> failures;
        };
        mutable std::mutex asset_index_mutex;
        mutable std::map<std::uint32_t, AssetIndex> asset_indexes;
        Storage data;
        std::uint64_t owned_bytes = 0;
        WireInput input;
        std::vector<std::optional<std::pair<std::size_t, std::size_t>>> borrowed;
        std::vector<Record> captured_records;
        std::size_t parsed = 0, consumed = 0, record_base = 0;
        bool is_complete = false;
        std::set<View> imported_bindings;
        // Retain lifetimes, but lookup still requires the explicit direct chain.
        std::vector<std::shared_ptr<const Session>> previous;
    };
    /**
     * @brief 按原生布局解释有界物理输入、arena 分配及引用绑定的私有读取上下文。
     * @note 构造输入 span 为借用，底层存储须覆盖使用期；前序 Session 用共享所有权保留，查找仍遵循明确链路。
     * 未知布局与状态缺口通过原有诊断报告，不把逻辑 View 转成宿主指针。
     */
    class Context {
    public:
        Context(WireInput, std::vector<std::shared_ptr<const Session>>, std::stop_token, bool, AssetHeaderReader = {});
        bool initialize(diagnostics::Failure &operation_failure);
        /** @brief 恢复同源不可变目录的私有副本，重新分配 arena 身份；仅用于无前序来源的孤立读取。 */
        void restore_directory(const Context &);
        bool project_values = false;
        /// @brief 只供独立名称字段读取；model walker在name+8结束，调用者不得提交为完整unit。
        bool model_name_fields = false;
        /// @brief 仅投影来源请求字段；不发布完整资产、登记或未消费尾部的准备结果。
        bool source_request_fields = false;
        /// @brief 所属来源名称闭包的临时上下文；仍须完整 Module 与原生字段绑定，绝不跨会话发布。
        bool source_request_names = false;
        WireLayoutMask wire_layout_choices{}, wire_layout_used{};
        WireLayoutHints wire_layout_hints;
        bool deferred_layout = false;
        bool view_extent_failure = false;
        bool alternative(WireLayout layout) {
            const auto index = static_cast<std::size_t>(layout);
            wire_layout_used.set(index);
            return wire_layout_choices.test(index);
        }

        diagnostics::Failure failure(
            std::uint32_t rva, std::size_t at, const char *code, localization::Text message) const;
        bool check(diagnostics::Failure &operation_failure) const {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            return true;
        }
        /**
         * @brief 在 count × stride 前核验范围；rva/at 仅用于定位原生读取诊断。
         */
        bool checked_size(std::size_t count,
            std::size_t stride,
            std::size_t &operation_output,
            diagnostics::Failure &operation_failure,
            std::uint32_t rva = 0,
            std::size_t at = 0) const;
        bool physical_bytes(std::size_t,
            ByteSpan &operation_output,
            diagnostics::Failure &operation_failure,
            std::uint32_t rva = 0,
            std::size_t at = 0);
        template<class T>
        bool physical(
            T &operation_output, diagnostics::Failure &operation_failure, std::uint32_t rva = 0, std::size_t at = 0) {
            ByteSpan bytes;
            if (!physical_bytes(sizeof(T), bytes, operation_failure, rva, at)) {
                return false;
            }
            operation_output = decode<T>(bytes);
            return true;
        }
        bool skip(std::size_t, diagnostics::Failure &operation_failure, std::uint32_t rva = 0, std::size_t at = 0);
        bool allocate(std::size_t, View &operation_output, diagnostics::Failure &operation_failure);
        bool read(std::size_t,
            std::pair<View, bool> &operation_output,
            diagnostics::Failure &operation_failure,
            std::uint32_t rva = 0x2327420,
            std::size_t field = 0);
        bool bytes(View,
            ByteSpan &operation_output,
            diagnostics::Failure &operation_failure,
            const ModelLayouts **layout = nullptr,
            std::uint32_t *changelist = nullptr) const;
        template<class T>
        /**
         * @brief 从已核验 View 的字节范围读取一个显式 T 字段。
         * @param[in] view 所属 arena 的逻辑范围。
         * @param[in] at view 内的字节偏移。
         * @param[out] operation_output 成功后可消费的解码值。
         * @param[out] operation_failure 范围或来源失败诊断。
         * @param[in] rva 原生布局依据的定位标记，0 表示未指定。
         */
        bool field(View view,
            std::size_t at,
            T &operation_output,
            diagnostics::Failure &operation_failure,
            std::uint32_t rva = 0) const {
            if (at > view.size || sizeof(T) > view.size - at) {
                operation_failure = failure(rva,
                    at,
                    "object-bounds",
                    qcodex::localization::message("message.zone.serialized_field_exceeds_its_object"));
                return false;
            }
            view.offset += at;
            view.size = sizeof(T);
            ByteSpan wire;
            if (!bytes(view, wire, operation_failure)) {
                return false;
            }
            operation_output = decode<T>(wire);
            if (capture_fields) {
                constexpr auto encoding = std::is_floating_point_v<T> ? ObservedField::Kind::floating_point
                    : std::is_signed_v<T>                             ? ObservedField::Kind::signed_integer
                                                                      : ObservedField::Kind::unsigned_integer;
                observe_field(view, 0, {.kind = encoding, .width = sizeof(T), .reader = rva});
            }
            return true;
        }
        bool subview(View,
            std::size_t at,
            std::size_t size,
            View &operation_output,
            diagnostics::Failure &operation_failure,
            std::uint32_t rva = 0) const;
        template<class F> bool with_stream(std::uint32_t stream, F &&call, diagnostics::Failure &operation_failure) {
            if (stream >= 16) {
                operation_failure = failure(0x233a200,
                    0,
                    "semantic_unknown",
                    qcodex::localization::message("message.zone.invalid_logical_stream"));
                return false;
            }
            struct Restore {
                std::uint32_t &value;
                std::uint32_t old;
                ~Restore() {
                    value = old;
                }
            } restore{logical_stream, logical_stream};
            logical_stream = stream;
            return std::forward<F>(call)(*this, operation_failure);
        }
        template<class F, class T>
        bool with_stream(std::uint32_t stream, F &&call, T &operation_output, diagnostics::Failure &operation_failure) {
            return with_stream(stream, [&](Context &context, diagnostics::Failure &failure) {
                return std::forward<F>(call)(context, operation_output, failure);
            }, operation_failure);
        }
        template<class F> bool with_recursion(std::uint32_t rva, F &&call, diagnostics::Failure &operation_failure) {
            if (recursion >= 512) {
                operation_failure = failure(rva,
                    0,
                    "resource_limit",
                    qcodex::localization::message("message.zone.reader_nesting_exceeds_provider_policy"));
                return false;
            }
            struct Restore {
                std::size_t &value;
                ~Restore() {
                    --value;
                }
            } restore{recursion};
            ++recursion;
            return std::forward<F>(call)(*this, operation_failure);
        }
        bool cstring(View &operation_output, diagnostics::Failure &operation_failure);
        bool reference_slot(
            View, std::size_t, std::uint32_t rva, std::uint64_t key, diagnostics::Failure &operation_failure);
        bool begin_reference(std::uint64_t key,
            std::uint32_t pass,
            bool remember,
            Reference &operation_output,
            diagnostics::Failure &operation_failure,
            bool consumes_pooled_value = true,
            ReferenceEffects effects = ReferenceEffects::nested);
        bool bind_reference(Reference &, View, View &operation_output, diagnostics::Failure &operation_failure);
        /// @brief 将首次登记的名称与当时的缺口范围一同纳入回滚。
        void register_name(std::uint64_t token, View view);
        bool finish_reference(Reference &, diagnostics::Failure &operation_failure);
        bool asset_pointer(
            View, std::size_t, std::uint32_t kind, std::uint32_t rva, diagnostics::Failure &operation_failure);
        bool asset_target(View,
            std::size_t,
            std::uint32_t kind,
            std::uint32_t rva,
            std::optional<View> &operation_output,
            diagnostics::Failure &operation_failure) const;
        /** @brief 读取结构长度依赖的实际资产头；先保持本地原生登记语义，再解析外部类型引用。 */
        bool asset_header(View, std::size_t, std::uint32_t, std::uint32_t, AssetHeader &, diagnostics::Failure &) const;
        bool find_completed(std::uint32_t kind,
            std::uint64_t key,
            std::optional<View> &operation_output,
            diagnostics::Failure &operation_failure,
            std::optional<std::size_t> before = {}) const;
        bool import_previous_pools(diagnostics::Failure &operation_failure);
        bool state_barrier(localization::Text reason,
            diagnostics::Failure &operation_failure,
            bool local_names = true,
            std::optional<ByteSpan> serialized = {},
            std::uint64_t root_key = 0,
            std::optional<std::pair<std::uint32_t, std::uint64_t>> root_registration = {},
            std::shared_ptr<const StateKeyGap> replay = {});
        bool require_state(std::string_view name_space,
            std::uint64_t token,
            diagnostics::Failure &operation_failure,
            std::optional<std::size_t> field = {}) const;
        bool require_registry_entry(std::uint32_t registry_kind,
            View,
            std::uint64_t key,
            diagnostics::Failure &operation_failure,
            std::optional<std::size_t> field = {},
            std::optional<RegistryFrontier> after = {}) const;
        bool begin_unit(diagnostics::Failure &operation_failure);
        void commit_unit();
        void rollback_unit();
        template<class Map> auto &edit(Map &map, const typename Map::key_type &key) {
            if (transaction) {
                const auto found = map.find(key);
                std::optional<typename Map::mapped_type> old;
                if (found != map.end()) {
                    old = found->second;
                }
                undo.emplace_back([&map, key, old = std::move(old)]() mutable {
                    if (old) {
                        map.insert_or_assign(key, std::move(*old));
                    } else {
                        map.erase(key);
                    }
                });
            }
            return map[key];
        }
        template<class Map> void erase(Map &map, const typename Map::key_type &key) {
            edit(map, key);
            map.erase(key);
        }
        bool capture(std::size_t start,
            std::size_t length,
            std::optional<View>,
            std::string_view role,
            diagnostics::Failure &operation_failure);
        bool registered_asset(std::uint32_t kind,
            std::uint64_t key,
            std::optional<View> &operation_output,
            diagnostics::Failure &operation_failure,
            std::optional<std::size_t> field = {});
        bool assign_registered_asset(std::uint32_t kind,
            std::uint64_t key,
            std::optional<View> &operation_output,
            diagnostics::Failure &operation_failure,
            std::optional<std::size_t> field = {});
        bool registry_asset_completed(std::size_t asset, diagnostics::Failure &operation_failure);
        bool register_default_replacement(std::size_t asset, diagnostics::Failure &operation_failure);
        View redirect_default(View) const;

        /// @brief 关联本次实际读取的字段或数组范围，外部子资产仍归自己的读取器。
        void observe_model_field(View parent, std::size_t offset, iw_fastfile::ModelFieldRead field);
        bool capture_model = false;
        /// @brief 记录目标发生项本体的原字段，嵌套资产继续由各自读取单元解释。
        void observe_field(View parent, std::size_t offset, ObservedField field) const;
        /// @brief 记录已读取父对象内原位的独立结构，盘面字节由父对象持有。
        void observe_embedded(View parent,
            View child,
            std::string_view name,
            std::size_t array_stride = 0,
            std::span<const iw_fastfile::SourceWord> parent_words = {});
        /// @brief 在原始资产投影中使用当前读取的布局字段与绑定。
        void observe_layout(View, std::span<const iw_fastfile::SourceWord>);
        /// @brief 在目标读取单元提交前记录已按本机注册规则核对的根键。
        void observe_root_identity(View root, std::uint32_t kind);
        /// @brief 为当前读取单元已记录的成员标记提供方确认的原名、数量公式与分支。
        void describe_field(View,
            std::size_t,
            std::string_view name,
            std::string_view count_expression = {},
            std::string_view branch = {}) const;
        /// @brief 保存数组计数字段的原始位置及已核验的逻辑分配对齐。对齐单位为字节。
        void set_array_count_source(
            View, std::size_t slot, std::size_t count_offset, std::size_t width, std::size_t alignment = 0) const;
        bool capture_fields = false;
        /// @brief 本次只记录所选读取单元的源位置，其他已准备资产保留正常读取行为。
        bool field_spans_only = false;
        bool records_source_positions() const;

        WireInput input;
        std::size_t cursor = 0;
        std::size_t physical_limit = 0;
        std::stop_token cancel;
        std::vector<std::shared_ptr<const Session>> previous;
        AssetHeaderReader asset_headers;
        Storage data;
        std::uint32_t kind = UINT32_MAX, logical_stream = 1;
        std::size_t ordinal = SIZE_MAX, recursion = 0, completed_assets = 0;
        std::int64_t reference_depth = 0;
        std::optional<Slot> pending;
        std::vector<std::size_t> asset_stack;
        std::vector<BufferDescriptor> buffer_descriptors{{0, 16, 0}};
        std::shared_ptr<const RegistryDefaults> registry_defaults;
        mutable std::map<std::uint32_t, RegistryIndex> registry_indexes;
        bool registry_index(std::uint32_t, const RegistryIndex *&, diagnostics::Failure &) const;

    private:
        friend class Session;
        mutable ObservedFields unit_fields;
        ObservedStructures unit_structures;
        ObservedLayouts unit_layouts;
        std::set<std::size_t> unit_initializations;
        /// @brief 借用本轮闭包外层的负筛，只索引在原生 unit 事务之外追加的完整区间。
        struct GapBlock {
            std::size_t first;
            const GapFilter *filter;
        };
        std::vector<GapBlock> gap_blocks;
        struct PoolGapProof {
            std::size_t gap_count = 0;
            std::weak_ptr<const StateKeyGap> tail;
            bool affected = false;
        };
        /** @brief 已核验的不可变gap前缀；首范围和末端身份同时区分注册完成边界及回滚重放。 */
        mutable std::map<std::tuple<StateKeySpace, std::uint64_t, std::size_t, std::optional<std::uint32_t>>,
            PoolGapProof>
            gap_proofs;
        bool gap_affected(StateKeySpace,
            std::uint64_t,
            std::size_t,
            const localization::Text *&,
            diagnostics::Failure &,
            std::optional<std::uint32_t> registry_kind = {}) const;
        struct RegistryUndo {
            enum class Kind {
                history,
                failure,
                error
            };
            std::uint32_t type = 0;
            std::uint64_t key = 0;
            std::size_t size = 0;
            Kind kind = Kind::history;
        };
        mutable std::vector<RegistryUndo> registry_undo;
        /// @brief 已提交分配被真实覆写时，回滚后须重建身份；普通记录失败仅撤销本unit尾部。
        bool unit_registry_overwritten = false;
        void capture_binding(const Reference &);
        bool materialize(std::size_t allocation, diagnostics::Failure &operation_failure);
        bool directory_only = false;
        std::size_t allocated = 0;
        std::vector<std::optional<std::pair<std::size_t, std::size_t>>> borrowed;
        std::set<std::uint64_t> previous_cache;
        bool transaction = false;
        std::vector<std::function<void()>> undo;
        std::size_t unit_allocations = 0, unit_assets = 0, unit_bytes = 0, unit_completed = 0;
        std::size_t unit_spans = 0, unit_aliases = 0;
        std::int64_t unit_reference_depth = 0;
        std::size_t unit_cursor = 0, unit_state_floor = 0, unit_shared_key_gaps = 0;
        std::optional<localization::Text> unit_state_gap, unit_name_gap, unit_shared_unbounded_gap,
            unit_registry_unbounded_gap;
        bool unit_capture_suspended = false;
    };
    bool directory(Context &, std::vector<Record> &operation_output, diagnostics::Failure &operation_failure);
    bool walk_generated(Context &, std::uint32_t kind, diagnostics::Failure &operation_failure);
    bool walk_serialized(Context &,
        std::uint32_t kind,
        std::uint64_t key,
        std::optional<View> &operation_output,
        diagnostics::Failure &operation_failure);
    bool walk_reader(Context &, diagnostics::Failure &operation_failure);
    using Child = std::function<bool(Context &, View, diagnostics::Failure &)>;
    bool array(Context &,
        View,
        std::size_t at,
        std::size_t count,
        std::size_t stride,
        bool gated,
        std::uint32_t rva,
        std::optional<View> &operation_output,
        diagnostics::Failure &operation_failure,
        const Child &child = {},
        std::size_t alignment = 1);
    bool reference_array(Context &,
        View,
        std::size_t at,
        std::size_t count,
        std::size_t stride,
        bool gated,
        std::uint32_t rva,
        const Child &,
        bool size_before_reference,
        std::optional<View> &operation_output,
        diagnostics::Failure &operation_failure,
        std::size_t alignment = 1,
        bool value_rows = false);
    // For native readers that fetch the count only after the inline-reference gate.
    bool reference_array(Context &,
        View,
        std::size_t at,
        const std::function<bool(std::size_t &, diagnostics::Failure &)> &read_count,
        std::size_t stride,
        bool gated,
        std::uint32_t rva,
        const Child &,
        std::optional<View> &operation_output,
        diagnostics::Failure &operation_failure);
    bool structured_supports(std::uint32_t kind);
    bool walk_structured(Context &, diagnostics::Failure &operation_failure);
    bool graphics_supports(std::uint32_t kind);
    bool walk_graphics(Context &, diagnostics::Failure &operation_failure);
    bool walk_streaming_info(Context &, diagnostics::Failure &operation_failure);
    bool walk_surfaces(Context &, diagnostics::Failure &operation_failure);
    bool walk_physics_asset(Context &, diagnostics::Failure &operation_failure);
    /// @brief 物理调试资产的 stream 15 本地记录与缓冲物化。
    bool walk_physics_debug_data(Context &, diagnostics::Failure &operation_failure);
    bool walk_model(Context &, diagnostics::Failure &operation_failure);
    bool models_supports(std::uint32_t kind);
    bool feature_settings_supports(std::uint32_t kind);
    bool walk_feature_settings(Context &, diagnostics::Failure &operation_failure);
    bool world_inputs_supports(std::uint32_t kind);
    bool walk_world_inputs(Context &, diagnostics::Failure &operation_failure);
    bool read_feature_data_array(Context &, View, diagnostics::Failure &operation_failure);
    /// @brief 读取已绑定的武器或角色属性数据，沿共享声明保留属性子体分支。
    bool read_feature_property_array(Context &, View, diagnostics::Failure &);
    /// @brief 按绑定到当前来源的声明读取指定记录的有序子体。
    bool read_feature_record(Context &, View, const FeatureRecord &, diagnostics::Failure &);
    /// @brief 专用遍历在其原生读取顺序中解释指定的配置步骤，step 为已验证的 read_order 索引。
    bool read_feature_step(Context &, View, const FeatureRecord &, std::size_t step, diagnostics::Failure &);
    /// @brief 专用遍历复用声明的数组计数与绑定，child 解释已绑定的行。
    bool read_feature_array(Context &, View, const FeatureField &, const Child &child, diagnostics::Failure &);
    /// @brief 用来源配置定位内嵌 data 记录，按原生引用读取其有序子体。
    bool read_feature_data_field(Context &,
        View,
        std::size_t offset,
        std::uint32_t rva,
        diagnostics::Failure &,
        std::string_view observed_name = {});
    bool string_field(Context &, View, std::size_t at, std::uint32_t rva, diagnostics::Failure &operation_failure);
    bool read_buffer(Context &, View, diagnostics::Failure &operation_failure);
    /** @brief 按当前资产布局读取同一种原生缓冲绑定。 */
    bool read_buffer_at(Context &,
        View,
        std::size_t slot,
        std::size_t size_at,
        std::size_t flags_at,
        std::uint32_t inline_mask,
        diagnostics::Failure &);

    struct DirectoryEntry {
        std::uint32_t type_hash = 0;
        std::optional<std::uint64_t> name_key;
        bool walked = false, materialized = false;
    };
    struct DirectoryDiagnostic {
        std::string code;
        localization::Text message;
        std::size_t ordinal = 0, consumed = 0;
    };
    struct DirectoryIndex {
        std::uint64_t declared_slots = 0;
        std::vector<DirectoryEntry> entries;
        std::uint64_t scriptstring_count = 0;
        std::size_t consumed = 0;
        std::optional<DirectoryDiagnostic> diagnostic;
        static bool parse(ByteSpan,
            DirectoryIndex &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {},
            std::span<const std::uint32_t> selected_types = {});
    };
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
