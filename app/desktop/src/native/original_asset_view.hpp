#pragma once

#include <qcodex/asset/data.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/jobs/executor.hpp>
#include <unordered_map>
#include <unordered_set>

namespace qcodex::desktop {
    /** @brief 原始资产独立标签的字段展开、字节页和双向选择。 */
    class OriginalAssetView final {
    public:
        using OpenAsset = std::function<void(const asset::AssetRef &)>;
        explicit OriginalAssetView(jobs::TaskScope &tasks);
        /// @brief 绘制同一冻结来源的结构和连续正文；字节页与延迟数组在标签域后台读取。
        void draw(std::shared_ptr<const asset::SourceRecord>, std::string_view language, const OpenAsset &);
        /// @brief 取消本标签正在读取的字节和字段。
        void close();

    private:
        struct Range {
            std::size_t offset, size;
        };
        struct Field {
            std::string name, path;
            std::string_view label_id;
            const asset::DataValue *value = nullptr;
            std::optional<std::size_t> parent, count;
            std::optional<Range> bytes, deferred_bytes;
            std::size_t next = 0;
            bool group = false;
        };

        void build_fields();
        void append_field(const asset::DataValue &,
            std::string,
            std::string_view,
            std::optional<std::size_t>,
            const asset::DataEncoding * = nullptr);
        void append_children(const asset::DataValue &, std::optional<std::size_t>);
        std::optional<Range> locate(const asset::DataEncoding *, const asset::DataEncoding *, bool top_level) const;
        std::optional<Range> locate(const asset::DataPosition &, std::size_t) const;
        void refresh_rows();
        void select_byte(std::size_t);
        void reveal_byte_field(std::size_t);
        void request_array();
        void request_bytes(std::size_t, std::size_t);
        void poll();
        void draw_fields(std::string_view, const OpenAsset &);
        void draw_bytes(std::string_view);

        jobs::TaskScope &tasks;
        std::shared_ptr<const asset::SourceRecord> record;
        asset::DataValue descriptions;
        std::vector<Field> fields;
        std::vector<std::size_t> rows;
        std::unordered_set<std::string> expanded;
        std::unordered_map<const asset::DataValue *, std::shared_ptr<const asset::DataValue>> arrays;
        std::unordered_map<const asset::DataValue *, diagnostics::Failure> array_failures;
        const asset::DataValue *reading_array = nullptr;
        jobs::Task<std::shared_ptr<const asset::DataValue>> array_task;
        jobs::Task<std::vector<std::uint8_t>> bytes_task;
        std::vector<std::uint8_t> bytes;
        diagnostics::Failure bytes_failure;
        std::size_t page_offset = 0, requested_offset = 0, requested_size = 0;
        std::size_t first_byte = 0, previous_columns = 0;
        std::optional<std::size_t> selected_field, reveal_field, reveal_offset, clicked_byte;
        std::optional<Range> highlighted;
        float column_fraction = 0.47F, row_fraction = 0.52F;
    };
}
