#pragma once

#include <qcodex/asset/asset_ref.hpp>
#include <qcodex/asset/diagnostic.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <functional>
#include <span>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <variant>
#include <vector>

namespace qcodex::asset {
    struct DataField;
    struct DataLocalTarget;
    struct DataTable;

    /// @brief 有原始数值的枚举、掩码或哈希，名称由实际提供方确认。
    struct DataSymbol {
        std::uint64_t number = 0;
        std::string name;
    };

    /// @brief 已知边界的原始范围，长度单位为字节。
    struct DataRawRange {
        std::size_t length = 0;
        /// @brief 提供方已识别为布局填充。
        bool padding = false;
    };

    /// @brief 由所在表解析的源内编号及目标名称。
    struct DataLocalLink {
        std::size_t index = 0;
        std::string name;
        /// @brief 待显示的原始位模式。存在时 name 已经是目标的导航名称。
        std::optional<std::uint64_t> native_value = {};
    };

    /// @brief 原生值及读取边界的状态。未知用途可以同时有已解码的标量值。
    enum class DataFieldState {
        decoded,
        unknown_use,
        unknown_bytes,
        padding,
        reserved,
        initialization,
        empty_reference,
        unbound_reference,
        read_failed,
        boundary_stop
    };

    /// @brief 投影项在原生结构中的角色。自动角色按原始编码和状态判断。
    enum class DataFieldRole {
        automatic,
        member,
        byte_range,
        view
    };

    /// @brief 提供方定位的源坐标。stream 逻辑流的编号，offset 为该流坐标。
    struct DataPosition {
        std::optional<std::uint32_t> stream;
        std::uint64_t offset;
        /// @brief 为真时 offset 指解压后的 BODY 坐标，同时保留所属流号。
        bool body_coordinate = false;
        /// @brief 该坐标属于本记录引用的另一个包，不能映射到本记录正文。
        bool external_body = false;
    };

    /// @brief 只读原生正文，范围和偏移以解压后有效字节计。消费者在发布页面前复核来源 lease。
    struct DataBodyView {
        std::size_t size = 0;
        /// @brief 已定位根头在正文中的偏移；缺失时从实际字段位置或正文开头显示。
        std::optional<std::size_t> root;
        std::function<bool(std::size_t, std::span<std::uint8_t>, diagnostics::Failure &, std::stop_token)> read_page;
        /// @brief 将同一正文的逻辑流位置与宽度映射为已核验的连续原字节范围。
        std::function<std::optional<std::size_t>(const DataPosition &, std::size_t)> locate_logical;
    };

    /// @brief 提供方已执行的有界读取规则，计数与条件相对拥有槽位的结构。
    struct DataReadRule {
        std::optional<std::size_t> count_offset;
        std::size_t count_width = 0;
        std::size_t count = 0;
        std::size_t stride = 0;
        std::optional<std::uint32_t> stream;
        std::size_t alignment = 0;
        std::string condition;
        std::string branch;
        std::string offset_base;
        std::optional<DataPosition> target;
        /// @brief 已定位引用目标的字节范围，独立于当前分支的数组大小公式。
        std::optional<std::size_t> target_size;
    };

    /// @brief 原生编码和未修补的序列化字节。偏移存在时相对所属结构或编码注明的源块。
    struct DataEncoding {
        std::optional<std::size_t> offset;
        std::string format;
        std::vector<std::uint8_t> bytes;
        std::optional<DataPosition> position = {};
        /// @brief 大载荷持有已核验范围的只读来源，按详情所请求的小页读取。
        std::size_t deferred_size = 0;
        std::function<bool(std::size_t, std::span<std::uint8_t>, diagnostics::Failure &)> read_page = {};

        /// @brief 原始编码的总字节数。
        std::size_t size() const {
            return read_page ? deferred_size : bytes.size();
        }
    };

