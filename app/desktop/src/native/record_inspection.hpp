#pragma once

#include <qcodex/asset/data.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/jobs/executor.hpp>
#include <unordered_map>

namespace qcodex::desktop {
    /** @brief 单个只读文档的原生字段与字节检查状态。 */
    class RecordInspection final {
    public:
        using OpenAsset = std::function<void(const asset::AssetRef &)>;
        /// @brief 借用标签的任务域，按需读取提供方发布的字节页和结构数组。
        explicit RecordInspection(jobs::TaskScope &);
        /// @brief 绘制原始资产双栏，保持同一来源的选择和独立滚动。
        void draw(std::shared_ptr<const asset::SourceRecord>, std::string_view language, const OpenAsset &);
        /// @brief 取消未完成的读取并丢弃待发布结果。
        void close();

    private:
        struct Range {
            std::size_t region, offset, size;
        };
        struct Field {
            std::string path;
            const asset::DataValue *value;
            std::string_view label_id;
            std::optional<Range> bytes;
        };
        struct Region {
            std::string label;
            std::optional<asset::DataPosition> position;
            std::span<const std::uint8_t> bytes;
            std::shared_ptr<const asset::DataEncoding> encoding;
            std::vector<std::size_t> fields;
            std::vector<std::uint8_t> page_bytes;
            diagnostics::Failure failure;
            std::size_t page = 0;
            int first_line = 0;

            std::size_t size() const;
            std::size_t page_size() const;
        };
        struct ByteRead {
            std::size_t region = 0, page = 0;
            jobs::Task<std::vector<std::uint8_t>> task;
        };

        void project_record();
        void project(const asset::DataValue &,
            std::string path,
            std::string_view label,
            std::optional<Range> parent,
            bool root_member = false);
        std::optional<Range> locate(const std::shared_ptr<const asset::DataEncoding> &,
            std::string_view path,
            std::optional<Range> parent,
            bool root_member);
        void poll();
        void start_byte_page(std::size_t region);
        void start_array(const asset::DataValue &);
        void draw_fields(std::string_view language, const OpenAsset &);
        void draw_bytes(std::string_view language);
        void draw_byte_line(std::size_t region, std::size_t offset, const std::vector<std::string> &hex_digits);
        void select_field(std::size_t index);
        void select_byte(std::size_t region, std::size_t offset);
        void choose_page(Region &, std::size_t page);

        jobs::TaskScope &jobs;
        void draw_table(const asset::DataTable &, std::string_view language);
        char filter[256]{};
        std::vector<std::size_t> matches;
        int column_page = 1;
        bool structure = false;
        std::shared_ptr<const asset::SourceRecord> record;
        asset::DataValue record_descriptions;
        std::vector<Field> fields;
        std::vector<Region> regions;
        std::unordered_map<const asset::DataEncoding *, Range> ranges;
        std::unordered_map<const asset::DataValue *, std::shared_ptr<const asset::DataValue>> arrays;
        std::unordered_map<const asset::DataValue *, diagnostics::Failure> array_failures;
        const asset::DataValue *reading_array = nullptr;
        jobs::Task<std::shared_ptr<const asset::DataValue>> array_task;
        ByteRead byte_read;
        std::optional<std::size_t> selected_field, reveal_field;
        std::optional<Range> selected_byte, reveal_byte;
        float column_fraction = 0.54F, row_fraction = 0.52F;
    };
}
