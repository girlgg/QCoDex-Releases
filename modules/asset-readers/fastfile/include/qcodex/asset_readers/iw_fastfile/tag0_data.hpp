#pragma once
#include "native_data.hpp"
#include <algorithm>
#include <iterator>
#include <map>
#include <stop_token>

namespace qcodex::asset_readers::iw_fastfile {
    /// @brief 已核验的 TAG0 块边界。名称借用载荷，位置相对 TAG0 起点，长度含块头。
    struct Tag0Block {
        std::string_view tag;
        std::size_t offset, size;
        std::vector<Tag0Block> children;

        std::size_t content_offset() const {
            return offset + 8;
        }
        std::span<const std::uint8_t> content(std::span<const std::uint8_t> bytes) const {
            return bytes.subspan(content_offset(), size - 8);
        }
        const Tag0Block *child(std::string_view name) const {
            const auto found = std::ranges::find(children, name, &Tag0Block::tag);
            if (found == children.end() ||
                std::ranges::find(found + 1, children.end(), name, &Tag0Block::tag) != children.end()) {
                return nullptr;
            }
            return &*found;
        }
    };

    /** @brief 读取 TAG0、TYPE 和 INDX 的块目录。私有块正文由格式提供方解释。 */
    inline bool read_tag0_block(std::span<const std::uint8_t> bytes,
        std::size_t offset,
        std::size_t end,
        Tag0Block &block,
        std::stop_token stop,
        unsigned depth = 0) {
        if (depth > 3 || end > bytes.size() || offset > end || end - offset < 8 || stop.stop_requested()) {
            return false;
        }
        const auto raw = bytes.subspan(offset, 8);
        const auto size = std::byteswap(static_cast<std::uint32_t>(data_word(raw.first(4)))) & 0x3fffffffu;
        const std::string_view tag(reinterpret_cast<const char *>(raw.data() + 4), 4);
        if (size < 8 || size > end - offset || (depth == 0 && (size != end || tag != "TAG0"))) {
            return false;
        }
        block = {tag, offset, size, {}};
        if (tag != "TAG0" && tag != "TYPE" && tag != "INDX") {
            return true;
        }
        for (auto at = block.content_offset(); at < offset + size;) {
            Tag0Block child;
            if (!read_tag0_block(bytes, at, offset + size, child, stop, depth + 1)) {
                return false;
            }
            at += child.size;
            block.children.push_back(std::move(child));
        }
        return true;
    }

    using Tag0Views = std::map<std::size_t, asset::DataValue>;

    /// @brief 结构相对投影的源坐标；专用正文视图的字段偏移相对各块正文。
    struct Tag0Coordinates {
        std::optional<asset::DataPosition> origin;

        std::optional<asset::DataPosition> at(std::size_t offset) const {
            auto position = origin;
            if (position) {
                position->offset += offset;
            }
            return position;
        }
    };

