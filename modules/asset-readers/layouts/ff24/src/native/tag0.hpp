#pragma once
#include "bytes.hpp"
#include <qcodex/diagnostics/failure.hpp>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace qcodex::asset_readers::ff24::native::tag0 {
    /// @brief TAG0类型参数原值；不把参数名或整数映射到宿主ABI。
    struct TypeParameter {
        std::string name;
        std::uint64_t value = 0;
    };
    /// @brief TBDY声明的成员及源内偏移，不含任何重定位后的指针。
    struct TypeMember {
        std::string name;
        std::uint64_t attributes = 0;
        std::optional<std::uint64_t> attribute80;
        std::uint32_t offset = 0, type = 0;
    };
    /// @brief 源自身命名和声明的类型；缺属性沿原父链读取，不使用固定类型编号。
    struct SourceType {
        std::string name;
        /// @brief 名称相对 TST1 内容起点的字节偏移，适用于非零 TYPE。
        std::size_t name_offset = 0;
        std::vector<TypeParameter> parameters;
        std::uint32_t parent = 0, selection = 0;
        bool declared = false;
        std::optional<std::uint64_t> flags, related, wire04, extent, alignment, wire10, wire80;
        std::optional<std::uint32_t> source_hash;
        std::vector<TypeMember> members;
        std::vector<std::pair<std::uint32_t, std::uint64_t>> interfaces;
    };
    /// @brief ITEM原计数和DATA范围；count不来自序列化hkArray的保留size字段。
    struct SourceItem {
        /// @brief 每条序列化 ITEM 记录的字节数。
        static constexpr std::size_t wire_size = 12;
        std::uint32_t type = 0, flags = 0, offset = 0, count = 0;
    };
    /// @brief PTCH原类型及源位置，target保持源ITEM身份而非宿主地址。
    struct SourcePatch {
        std::uint32_t type = 0, offset = 0, target = 0;
    };
    /** @brief 完整TAG0反射源图，所有字节视图借用调用者blob，类型及数组声明自有。
     * @warning 借用blob在文档和字段视图使用期间必须保持有效；不创建Havok对象或选择运行状态。
     */
    struct SourceDocument {
        /// @brief 对应 TAG0 块的原始内容，起点位于各自块头之后。
        ByteSpan data, item_records, type_strings;
        std::vector<SourceType> types;
        std::vector<SourceItem> items;
        std::vector<SourcePatch> patches;
        std::size_t instances = 0, primitive_views = 0;
    };
    /// @brief 已证TAG0解释范围；类型库的反射引用不读取DATA对象。
    enum class Profile {
        cloth,
        physics_library,
        physics_reflection,
        physics_shape
    };

    /** @brief 读取FF24源自身声明的TAG0结构及其原始值范围。
     * @param[out] output 成功时发布已验证源图，字节视图借用blob。
     */
    bool read_source(
        ByteSpan blob, Profile profile, SourceDocument &output, diagnostics::Failure &failure, std::stop_token stop);
    /** @brief 读取引用独立类型库的 physicsasset TAG0，核对原 TCRF 和源 ITEM/PTCH。
     * @note 类型表来自本安装实际读取的 kind 0 反射库；输出的 DATA 视图借用 physicsasset 载荷。
     */
    bool read_referenced_physics(ByteSpan blob,
        const SourceDocument &reflection,
        SourceDocument &output,
        diagnostics::Failure &failure,
        std::stop_token stop);
    /// @brief 查询源类型在父链上声明的原字节宽度。
    std::optional<std::uint64_t> type_extent(const SourceDocument &, std::uint32_t type);
    /// @brief 查询源类型在父链上声明的原格式字。
    std::optional<std::uint64_t> type_format(const SourceDocument &, std::uint32_t type);
    /// @brief 查询源类型在父链上声明的关联元素TYPE。
    std::optional<std::uint64_t> type_related(const SourceDocument &, std::uint32_t type);
    /** @brief 读取指定源实例的原命名成员，按原父链查找并核验源内范围。
     * @param[out] member_type 返回该成员的源声明类型，不用固定布局或字段名猜偏移。
     */
    bool member(const SourceDocument &,
        std::uint32_t item,
        std::uint32_t index,
        std::string_view name,
        ByteSpan &bytes,
        std::uint32_t &member_type,
        diagnostics::Failure &);
    /** @brief 读取已验证DATA槽中的源引用；空引用返回0，不进行宿主重定位。
     * @param[in] offset 相对document.data的原位置，必须由源声明得到。
     */
    bool referenced_item(const SourceDocument &, std::uint32_t offset, std::uint32_t &target, diagnostics::Failure &);
}
