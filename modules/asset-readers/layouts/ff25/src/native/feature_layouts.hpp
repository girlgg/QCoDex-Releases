#pragma once

#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    enum class WireLayout : std::size_t;
}

namespace qcodex::asset_readers::ff25::native {
    /// @brief 由原生有序配置读取器处理的根种类。
    inline constexpr std::uint32_t feature_layout_kinds[] = {9,
        22,
        24,
        25,
        26,
        27,
        28,
        29,
        30,
        31,
        32,
        33,
        34,
        35,
        36,
        37,
        38,
        39,
        40,
        42,
        44,
        45,
        46,
        47,
        52,
        53,
        54,
        55,
        56,
        57,
        58,
        59,
        60,
        61,
        62,
        67,
        68,
        69,
        70,
        71,
        72,
        73,
        74,
        75,
        76,
        77,
        78,
        80,
        81,
        82,
        83,
        84,
        85,
        87,
        88,
        89,
        90,
        91,
        92,
        93,
        94,
        95,
        96,
        97,
        98,
        101,
        102,
        104,
        105,
        106,
        107,
        109,
        110,
        111,
        112,
        113,
        114,
        115,
        116,
        117,
        118,
        119,
        120,
        121,
        122,
        124,
        125,
        126,
        127,
        128,
        129,
        130,
        131,
        133,
        135,
        136,
        137,
        139,
        140,
        141,
        142,
        143,
        144,
        145,
        146,
        147,
        148,
        149,
        150,
        151,
        152,
        153,
        154,
        155,
        156,
        157,
        158,
        159,
        160,
        161,
        162,
        163,
        164,
        166,
        167,
        168,
        169,
        170,
        171,
        172,
        173,
        174,
        175,
        176,
        177,
        178,
        179,
        180,
        181,
        182,
        184,
        185,
        187,
        189,
        190,
        192,
        193,
        194,
        196,
        197,
        199,
        200,
        201,
        202,
        203,
        204,
        205,
        206,
        208,
        209,
        210,
        211,
        212,
        213,
        214,
        215,
        216,
        218,
        219,
        220,
        221,
        222,
        223,
        224,
        225,
        226,
        228,
        229,
        231,
        232,
        234,
        236,
        237,
        238,
        239,
        240,
        241,
        242,
        243,
        244,
        245,
        246,
        247,
        248,
        250,
        253,
        254,
        256,
        257,
        258,
        259,
        262,
        263,
        265,
        266,
        267,
        268,
        269,
        270,
        271,
        272,
        273,
        274,
        275,
        277,
        278,
        281,
        282,
        283,
        284,
        285,
        286,
        287,
        288,
        289,
        290,
        292,
        293,
        294,
        295,
        296,
        297,
        298,
        299,
        300,
        302,
        303,
        304,
        305,
        307,
        309,
        312,
        314,
        318,
        322,
        323,
        324,
        325,
        326,
        329,
        330,
        331,
        334,
        335,
        336,
        337,
        338,
        339,
        340,
        342,
        343,
        344,
        346,
        347,
        349,
        351,
        352,
        353,
        355,
        357,
        358,
        359,
        360,
        361,
        362,
        364,
        366,
        368,
        369,
        370,
        371,
        372,
        373,
        376,
        377,
        378,
        379,
        381,
        382,
        383,
        386,
        388,
        389,
        390,
        391,
        393,
        395,
        399,
        400,
        401,
        402,
        403,
        404,
        405,
        407,
        412,
        417,
        418,
        419,
        421,
        422,
        423,
        424};

    enum class FeatureAction : std::uint8_t {
        asset,
        cstring,
        script_string,
        script_string_physical,
        name_pool_register,
        name_pool_lookup,
        array,
        inline_array,
        embedded,
        variant,
        reference_record,
        wire_reference,
        tagged_data,
        tagged_properties,
        buffer,
        stream_buffer,
        unsupported,
        repeat_assets
    };
    struct FeatureRecord;

    /// @brief 从布局中声明的名称取得已有的原生来源标记。
    std::optional<fastfile::zone::WireLayout> feature_wire_layout(std::string_view name);

