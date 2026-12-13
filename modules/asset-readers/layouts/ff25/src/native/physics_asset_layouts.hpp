#pragma once

#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace qcodex::asset_readers::ff25::native::physics_layout {
    /// @brief 物理载荷中原生成员的相对位置和声明内类型编号。
    struct Member {
        std::string name;
        std::uint16_t offset = 0, type = 0;
    };

    /// @brief 原生类布局间隙的已核分类，原字节仍随范围保留。
    enum class RangeKind : std::uint8_t {
        padding,
        initialization,
        empty_storage
    };

    /// @brief 区间只应用于明确声明该范围的类型。
    struct Range {
        std::uint16_t offset = 0, bytes = 0;
        RangeKind kind = RangeKind::padding;
    };

    /// @brief 已核验的原生类型存储规格。索引只用于同份声明的父类和关联类型。
    struct Type {
        std::string name;
        std::uint16_t extent = 0;
        std::uint64_t format = 0;
        std::uint16_t parent = 0, related = 0;
        std::vector<Member> members;
        std::vector<Range> ranges;
    };

    /// @brief 已实现的相对数组元素解码能力。
    enum class RelativeElement : std::uint8_t {
        integer,
        word,
        real,
        boolean,
        character,
        string,
        shape_tag,
        sfx,
        vfx,
        property
    };

    /// @brief 某个约束变体中的原生 atom，坐标相对约束根。
    struct ConstraintAtom {
        std::string name;
        std::uint16_t native_type = 0, tag = 0;
        std::size_t offset = 0, size = 0, tag_offset = 0;
    };

    /// @brief 某个变体已核验的 atom 组范围和源呈现顺序。
    struct ConstraintSequence {
        std::uint16_t native_type = 0;
        std::size_t offset = 0, size = 0;
        std::vector<ConstraintAtom> atoms;
    };

    /// @brief FF25 TAG0 相对物理资产的原生类型表。
    struct Layouts {
        std::vector<Type> types;
        std::map<std::string, iw_fastfile::RecordLayout, std::less<>> projections;
        std::map<std::string, RelativeElement, std::less<>> root_arrays;
        std::map<std::string, std::size_t, std::less<>> hull_strides;
        std::map<std::uint8_t, std::string> shape_types, constraint_types;
        std::vector<std::uint8_t> convex_projection;
        std::array<std::int32_t, 2> round_vertex_offsets{};
        std::uint8_t convex = 0, sphere = 0, capsule = 0, cylinder = 0, box = 0;
        std::map<std::uint8_t, ConstraintSequence> constraint_sequences;
        std::uint8_t limited_hinge = 0, ragdoll = 0;
        std::map<std::uint8_t, std::string> motor_variants;
        std::map<std::uint16_t, std::string> property_types;
        std::uint16_t compressed_mass = 0;
        std::size_t root_offset = 0, minimum_target = 0;
        std::string sdk_version;

        /// @brief 原始页和几何读取使用同一原生字段投影。
        const iw_fastfile::RecordLayout &record(std::string_view name) const {
            return projections.find(name)->second;
        }
    };

    /// @brief 装入 TAG0 类型图与字节范围，保留同份原文本计算来源修订。
    bool read_layouts(const std::filesystem::path &config,
        const std::filesystem::path &executable_directory,
        std::string &text,
        Layouts &output,
        diagnostics::Failure &failure);
}
