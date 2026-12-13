#pragma once

#include <glaze/json/generic_fwd.hpp>
#include <qcodex/asset_readers/iw_fastfile/structured_data.hpp>
#include <filesystem>
#include <initializer_list>
#include <map>

namespace qcodex::asset_readers::iw_fastfile {
    /// @brief 优先加载显式覆盖的声明；无覆盖时读取随 EXE 部署的布局文件。
    bool read_layout_document(const std::filesystem::path &config,
        const std::filesystem::path &executable_directory,
        std::string_view filename,
        std::string &text,
        glz::generic_sorted_u64 &document,
        diagnostics::Failure &failure);

    /// @brief 经过校验的 IW FastFile 局部结构。偏移、宽度和步长以字节为单位。
    struct RecordLayout {
        RecordLayout() = default;
        RecordLayout(const RecordLayout &) = delete;
        RecordLayout &operator=(const RecordLayout &) = delete;

        struct Field {
            std::size_t offset = 0, width = 0;
            std::string encoding;
            bool hexadecimal = false, padding = false, unknown_use = false;
            std::optional<std::size_t> count_offset;
        };
        std::size_t size = 0;
        std::uint32_t child_stream = 0;
        std::map<std::string, Field, std::less<>> fields;
        /// @brief 按实际消费顺序保存子读取器编号，显式重复读取沿用同一编号。
        std::vector<std::size_t> read_order;
        /// @brief 按偏移排序；名称与编码借用本记录字段。
        std::vector<SourceWord> words;
        /// @brief 条件解释替换声明的原始字段后得到的完整投影，键是替代字段名。
        std::map<std::string, std::vector<SourceWord>, std::less<>> projections;

        /// @brief 仅供加载时已核验必需的字段使用。
        std::size_t at(std::string_view field) const {
            return fields.find(field)->second.offset;
        }
        std::size_t count_at(std::string_view array) const {
            return *fields.find(array)->second.count_offset;
        }
    };

    /// @brief 同步校验文件中的结构、字段范围和已注册子读取顺序。
    /// @note 声明树、文件名和错误码借用至本读取器销毁；已生成的结构独立拥有字段名和编码。
    class RecordLayoutReader {
    public:
        using Width = std::pair<std::string_view, std::size_t>;
        /// @brief 上限覆盖已知大型 FastFile 根头及其内嵌范围。
        static constexpr std::size_t max_size = 0x20000;

        RecordLayoutReader(const glz::generic_sorted_u64 &structures, std::string_view origin, std::string_view code)
            : structures(structures), origin(origin), code(code) {}

        bool record(std::string_view name,
            bool stream,
            std::span<const std::string_view> children,
            std::initializer_list<Width> required,
            RecordLayout &output,
            diagnostics::Failure &failure) const {
            return record(name, stream, children, std::span{required.begin(), required.size()}, output, failure);
        }
        /// @brief 子体默认要求 8 字节槽，内嵌范围用 required 显式指定所在成员的宽度。
        bool record(std::string_view name,
            bool stream,
            std::span<const std::string_view> children,
            std::span<const Width> required,
            RecordLayout &output,
            diagnostics::Failure &failure) const;
        bool array_count(std::string_view record_name,
            std::string_view array,
            std::size_t width,
            RecordLayout &layout,
            diagnostics::Failure &failure) const;

    private:
        bool invalid(std::string_view location, std::string_view problem, diagnostics::Failure &) const;

        const glz::generic_sorted_u64 &structures;
        std::string_view origin, code;
    };
}