    /// @brief 一个有序的原生子体。RVA 保留原读取地址供诊断。
    struct FeatureField {
        struct Condition {
            std::size_t offset = 0, width = 0;
            std::uint64_t mask = UINT64_MAX;
            std::vector<std::uint64_t> values;
            bool invert = false;
        };
        struct AlternativeElement {
            const FeatureRecord *record = nullptr;
            Condition when;
        };
        /// @brief 来源标记决定引用的元素形状，保留探测相对于绑定的时机。
        struct WireElement {
            fastfile::zone::WireLayout wire;
            const FeatureRecord *record;
            bool before_binding;
            bool use_bound_extent;
            bool require_slot;
            bool probe_zero_count;
            std::optional<fastfile::zone::WireLayout> preferred_wire;
        };
        /// @brief 绑定完成后使用的计数乘数。偏移相对于当前记录或直接父记录。
        struct CountTerm {
            std::size_t offset = 0, width = 0;
            bool parent = false;
            std::optional<std::uint64_t> literal;
            std::optional<std::size_t> range_end;
            std::uint64_t scale = 1, add = 0, mask = UINT64_MAX;
        };
        FeatureAction action = FeatureAction::asset;
        struct NameRegistration {
            std::size_t key_size = 0, key_offset = 0, record_size = 0;
            std::uint64_t skip_mask = 0;
        };
        std::optional<NameRegistration> name_registration;
        std::string name;
        std::size_t offset = 0;
        std::uint32_t kind = 0, rva = 0;
        /// @brief 数组行的原生核验地址，缺省时用槽的读取地址。
        std::uint32_t row_rva = 0;
        std::size_t count_offset = 0, count_width = 0, stride = 0, alignment = 1;
        std::size_t flags_offset = 0;
        std::uint32_t inline_mask = 0;
        std::optional<std::size_t> fixed_count;
        std::optional<std::uint32_t> stream;
        bool gated = false, signed_count = false, deferred_count = false, eager_count = false,
             require_buffer_extent = false, wrap_byte_extent = false, extent_after_reference = false,
             extent_before_reference = false, defer_extent_check = false;
        std::optional<Condition> condition;
        std::optional<Condition> count_condition;
        std::optional<std::size_t> count_add;
        /// @brief 计数与同宽字段相等时，原读取器仍打开槽，但取空范围。
        std::optional<std::size_t> count_when_different;
        /// @brief 有符号计数扩展后增加的无符号长度，再执行原生范围检查。
        std::uint32_t signed_count_add = 0;
        /// @brief 无符号计数进入数组步长计算之前保留的位。
        std::uint64_t count_mask = UINT64_MAX;
        struct ImageCount {
            std::size_t slot;
            std::string field;
        };
        /// @brief 从先前绑定的图像头中读取当前数组的元素数。
        std::optional<ImageCount> image_count;
        struct BoundCount {
            std::size_t slot, offset, width;
        };
        /// @brief 在已绑定的固定行表中取计数，槽和值偏移相对不同记录。
        std::optional<BoundCount> bound_count;
        std::vector<CountTerm> count_terms;
        std::uint64_t count_limit = UINT64_MAX, count_divisor = 1, count_bias = 0, count_post_scale = 1,
                      count_post_bias = 0;
        /// @brief 根据当前记录或父记录的盘面值选择数组除数。
        struct ConditionalDivisor {
            Condition condition;
            std::uint64_t divisor = 1;
            bool parent = false;
        };
        std::optional<ConditionalDivisor> conditional_divisor;
        bool wrap_count_product = false, count_requires_slot = false, sum_count_terms = false;
        std::string count_expression;
        std::string signed_count_message;
        /// @brief 原始数组在打开绑定前报告乘积溢出时使用的诊断。
        std::string count_overflow_message;
        std::string unsupported_message;
        std::string unsupported_code = "semantic_unknown";
        std::optional<std::size_t> unsupported_offset;
        const FeatureRecord *element = nullptr;
        bool buffer_element = false;
        const FeatureRecord *buffer_inline_element = nullptr;
        /// @brief 元素只用于观察原始字段，绑定按值载荷处理。
        bool value_rows = false;
        /// @brief 内联资产表按所属记录偏移访问槽，保留绑定诊断的原始字段坐标。
        bool owner_asset_slots = false;
        /// @brief 保留脚本字符串的完整源键，供角色组装复用。
        bool retain_script_source = false;
        /// @brief 保留字段及传输字位置，供原生片段导出。
        bool retain_script_location = false;
        /// @brief 直接读取传输脚本值时的原生诊断位置，缺省为当前盘面字段。
        std::optional<std::size_t> transport_diagnostic_offset;
        /// @brief 老式有符号计数按原生大小转换，统一在载荷大小检查处拒绝越界。
        bool sign_extend_count = false;
        /// @brief 非空引用进入同一读取结构，保留原生重入深度。
        bool recurse = false;
        bool recursive_rows = false;
        /// @brief 将已有的计数来源传入子体，用于取上层记录的声明数量。
        bool keep_count_scope = false;
        std::optional<AlternativeElement> alternative_element;
        std::optional<WireElement> wire_element;
        std::size_t selector_offset = 0, selector_width = 0, variant_width = 0;
        /// @brief 引用形状由上层声明的记录选择，并在访问此槽时读取选择值。
        bool selector_from_parent = false;
        std::uint64_t selector_mask = UINT64_MAX;
        std::map<std::uint64_t, const FeatureRecord *> variants;
        /// @brief 同一个原始槽按选择值使用不同注册种类和读取诊断地址。
        struct AssetVariant {
            std::uint32_t kind, rva;
        };
        std::map<std::uint64_t, AssetVariant> asset_variants;
        /// @brief 有序选择同一引用的来源体，按声明保留来源探测相对于绑定的时机。
        struct WireReference {
            struct Choice {
                /// @brief 非零时按引用所属来源的构建号选择，互斥于 wire 探测。
                std::uint32_t changelist = 0;
                std::vector<fastfile::zone::WireLayout> wires;
                const FeatureRecord *record = nullptr;
                std::optional<std::uint32_t> root_kind;
                std::optional<std::uint32_t> rva;
            };
            const FeatureRecord *record = nullptr;
            std::vector<Choice> choices;
            /// @brief 无前置分支命中时，内联引用按来源选版，复用引用按其核验范围。
            std::optional<std::pair<fastfile::zone::WireLayout, const FeatureRecord *>> bound_variant;
            /// @brief 此构建未登记本标签，仍按该字段的未知标签规则校验。
            std::uint32_t absent_changelist = 0;
            std::uint32_t rva = 0, probe_slot_rva = 0;
            bool gated = true, select_after_binding = false, extent_before_reference = true;
        };
        std::map<std::uint64_t, WireReference> wire_references;
        /// @brief 槽存在且标签未声明时，保留源读取器的已知拒绝范围和豁免值。
        struct UnknownReference {
            std::uint64_t through;
            std::vector<std::uint64_t> except;
            std::uint32_t rva = 0;
            bool at_selector_field = false;
            bool format_selector_hex = false;
        };
        std::optional<UnknownReference> unknown_reference;
        bool probe_reference_slot = false, visit_empty_reference = false;
        std::size_t repeated_offset = 0;
        std::uint8_t repeat_value = 0;
        std::vector<const FeatureField *> repeated_assets;
    };

