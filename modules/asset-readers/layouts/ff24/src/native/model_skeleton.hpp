#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "serialization/content.hpp"
#include <qcodex/asset/model.hpp>
#include <variant>
namespace qcodex::asset_readers::ff24::native {
    /// @brief selector0：两个依赖局部点的混合及参考框架中的加数/正分量保留控制。
    struct ProceduralPositionMix {
        float weight = 0;
        asset::Vec3 reference_addend{}, point_a{}, point_b{}, preserve{};
    };
    /// @brief selector1：同向归一化混合后右乘原旋转，按正控制分量保留参考框架值。
    struct ProceduralRotationMix {
        asset::Vec4 post_rotation{};
        asset::Vec3 preserve{};
        float weight = 0;
    };
    /// @brief selector2：依赖局部点、两条轴、分量控制及按原mode选择的辅助方向。
    struct ProceduralAim {
        asset::Vec3 point{}, alignment_axis{}, reference_axis{}, preserve{}, auxiliary_direction{};
        std::uint32_t direction_mode = 0;
    };
    /// @brief selector3/4共用的距离输入；仅smoothing原byte恰为1才应用三次平滑。
    struct ProceduralDistance {
        asset::Vec3 point_a{}, point_b{};
        float scale = 0, bias = 0;
        std::uint8_t smoothing = 0;
    };
    /// @brief selector3：按依赖点距离混合两个位置偏移，坐标转换由原生准备/写回合同决定。
    struct ProceduralDistancePosition {
        asset::Vec3 offset_a{}, offset_b{};
        ProceduralDistance distance;
    };
    /// @brief selector4：按依赖点距离混合两个源旋转，保留原四分量不提前归一化。
    struct ProceduralDistanceRotation {
        asset::Vec4 rotation_a{}, rotation_b{};
        ProceduralDistance distance;
    };
    /// @brief 尚未解释的原selector参数；原232B行始终随记录保留。
    struct OpaqueProceduralParameters {
        std::uint8_t selector = 0;
    };
    using ProceduralOperation = std::variant<ProceduralPositionMix,
        ProceduralRotationMix,
        ProceduralAim,
        ProceduralDistancePosition,
        ProceduralDistanceRotation,
        OpaqueProceduralParameters>;
    /** @brief selector5某个输入通道的原8B响应点数组，保留NULL与空数组的来源区别。
     * @note row/channel属于原232B记录和六输入顺序；读取这些点不表示状态驱动已执行。
     */
    struct ProceduralResponsePoints {
        std::uint32_t row = 0, channel = 0;
        std::uint64_t declared_count = 0;
        bool present = false;
        Bytes values;
    };
    /** @brief 一条实际232B程序骨骼记录，目标和输入均为完整原u32身份，不按标签绑定。
     * @note 原ordinal与重复目标保持；source_flag5只表示原byte，不代替实际运行门。
     */
    struct ProceduralBoneRule {
        std::uint32_t ordinal = 0, target_identifier = 0;
        std::array<std::uint32_t, 6> input_identifiers{};
        std::uint8_t source_flag5 = 0, source_selector = 0;
        ProceduralOperation operation;
        Bytes raw_row;
        std::vector<ProceduralResponsePoints> response_points;
    };
    /// @brief kind102的本地原序规则和辅助数组；读取不承诺实际姿态求值或108B行语义。
    struct ProceduralBones {
        std::uint64_t key = 0;
        Bytes header, secondary_rows, auxiliary_keys;
        std::vector<std::uint32_t> identifiers;
        std::vector<ProceduralBoneRule> rules;
    };
    struct AuxiliaryBoneSnapshot;
    /** @brief 读取已解析的真实kind102原记录，核对目标范围及已证条件参数。
     * @param[out] operation_output 仅成功时替换；外部占位须由调用方先按完整原键解析。
     * @note 未知selector保留原行，不执行推测的回退、状态、角度或空间转换。
     */
    bool read_procedural_bones(const serialization::Memory &,
        std::size_t,
        ProceduralBones &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        AuxiliaryBoneSnapshot *original_source = nullptr);
    /// @brief 一条103原body的六轴曲线依赖；key对应实际解析的106来源，不使用portable地址充当身份。
    struct DynamicCurveReference {
        std::uint32_t row = 0, axis = 0;
        std::string key;
    };
    /** @brief cloth 内层16B声明及其完整4B原值数组；不把原值推定为骨或顶点索引。 */
    struct ClothBindingSnapshot {
        Bytes header, values;
    };
    /** @brief cloth 外层16B声明及原序内层绑定；header保留NULL与零计数的原始区别。 */
    struct ClothBindingSetSnapshot {
        Bytes header;
        std::vector<ClothBindingSnapshot> bindings;
    };
    /// @brief TAG0原类型、实例和引用的完整核验计数，不表示求解器或骨绑定已准备。
    struct ClothTagSourceSummary {
        std::uint64_t types = 0, items = 0, patches = 0, instances = 0, primitive_views = 0;
        std::uint64_t cloths = 0, states = 0, state_operations = 0;
    };
    /** @brief cloth外层所有嵌套绑定和原字符串；只有完整读取成功时发布。
     * @note root_text为根+48，record24_texts为每个原24B行+8；不以名称选择运行状态。
     */
    struct ClothSourceSnapshot {
        std::vector<ClothBindingSetSnapshot> binding_sets;
        std::optional<std::string> root_text;
        std::vector<std::optional<std::string>> record24_texts;
        /// @brief 缺字段表示旧载荷尚未核验TAG0源图，不默认成真实零实例或空操作。
        std::optional<ClothTagSourceSummary> tag_source;
    };
    /** @brief 原生辅助骨骼资产的固定头和有序数组；数组顺序与该类型读取器一致。
     * @note 只保存已读原字段，不把布局遍历等同于物理或程序骨骼求值。
     */
    struct AuxiliaryBoneSnapshot {
        std::uint32_t kind = 0;
        std::string key;
        Bytes header;
        std::vector<Bytes> arrays;
        std::optional<std::vector<ProceduralResponsePoints>> response_points;
        std::optional<std::vector<DynamicCurveReference>> curve_references;
        /// @brief 缺字段表示旧快照未读取这些来源，不等于已证空绑定或NULL字符串。
        std::optional<ClothSourceSnapshot> cloth_source;
    };
    /// @brief 按冻结布局读取动态骨骼的根和快照数组；已绑定曲线由调用方解析。
    bool read_dynamic_bone_source(
        const serialization::Memory &, std::size_t header, AuxiliaryBoneSnapshot &output, diagnostics::Failure &);
    /** @brief 读取真实kind110固定头、blob、全部原数组、嵌套绑定与字符串，不创建运行时布料对象。
     * @param[out] output 仅成功时替换；cloth_source有值才证明嵌套来源完整。
     * @note 同时核验TAG0反射源图；仅读取文件数据，不创建运行时对象或选择状态。
     */
    bool read_cloth_source(const serialization::Memory &,
        std::size_t header,
        AuxiliaryBoneSnapshot &output,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief ff24.reference-skeleton/1 的原始字节记录；各字段均为 CBOR byte string。
    /// @brief 参考绑定私有快照的盘面坐标，缺省值用于旧有持久记录。
    struct ReferenceSkeletonCoordinates {
        std::size_t header_size = 128, ordinary = 0, roots = 1, extra = 6, parent_slot = 72;
        std::size_t matrix_stride = 32;
        std::array<std::size_t, 4> rotation{0, 4, 8, 12};
        std::array<std::size_t, 3> translation{16, 20, 24};
        std::size_t factor = 28;
        bool operator==(const ReferenceSkeletonCoordinates &) const = default;
    };
    struct ReferenceSkeletonSnapshot {
        Bytes header, identifiers, parents, reference, rotations, translations;
        std::vector<AuxiliaryBoneSnapshot> auxiliary;
        Bytes translation_scale_bits, attachment_bones, attachment_translations, attachment_rotations,
            attachment_identifiers;
        /// @brief 实际读取的232B模型头及可选b0/e0原描述头。
        std::optional<Bytes> model_header, blend_shape_header, scalar_channel_header;
        std::optional<ReferenceSkeletonCoordinates> source_layout;
    };
    /// @brief 解码完整私有 CBOR 项；成功后才发布拥有的原始字节，不解释绑定或游戏语义。
    bool decode_reference_skeleton(ByteSpan, ReferenceSkeletonSnapshot &, diagnostics::Failure &);
    /** @brief 读取原生骨骼标识、父距离及参考绑定姿态，生成参考层级的局部变换。
     * @note 原生局部旋转和平移另存于私有载荷；不要求其直接组合等于参考姿态，
     * 也不据此承诺原生动画或辅助变形。成功结果仍由参考蒙皮绑定步骤核验。
     */
    bool model_skeleton(const serialization::Memory &,
        std::size_t,
        std::optional<asset::SkeletonData> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
}
