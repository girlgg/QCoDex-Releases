#pragma once
#include "tag0.hpp"
#include "physics_library_layout.hpp"
#include <array>

namespace qcodex::asset_readers::ff24::native::serialization {
    struct Memory;
}

namespace qcodex::asset_readers::ff24::native::physics_library {
    /// @brief FF24原生选择字节命中的库分支。
    enum class Branch {
        body_quality,
        material,
        motion_properties,
        reflection_type
    };

    struct Field;

    /// @brief 源记录中已确认的布局填充、装载初始化槽、空类型占位或未解释范围。
    enum class RangeKind {
        padding,
        initialization,
        empty_storage,
        unparsed
    };

    /// @brief 相对所属值的字节范围；bytes借用源DATA，保留全部原始值。
    struct ValueRange {
        std::size_t offset = 0;
        ByteSpan bytes;
        RangeKind kind = RangeKind::unparsed;
    };

    /** @brief 一个源TYPE的值，包含结构成员、定长数组或源ITEM引用。
     * @note bytes借用TAG0 DATA；raw_scalar保存原位模式，reference包含0空引用。
     */
    struct Value {
        std::uint32_t type = 0;
        ByteSpan bytes;
        std::optional<std::uint64_t> raw_scalar;
        std::optional<std::uint32_t> reference;
        std::vector<Field> members;
        std::vector<Value> elements;
        std::vector<ValueRange> ranges;
    };

    /// @brief TBDY成员及其源值，声明由declaring_type和member索引定位。
    struct Field {
        std::uint32_t declaring_type = 0;
        std::size_t member = 0;
        Value value;
    };

    /** @brief 按源数组顺序配对的物理记录、原名称和CRC32。
     * @note value.bytes保留包括未声明区在内的完整字节。名称存在时借用源字符串，不含终止NUL。
     */
    struct Entry {
        Value value;
        std::optional<std::string_view> name;
        std::uint32_t name_crc32 = 0;
    };

    /// @brief 本载荷内被表面速度引用指向的ITEM，按源计数保存具体类型对象。
    struct ReferencedObject {
        std::uint32_t item = 0;
        std::vector<Value> values;
    };

    /// @brief Reflection Type数组中的原ITEM身份及其TAG0源TYPE索引。
    struct TypeReference {
        std::uint32_t item = 0, type = 0;
    };

    /** @brief FF24原生kind 0根与已核验的源TAG0图。
     * @warning 字节及名称视图借用调用者完整TAG0载荷，须在使用期间保留其存储。
     */
    struct Library {
        std::uint64_t key = 0;
        /// @brief 原根的四个选择字节，按资产检查报告的字段次序保存。
        std::array<std::uint8_t, 4> selectors{};
        std::uint32_t payload_bytes = 0;
        /// @brief 原根+10的本地载荷槽原值；不作为指针解引用。
        std::uint64_t payload_token = 0;
        Branch branch = Branch::body_quality;
        ByteSpan payload;
        tag0::SourceDocument source;
        std::uint32_t root_item = 0;
        Value root_value;
        /// @brief 已核验的记录或类型数组及并行名称、CRC32 数组的源 ITEM；0 表示空引用或无此数组。
        std::uint32_t entries_item = 0, names_item = 0, crc32s_item = 0;
        std::vector<Entry> entries;
        std::vector<TypeReference> type_references;
        std::vector<ReferencedObject> objects;
        /// @brief 本次实际解析值中四种范围的字节总量，包含引用对象。
        std::size_t padding_bytes = 0, initialization_bytes = 0, empty_storage_bytes = 0, unparsed_bytes = 0;
    };

    /** @brief 解析已由 FF24 来源读取器定位的根和独立 TAG0 载荷。
     * @param[in] layout 此次读取的根字段、TAG0 分支次序与类型映射。
     * @param[in] header 原始序列化根；key、选择字节、byte count与本地载荷槽均按原值保存。
     * @param[in] payload 已按真实来源边界截出的完整TAG0；读取器不据根槽寻址。
     * @param[out] output 仅全部字段和引用关系检查成功后替换；内部字节视图借用payload。
     * @param[out] failure 失败、取消或未核验编码的诊断。
     */
    bool read_source(const Layout &layout,
        ByteSpan header,
        ByteSpan payload,
        Library &output,
        diagnostics::Failure &failure,
        std::stop_token stop);

    /** @brief 从同一已物化的 FF24 来源读取原始根和有界 TAG0。
     * @param[in] memory 已完成结构遍历并持有源数据的有效正文。
     * @param[in] header 已核验的 kind 0 物化根逻辑坐标。
     * @param[out] output 成功时发布源图，其字节视图借用 memory。
     */
    bool read_record(const serialization::Memory &memory,
        std::size_t header,
        Library &output,
        diagnostics::Failure &failure,
        std::stop_token stop);

    /** @brief 按已经核验的源 TYPE 读取一个 ITEM 的全部值，保留引用索引和未声明范围。
     * @param[in,out] library 借用源图及其字节，累加本次实际读取的范围统计。
     * @param[out] output 成功时发布该 ITEM 的原序元素，字节视图借用 library.source。
     */
    bool read_item(Library &library,
        std::uint32_t item,
        ReferencedObject &output,
        diagnostics::Failure &failure,
        std::stop_token stop);

    /// @brief 定位本 TYPE 或等宽无新增成员基类的已核验相对描述符声明；0 表示没有匹配。
    std::uint32_t relative_layout(const tag0::SourceDocument &, std::uint32_t type);
}