    /// @brief 各来源冻结的固定记录和有序子体，供遍历和资料页使用。
    struct FeatureRecord {
        /// @brief 原生根头读取的诊断地址。零沿用普通根头诊断。
        std::uint32_t root_read_rva = 0;
        /// @brief 字段消费完毕后读取的传输脚本字，不声明未知盘面槽。
        struct TransportScriptWords {
            std::size_t count = 0;
            std::uint32_t rva = 0;
        };
        struct SourceRequest {
            std::size_t last = 0;
            std::size_t guard_before = 0;
            std::uint32_t guard_rva = 0;
            FeatureField::Condition stop_when;
        };
        /// @brief 在相同尺寸的记录中按来源和字段条件选择读取体。任一条件成立才探测来源。
        struct WireChoice {
            struct Difference {
                std::size_t slot, first, second, width;
                std::uint32_t second_rva;
            };
            struct Positive {
                std::size_t slot, value, width;
            };
            /// @brief 名称池证据在来源探测前选择共用子体。记录的尺寸用于核验候选池项。
            struct NamePoolEvidence {
                std::size_t earlier, fallback, candidate;
                const FeatureRecord *pool_record;
                std::uint32_t fallback_rva;
            };
            fastfile::zone::WireLayout wire;
            const FeatureRecord *record = nullptr;
            std::vector<std::vector<std::pair<std::size_t, std::size_t>>> any_present;
            std::vector<Difference> any_different;
            std::vector<Positive> any_positive;
            std::optional<fastfile::zone::WireLayout> preferred_wire;
            std::optional<fastfile::zone::WireLayout> alternate_wire;
            std::optional<NamePoolEvidence> name_pool_evidence;
            std::uint32_t rva = 0;
        };
        iw_fastfile::RecordLayout wire;
        std::vector<FeatureField> fields;
        std::map<std::string, std::uint64_t, std::less<>> constants;
        std::optional<SourceRequest> source_request;
        std::optional<TransportScriptWords> transport_script_words;
        std::optional<WireChoice> wire_choice;
        /// @brief 有原生递归上限的行在消费其子体前进入上下文的递归检查。
        std::optional<std::uint32_t> recursion_rva;
        /// @brief 含父记录计数的布局只允许从该声明进入。
        const FeatureRecord *count_parent = nullptr;
        bool root = false;
        /// @brief 借用同一来源布局中的有序字段。
        const FeatureField *child(std::string_view) const;
    };