    /// @brief 块头、正文和实际子块按原生顺序归入同一个原始范围。
    inline asset::DataValue tag0_block_view(std::span<const std::uint8_t> bytes,
        const Tag0Block &block,
        Tag0Views &views,
        const Tag0Coordinates *coordinates = nullptr,
        std::size_t parent_offset = 0) {
        using asset::DataValue;
        const auto wire = bytes.subspan(block.offset, 8);
        const auto flags = std::byteswap(static_cast<std::uint32_t>(data_word(wire.first(4))));
        const auto first = coordinates ? 0 : block.offset;
        DataValue::Object fields{
            {"size_and_flags", with_encoding({asset::DataSymbol{flags, {}}}, first, "u32 BE", wire.first(4))},
            {"tag", with_encoding({std::string(block.tag)}, first + 4, "ASCII[4]", wire.last(4))}};
        if (coordinates) {
            fields[0].data = located(std::move(fields[0].data), coordinates->at(block.offset));
            fields[1].data = located(std::move(fields[1].data), coordinates->at(block.offset + 4));
        }
        if (auto view = views.find(block.offset); view != views.end()) {
            if (coordinates) {
                const auto raw = block.content(bytes);
                auto content = located(with_encoding(std::move(view->second), 8, "TAG0 content", raw),
                    coordinates->at(block.content_offset()));
                fields.push_back({"contents", std::move(content)});
            } else if (auto *members = std::get_if<DataValue::Object>(&view->second.value)) {
                fields.insert(
                    fields.end(), std::make_move_iterator(members->begin()), std::make_move_iterator(members->end()));
            } else {
                fields.push_back({"Elements", std::move(view->second), {}, asset::DataFieldRole::view});
            }
        } else if (!block.children.empty()) {
            for (const auto &child : block.children) {
                fields.push_back(
                    {std::string(child.tag), tag0_block_view(bytes, child, views, coordinates, block.offset)});
            }
        } else if (block.size > 8) {
            auto range = source_range("Bytes", first + 8, block.content(bytes));
            if (coordinates) {
                range.data = located(std::move(range.data), coordinates->at(block.content_offset()));
            }
            fields.push_back(std::move(range));
        }
        const auto offset = coordinates ? block.offset - parent_offset : block.offset;
        auto result = with_encoding({std::move(fields)}, offset, "TAG0 bytes", bytes.subspan(block.offset, block.size));
        if (coordinates) {
            result = located(std::move(result), coordinates->at(block.offset));
        }
        result.summary = asset::DataRawRange{block.size};
        return result;
    }

    /** @brief 载荷入口始终保留完整原字节。无法核验目录时按源范围发布。
     * @param[in] targets 可由目录下各视图使用的、已经核验的源内链接目标。
     */
    inline asset::DataValue tag0_data(std::span<const std::uint8_t> bytes,
        const Tag0Block &root,
        Tag0Views views,
        std::vector<asset::DataLocalTarget> targets,
        const Tag0Coordinates *coordinates = nullptr) {
        auto block = tag0_block_view(bytes, root, views, coordinates);
        if (!targets.empty()) {
            block.local_targets = std::make_shared<const std::vector<asset::DataLocalTarget>>(std::move(targets));
        }
        auto encoding = block.encoding;
        return {asset::DataValue::Object{{std::string(root.tag), std::move(block)}},
            std::move(encoding),
            {},
            asset::DataRawRange{root.size}};
    }

    /// @brief 索引到已核验的目标视图。显示值和字节始终取自源槽。
    inline void bind_source_slot(asset::DataField &field,
        std::vector<asset::DataLocalTarget> &targets,
        std::string label,
        asset::DataValue target) {
        const auto encoded = data_word(field.data.encoding->bytes);
        field.data.value = asset::DataLocalLink{targets.size(), std::move(label), encoded};
        targets.push_back({std::nullopt, std::move(target)});
    }

    /// @brief 将一组等宽源记录放入现有的虚拟表格。函数按记录原顺序投影其字段。
    template<class Record>
    asset::DataValue source_records(
        std::span<const std::uint8_t> bytes, std::size_t offset, std::size_t stride, Record &&record) {
        auto table = std::make_shared<asset::DataTable>();
        table->columns = {{"TAG0 offset", {}, {}}, {"Bytes", {}, {}}, {"Fields", {}, {}}};
        for (std::size_t at = 0; at < bytes.size(); at += stride) {
            const auto raw = bytes.subspan(at, stride);
            table->columns[0].values.push_back({asset::DataSymbol{offset + at, {}}});
            table->columns[1].values.push_back({std::uint64_t(stride)});
            table->columns[2].values.push_back(with_encoding(record(raw, offset + at), offset + at, "bytes", raw));
            ++table->rows;
        }
        return with_encoding({std::shared_ptr<const asset::DataTable>(std::move(table))}, offset, "array bytes", bytes);
    }
}
