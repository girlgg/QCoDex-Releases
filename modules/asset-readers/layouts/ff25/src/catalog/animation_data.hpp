#pragma once
#include <qcodex/asset_readers/iw_fastfile/structured_data.hpp>
#include "../native/xanim.hpp"
#include <algorithm>

namespace qcodex::asset_readers::ff25::catalog_detail {
    /** @brief 投影 FF25 两种 XAnim 根和原生读取器已绑定的局部子结构。
     * @note 事件标识高字由独立读取保存，原始页不提取外部流。
     */
    template<class Access, class Position>
    bool animation_data(const Access &reader,
        Position header,
        std::span<const std::uint8_t> raw,
        const AnimationLayout &layout,
        asset::DataValue &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        using namespace iw_fastfile;
        using asset::DataValue;
        std::size_t variant;
        if (!native::xanim::header_layout(layout, raw, variant, failure)) {
            return false;
        }
        auto fields = source_words(raw, layout.root_words[variant]);
        const auto data = [](auto &values, std::string_view name) -> DataValue & {
            return std::ranges::find_if(values, [name](const auto &field) {
                return field.name == name;
            })->data;
        };
        const auto count_at = [](auto bytes, const RecordLayout &record, std::string_view array) {
            const auto offset = record.count_at(array);
            const auto &fields = record.words;
            const auto count = std::ranges::find(fields, offset, &SourceWord::offset);
            return static_cast<std::size_t>(data_word(bytes.subspan(offset, count->width)));
        };
        const auto array = [&](Position owner,
                               auto bytes,
                               const RecordLayout &record,
                               auto &values,
                               std::string_view name,
                               const RecordLayout &row,
                               auto project) {
            return source_array(reader,
                owner,
                record.at(name),
                count_at(bytes, record, name),
                row.size,
                data(values, name),
                failure,
                stop,
                project);
        };
        const auto words = [](const RecordLayout &record) {
            return [&record](Position, auto bytes, DataValue &value, diagnostics::Failure &) {
                value.value = source_words(bytes, record.words);
                return true;
            };
        };
        for (const auto index : layout.root.read_order) {
            const auto name = animation_children[index];
            const auto offset = layout.root.at(name);
            switch (index) {
            case 0:
                if (!array(header, raw, layout.root, fields, name, layout.identifier, words(layout.identifier))) {
                    return false;
                }
                break;
            case 1:
                if (!array(header,
                        raw,
                        layout.root,
                        fields,
                        name,
                        layout.event,
                        [&](Position at, auto row, DataValue &value, diagnostics::Failure &) {
                    auto items = source_words(row, layout.event.words);
                    if (!array(at, row, layout.event, items, "entries", layout.parameter, words(layout.parameter))) {
                        return false;
                    }
                    value.value = std::move(items);
                    return true;
                })) {
                    return false;
                }
                break;
            case 2:
                if (!array(header,
                        raw,
                        layout.root,
                        fields,
                        name,
                        layout.stream,
                        [&](Position at, auto row, DataValue &value, diagnostics::Failure &) {
                    auto items = source_words(row, layout.stream.words);
                    const auto word = data_word(row.subspan(layout.stream.at("source_word_08"), 8));
                    if ((word >> 32) == layout.resident_mask) {
                        const auto size =
                            static_cast<std::size_t>(data_word(row.subspan(layout.stream.at("declared_size"), 4)));
                        std::optional<Position> target;
                        if (size &&
                            (!reader.resolve(at, layout.stream.at("resident_slot"), size, target, failure) ||
                                !target)) {
                            if (failure.code.empty()) {
                                failure = {"input_missing", "Resident animation stream has no local source"};
                            }
                            return false;
                        }
                        std::vector<std::uint8_t> bytes(size);
                        if (target && !reader.original(*target, bytes, failure)) {
                            return false;
                        }
                        auto &source = data(items, "resident_slot");
                        source.value = DataValue::Object{source_range("Resident bytes", 0, bytes)};
                        source.summary = asset::DataSymbol{data_word(source.encoding->bytes), {}};
                        source.navigation_field = 0;
                    }
                    value.value = std::move(items);
                    return true;
                })) {
                    return false;
                }
                break;
            case 3: {
                DataValue payload;
                if (!reader.animation_payload_reference(
                        reader.at(header, offset, 8), raw.subspan(offset, 8), payload, failure)) {
                    return false;
                }
                auto &slot = data(fields, name);
                payload.encoding = slot.encoding;
                slot = std::move(payload);
                break;
            }
            case 4:
                if (!source_array(reader,
                        header,
                        offset,
                        1,
                        layout.auxiliary.size,
                        data(fields, name),
                        failure,
                        stop,
                        [&](Position at, auto row, DataValue &value, diagnostics::Failure &) {
                    auto items = source_words(row, layout.auxiliary.words);
                    for (const auto child : layout.auxiliary.read_order) {
                        const auto field = animation_auxiliary_children[child];
                        const auto &element = layout.auxiliary_rows[std::min(child, layout.auxiliary_rows.size() - 1)];
                        if (!array(at, row, layout.auxiliary, items, field, element, words(element))) {
                            return false;
                        }
                    }
                    value.value = std::move(items);
                    return true;
                })) {
                    return false;
                }
                break;
            case 5:
                if (!array(header,
                        raw,
                        layout.root,
                        fields,
                        name,
                        layout.material,
                        [&](Position at, auto row, DataValue &value, diagnostics::Failure &issue) {
                    const auto slot = layout.material.at("asset");
                    return reader.animation_material_reference(
                        reader.at(at, slot, 8), row.subspan(slot, 8), value, issue);
                })) {
                    return false;
                }
                break;
            }
        }
        output.value = std::move(fields);
        return true;
    }
}