    struct FeatureRoot {
        struct Alternative {
            std::vector<fastfile::zone::WireLayout> wires;
            const FeatureRecord *record;
            /// @brief 非零时只匹配所属 FF 的有效构建号，不参与候选布局重试。
            std::uint32_t changelist = 0;
        };
        /// @brief 两份同尺寸记录在共同前导读完后，以已验证名称池载荷判定布局。
        struct PoolChoice {
            const FeatureRecord *base;
            const FeatureRecord *candidate;
            const FeatureField *prefix;
            const FeatureField *base_groups;
            const FeatureField *candidate_groups;
            fastfile::zone::WireLayout tie_break;
            std::uint32_t rva;
        };
        /// @brief 仅当根中声明的槽非空时探测来源标记，选择同尺寸记录。
        struct SlotChoice {
            const FeatureRecord *base;
            const FeatureRecord *candidate;
            std::vector<std::pair<std::size_t, std::size_t>> slots;
            fastfile::zone::WireLayout wire;
            std::uint32_t rva;
        };
        const FeatureRecord *fallback = nullptr;
        std::vector<Alternative> alternatives;
        std::optional<PoolChoice> pool_choice;
        std::optional<SlotChoice> slot_choice;
        bool bounded_prefix = false;

        /// @brief 对仅按构建分支的根返回来源记录，其他构建沿用默认根。
        const FeatureRecord &for_build(std::uint32_t changelist) const {
            for (const auto &variant : alternatives) {
                if (variant.changelist && variant.changelist == changelist) {
                    return *variant.record;
                }
            }
            return *fallback;
        }
    };

    /// @brief 配装读取的数组坐标来自已核验的原生数组及其子行。
    struct WeaponReferenceArray {
        std::size_t slot, count, stride, entry;
        std::uint32_t kind;
    };

    /// @brief 配装与名称读取复用此已绑定根的同一批字段声明。
    struct WeaponProjection {
        struct AttachmentGroup {
            WeaponReferenceArray alternatives;
            std::size_t fixed;
        };
        std::size_t label, internal_name;
        std::uint32_t attachment_count_mask;
        std::vector<AttachmentGroup> attachment_groups;
        WeaponReferenceArray blueprints;
        const FeatureField *metadata = nullptr;
        std::vector<std::size_t> model_candidates;
        std::optional<std::size_t> viewmodel_slot;
        std::array<const FeatureField *, 2> hand_animations{};
    };

    /// @brief 配装保留原生的主模型、次模型和条件模型槽顺序。
    inline constexpr std::string_view attachment_model_fields[] = {"world_model", "secondary_model", "model_choice"};

    inline constexpr std::string_view feature_data_array_children[] = {"array_00", "array_08", "values"};
    inline constexpr std::string_view feature_data_entry_children[] = {"values", "array_10", "array_00", "payload"};
    inline constexpr std::string_view feature_data_object_children[] = {"arrays", "lists"};
    inline constexpr std::string_view feature_buffer_children[] = {"inline_bytes", "external_bytes"};
    inline constexpr std::string_view sparse_weather_scale_fields[] = {
        "scale_0", "scale_1", "scale_2", "scale_3", "scale_4", "scale_5"};
    inline constexpr std::array<std::string_view, 4> sky_sample_lanes = {"lane_0", "lane_1", "lane_2", "lane_3"};
    inline constexpr std::string_view world_light_range_fields[] = {"directional_record_count",
        "light_range_14",
        "light_range_1c",
        "light_range_20",
        "light_range_24",
        "light_range_28",
        "light_range_2c",
        "light_range_30",
        "light_range_34"};