    /// @brief 提供方解析出的只读字段值，原生数组保留实际元素。
    struct DataValue {
        using Object = std::vector<DataField>;
        using Array = std::vector<DataValue>;
        std::variant<std::monostate,
            bool,
            std::int64_t,
            std::uint64_t,
            double,
            std::string,
            DataSymbol,
            DataRawRange,
            DataLocalLink,
            std::shared_ptr<const AssetRef>,
            Object,
            Array,
            std::shared_ptr<const DataTable>>
            value;
        std::shared_ptr<const DataEncoding> encoding = {};
        /// @brief 点击当前值时进入的 Object 子字段，数组一般指向 Elements。
        std::optional<std::size_t> navigation_field = {};
        /// @brief 可展开结构行上的原始引用值或完整源范围长度。
        std::variant<std::monostate, DataSymbol, DataRawRange> summary = {};
        /// @brief 本结构及其子视图使用的源内链接目标。表格仍可使用自己的行级链接表。
        std::shared_ptr<const std::vector<DataLocalTarget>> local_targets = {};
        /// @brief 已核验长度和定位的原生数组，进入该字段时才读取元素。
        struct DeferredArray {
            std::size_t count;
            /// @brief 使用本次展开请求的取消令牌，成功后发布已解析值。
            std::function<bool(DataValue &, diagnostics::Failure &, std::stop_token)> read;
        };
        std::shared_ptr<const DeferredArray> deferred_array = {};
        DataFieldState state = DataFieldState::decoded;
        std::optional<DataDiagnostic> diagnostic = {};
        std::shared_ptr<const DataReadRule> read_rule = {};
    };

    /// @brief 同一结构中的字段，按原生语义顺序呈现。
    struct DataField {
        std::string name;
        DataValue data;
        /// @brief 可选的显示名称翻译 ID，原始字段名仍由提供方保留。
        std::string label_id = {};
        DataFieldRole role = DataFieldRole::automatic;

        /// @brief 真实成员以已核验的宽度与偏移进入成员表。
        DataFieldRole native_role() const {
            if (role != DataFieldRole::automatic) {
                return role;
            }
            if (data.state == DataFieldState::padding || data.state == DataFieldState::boundary_stop ||
                (data.state == DataFieldState::unknown_bytes && std::holds_alternative<DataRawRange>(data.value))) {
                return DataFieldRole::byte_range;
            }
            return data.encoding && data.encoding->offset && data.encoding->size() ? DataFieldRole::member
                                                                                   : DataFieldRole::view;
        }
    };

    /// @brief 同构记录的一列。非空行索引表示字典列，否则直接按行取值。
    struct DataColumn {
        std::string name;
        std::vector<DataValue> values;
        std::vector<std::uint16_t> indices;
        /// @brief 可选的显示名称翻译 ID，原始列名仍由提供方保留。
        std::string label_id = {};
    };

    /// @brief 源内链接目标，有原表行时定位到该行，其余目标持有独立视图。
    struct DataLocalTarget {
        std::optional<std::size_t> row;
        DataValue view;
    };

    /// @brief 字符串表的原生字典元数据。列顺序与 DataTable 一致，保留未用于显示的索引。
    struct StringTableStorage {
        struct Column {
            std::uint8_t tag = 0;
            std::string encoding;
            std::optional<std::vector<std::uint16_t>> indices[3];
        };
        std::vector<Column> columns;
        std::vector<std::uint64_t> auxiliary;
    };

    /// @brief 提供方声明的只读表格。缺失单元与实际空值分开表达。
    struct DataTable {
        std::size_t rows = 0;
        std::vector<DataColumn> columns;
        /// @brief 按 DataLocalLink::index 定位本表及其子视图的源内目标。
        std::vector<DataLocalTarget> local_targets;

        /// @brief 仅原生字符串表携带字典存储信息。
        std::shared_ptr<const StringTableStorage> storage;

        const DataValue *cell(std::size_t row, std::size_t column) const {
            const auto &data = columns.at(column);
            if (row >= rows || (!data.indices.empty() && row >= data.indices.size())) {
                return nullptr;
            }
            const auto index = data.indices.empty() ? row : data.indices[row];
            return index < data.values.size() ? &data.values[index] : nullptr;
        }
    };
}