    /// @brief FF25 通用 data 记录的变体和实际物化范围。
    struct FeatureDataLayouts {
        enum class Child : std::uint8_t {
            string,
            array,
            object,
            string_wrapper,
            string_wrapper_extended
        };
        struct Branch {
            Child child;
            bool gated;
        };
        iw_fastfile::RecordLayout array, value, entry, entry_list, object, pointer, string, string_wrapper,
            string_wrapper_extended, word, index;
        std::map<std::uint8_t, Branch> branches;
        std::uint8_t nested_array_tag = 0;
    };

    /// @brief 共用 GPU 缓冲区描述符的原生字节来源、条件与流。
    struct FeatureBufferLayout {
        iw_fastfile::RecordLayout wire;
        std::uint32_t mode_mask = 0, extent_mask = 0, external_mask = 0;
        std::uint32_t texture_mode = 0;
        std::uint8_t extent_shift = 0, external_stream = 0;
        std::int32_t byte_source_below = 0;
        std::vector<std::uint32_t> inline_modes;

        /// @brief 原 flags 中应读取的元数据字节数。
        std::size_t inline_extent(std::uint32_t flags) const {
            return (flags >> extent_shift) & extent_mask;
        }
    };

    /// @brief 样条选择字的存储偏移、右移量和低位掩码。
    struct SplineBits {
        std::uint32_t offset = 0, shift = 0, mask = 0;
        bool operator==(const SplineBits &) const = default;
    };

    /// @brief 原样条变形源所消费的盘面坐标。场景保留此值以便材质输入复算。
    struct SplineRecipe {
        std::uint32_t placement_size = 0, bounds_size = 0, segment_size = 0;
        std::uint32_t bounds_center = 0, bounds_extent = 0, segment_translation = 0;
        SplineBits fixed_angles, segment_count, orientation, axial_scale, axial_offset;
        SplineBits distance_start, distance_length, reference_first, reference_last, rotation_slot;
        std::array<SplineBits, 12> center;
        std::array<SplineBits, 9> derivative;
        std::array<SplineBits, 4> twist;
        std::array<SplineBits, 3> rotation;
        std::array<std::uint32_t, 3> rotation_divisors;
        std::array<std::uint32_t, 3> reference_shifts;
        std::uint32_t reference_mask = 0, reference_slot_mask = 0, reference_divisor = 0;
        bool operator==(const SplineRecipe &) const = default;
    };

    /// @brief 地图请求的名称扩展掩码与实体、AI 子集原生请求标志。
    struct MapSourceFlags {
        std::uint64_t plain_mask = 0, techsets_mask = 0, entities = 0, ai = 0;
    };

    /// @brief 根与子体的稳定存储。引用在同一次来源布局快照中有效。
    struct FeatureLayouts {
        /// @brief 来源目录限定候选，cod25 还需核对地图有效元数据的构建号。
        MapSourceFlags default_sources, cod25_sources;
        std::uint32_t cod25_source_changelist = 0;
        std::map<std::string, FeatureRecord, std::less<>> records;
        std::map<std::uint32_t, FeatureRoot> roots;
        std::map<std::size_t, WeaponProjection> weapons;
        /// @brief World 经过原生来源选择后，以唯一体宽度借用相同布局。
        std::map<std::size_t, const FeatureRecord *> world_bodies;
        /// @brief World 表体按原生来源证据匹配的读取顺序，默认项来自 WorldShell。
        std::vector<FeatureRoot::Alternative> world_body_alternatives;
        FeatureDataLayouts data;
        FeatureBufferLayout buffer;
        SplineRecipe spline;
        /// @brief 从本次来源的已物化根宽度取得对应声明，未登记的宽度返回空。
        const FeatureRecord *root_for_extent(
            std::uint32_t kind, std::size_t size, bool selected_body_variant = false) const;
        /// @brief 按来源构建和物化宽度选择根，显式构建匹配时不回退到等宽旧记录。
        const FeatureRecord *root_for_source(std::uint32_t kind, std::size_t size, std::uint32_t changelist) const;
        /// @brief 借用支持水体场景的原网格声明。
        const FeatureField *water_scene_grid(std::size_t root_size) const;
    };

    /// @brief 构建已声明的 FF25 配置根与子体，保留文本计算来源修订。
    bool read_feature_layouts(const std::filesystem::path &config,
        const std::filesystem::path &executable_directory,
        std::string &text,
        FeatureLayouts &output,
        diagnostics::Failure &failure);
}
