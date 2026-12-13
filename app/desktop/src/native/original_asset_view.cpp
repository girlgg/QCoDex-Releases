#include "original_asset_view.hpp"
#include "widgets.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/catalog.hpp>
#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <format>

namespace qcodex::desktop {
    namespace {
        constexpr std::size_t page_size = 4096;

        bool covers(std::size_t length, std::size_t offset, std::size_t size) {
            return offset <= length && size <= length - offset;
        }

        std::string word(std::string_view id, std::string_view language) {
            return localization::translate(id, language);
        }

        const asset::DataValue &contents(const asset::DataValue &value) {
            const auto *object = std::get_if<asset::DataValue::Object>(&value.value);
            if (object && object->size() == 1 && value.navigation_field == 0) {
                const auto &child = object->front().data;
                if (child.deferred_array || std::holds_alternative<asset::DataValue::Array>(child.value) ||
                    std::holds_alternative<asset::DataValue::Object>(child.value) ||
                    std::holds_alternative<std::shared_ptr<const asset::DataTable>>(child.value)) {
                    return child;
                }
            }
            return value;
        }

        std::string_view cpp_type(const asset::DataEncoding *encoding) {
            if (!encoding) {
                return {};
            }
            constexpr std::pair<std::string_view, std::string_view> types[] = {{"u8", "std::uint8_t"},
                {"u16", "std::uint16_t"},
                {"u32", "std::uint32_t"},
                {"u64", "std::uint64_t"},
                {"i8", "std::int8_t"},
                {"i16", "std::int16_t"},
                {"i32", "std::int32_t"},
                {"i64", "std::int64_t"},
                {"s8", "std::int8_t"},
                {"s16", "std::int16_t"},
                {"s32", "std::int32_t"},
                {"s64", "std::int64_t"},
                {"f32", "float"},
                {"f64", "double"},
                {"bool", "bool"}};
            const std::string_view format = encoding->format;
            const auto primitive = format.substr(0, format.find(' '));
            for (const auto &[native, cpp] : types) {
                if (native == primitive) {
                    return cpp;
                }
            }
            return {};
        }

        std::string display_value(const asset::DataValue &value) {
            return std::visit([&](const auto &item) -> std::string {
                using T = std::decay_t<decltype(item)>;
                if constexpr (std::same_as<T, asset::DataRawRange> || std::same_as<T, std::monostate> ||
                    std::same_as<T, asset::DataValue::Object> || std::same_as<T, asset::DataValue::Array> ||
                    std::same_as<T, std::shared_ptr<const asset::DataTable>>) {
                    return "—";
                } else if constexpr (std::same_as<T, std::shared_ptr<const asset::AssetRef>>) {
                    return item ? item->native_key.value_or(item->asset_id) : "—";
                } else if constexpr (std::same_as<T, asset::DataSymbol>) {
                    if (item.name.empty() && value.state == asset::DataFieldState::unknown_use &&
                        cpp_type(value.encoding.get()).starts_with("std::uint")) {
                        return std::to_string(item.number);
                    }
                    return item.name.empty() ? std::format("0x{:X}", item.number)
                                             : std::format("0x{:X} {}", item.number, item.name);
                } else if constexpr (std::same_as<T, asset::DataLocalLink>) {
                    return item.name;
                } else {
                    return std::format("{}", item);
                }
            }, value.value);
        }

        std::string_view state_label(asset::DataFieldState state) {
            using enum asset::DataFieldState;
            switch (state) {
            case decoded:
                return {};
            case unknown_use:
                return "ui.DataPreview.unknown_use";
            case unknown_bytes:
                return "ui.DataPreview.unknown_bytes";
            case padding:
                return "ui.DataPreview.padding_bytes";
            case reserved:
                return "ui.DataPreview.reserved_bytes";
            case initialization:
                return "ui.DataPreview.initialization_bytes";
            case empty_reference:
                return "ui.DataPreview.empty_reference";
            case unbound_reference:
                return "ui.DataPreview.unbound_reference";
            case read_failed:
                return "ui.DataPreview.read_failed";
            case boundary_stop:
                return "ui.DataPreview.boundary_stop";
            }
            return {};
        }

        void text_line(std::string_view text) {
            if (!text.empty()) {
                ImGui::TextUnformatted(text.data(), text.data() + text.size());
            }
        }
    }

    OriginalAssetView::OriginalAssetView(jobs::TaskScope &tasks) : tasks(tasks) {}

    void OriginalAssetView::close() {
        array_task.cancel();
        array_task = {};
        reading_array = nullptr;
        bytes_task.cancel();
        bytes_task = {};
        bytes.clear();
        bytes_failure = {};
        requested_size = 0;
    }

    std::optional<OriginalAssetView::Range> OriginalAssetView::locate(
        const asset::DataPosition &position, std::size_t size) const {
        const auto &body = record->body;
        if (!body || !size || position.external_body) {
            return {};
        }
        const auto offset = position.body_coordinate && position.offset <= SIZE_MAX
            ? std::optional{static_cast<std::size_t>(position.offset)}
            : (body->locate_logical ? body->locate_logical(position, size) : std::nullopt);
        if (offset && covers(body->size, *offset, size)) {
            return Range{*offset, size};
        }
        return {};
    }

    /// @brief 优先使用提供方已发布的位置。相对偏移只在包含它的源字节相符时用于定位。
    std::optional<OriginalAssetView::Range> OriginalAssetView::locate(
        const asset::DataEncoding *encoding, const asset::DataEncoding *origin, bool top_level) const {
        const auto &body = record->body;
        if (!body || !encoding || !encoding->size()) {
            return {};
        }
        const auto size = encoding->size();
        std::optional<std::size_t> offset;
        if (encoding->position) {
            return locate(*encoding->position, size);
        } else if (encoding->offset && !encoding->bytes.empty() && !encoding->read_page) {
            const auto relative = *encoding->offset;
            if (origin) {
                if (auto range = locate(origin, nullptr, false); range &&
                    covers(origin->bytes.size(), relative, size) &&
                    std::ranges::equal(encoding->bytes, std::span(origin->bytes).subspan(relative, size))) {
                    offset = range->offset + relative;
                }
            } else if (top_level && body->root && covers(record->record.bytes.size(), relative, size) &&
                covers(body->size, *body->root, relative) &&
                std::ranges::equal(encoding->bytes, std::span(record->record.bytes).subspan(relative, size))) {
                offset = *body->root + relative;
            }
        }
        if (offset && covers(body->size, *offset, size)) {
            return Range{*offset, size};
        }
        return {};
    }

    void OriginalAssetView::append_field(const asset::DataValue &value,
        std::string name,
        std::string_view label,
        std::optional<std::size_t> parent,
        const asset::DataEncoding *origin) {
        const auto &child = contents(value);
        const auto *array = std::get_if<asset::DataValue::Array>(&child.value);
        const auto *table = std::get_if<std::shared_ptr<const asset::DataTable>>(&child.value);
        const auto *object = std::get_if<asset::DataValue::Object>(&child.value);
        const auto index = fields.size();
        Field field{.name = std::move(name),
            .label_id = label,
            .value = &value,
            .parent = parent,
            .bytes = locate(value.encoding.get(), origin, !parent)};
        field.path = parent ? fields[*parent].path + "/" + field.name : field.name;
        if (child.deferred_array) {
            field.count = child.deferred_array->count;
            if (const auto &rule = child.read_rule; rule && rule->target && rule->target_size) {
                field.deferred_bytes = locate(*rule->target, *rule->target_size);
            }
        } else if (array) {
            field.count = array->size();
        } else if (table && *table) {
            field.count = (*table)->rows;
        }
        field.group = (field.count && *field.count != 0) || (object && !object->empty());
        if (&child != &value && !field.bytes) {
            field.bytes = locate(child.encoding.get(), nullptr, false);
        }
        fields.push_back(std::move(field));
        if (auto loaded = arrays.find(&child); loaded != arrays.end()) {
            append_children(*loaded->second, index);
        } else {
            append_children(child, index);
        }
        fields[index].next = fields.size();
    }

    void OriginalAssetView::append_children(const asset::DataValue &value, std::optional<std::size_t> parent) {
        const auto *origin = parent ? value.encoding.get() : nullptr;
        if (const auto *object = std::get_if<asset::DataValue::Object>(&value.value)) {
            for (const auto &field : *object) {
                if (field.label_id == "ui.DataPreview.original_byte_range") {
                    continue;
                }
                append_field(field.data, field.name, field.label_id, parent, origin);
            }
        } else if (const auto *array = std::get_if<asset::DataValue::Array>(&value.value)) {
            for (std::size_t i = 0; i < array->size(); ++i) {
                append_field((*array)[i], std::format("[{}]", i), {}, parent, origin);
            }
        } else if (const auto *table = std::get_if<std::shared_ptr<const asset::DataTable>>(&value.value);
            table && *table) {
            for (std::size_t row = 0; row < (*table)->rows; ++row) {
                const auto index = fields.size();
                const auto name = std::format("[{}]", row);
                fields.push_back({.name = name,
                    .path = parent ? fields[*parent].path + "/" + name : name,
                    .parent = parent,
                    .group = true});
                for (std::size_t column = 0; column < (*table)->columns.size(); ++column) {
                    if (const auto *cell = (*table)->cell(row, column)) {
                        const auto &info = (*table)->columns[column];
                        append_field(*cell, info.name, info.label_id, index, origin);
                    }
                }
                fields[index].next = fields.size();
            }
        }
    }

    void OriginalAssetView::build_fields() {
        const auto selection = selected_field ? fields[*selected_field].path : std::string{};
        fields.clear();
        if (record->data) {
            append_children(*record->data, {});
        } else if (!record->record.fields.empty()) {
            asset::DataValue::Object values;
            for (const auto &field : record->record.fields) {
                values.push_back({field.role, {field.value}});
            }
            descriptions.value = std::move(values);
            append_children(descriptions, {});
            if (record->body && record->body->root) {
                const auto root = *record->body->root;
                for (std::size_t i = 0; i < fields.size(); ++i) {
                    const auto &field = record->record.fields[i];
                    if (field.width && covers(record->record.bytes.size(), field.offset, field.width) &&
                        covers(record->body->size, root, field.offset + field.width)) {
                        fields[i].bytes = Range{root + field.offset, field.width};
                    }
                }
            }
        }
        selected_field.reset();
        reveal_field.reset();
        if (!selection.empty()) {
            const auto found = std::ranges::find(fields, selection, &Field::path);
            if (found != fields.end()) {
                selected_field = static_cast<std::size_t>(found - fields.begin());
            }
        }
        refresh_rows();
    }

    void OriginalAssetView::refresh_rows() {
        rows.clear();
        for (std::size_t index = 0; index < fields.size();) {
            const auto &field = fields[index];
            rows.push_back(index);
            index = field.group && !expanded.contains(field.path) ? field.next : index + 1;
        }
    }

    void OriginalAssetView::select_byte(std::size_t offset) {
        clicked_byte = offset;
        highlighted = Range{offset, 1};
        reveal_byte_field(offset);
    }

    void OriginalAssetView::reveal_byte_field(std::size_t offset) {
        selected_field.reset();
        reveal_field.reset();
        auto best = SIZE_MAX;
        bool load = false;
        for (std::size_t i = 0; i < fields.size(); ++i) {
            const auto &field = fields[i];
            const auto consider = [&](const std::optional<Range> &range, bool deferred) {
                if (range && offset >= range->offset && offset - range->offset < range->size &&
                    (range->size < best ||
                        (range->size == best && selected_field && i > *selected_field &&
                            i < fields[*selected_field].next))) {
                    best = range->size;
                    selected_field = i;
                    load = deferred;
                }
            };
            consider(field.bytes, false);
            consider(field.deferred_bytes, true);
        }
        if (selected_field) {
            if (load) {
                expanded.insert(fields[*selected_field].path);
            }
            for (auto parent = fields[*selected_field].parent; parent; parent = fields[*parent].parent) {
                expanded.insert(fields[*parent].path);
            }
            reveal_field = selected_field;
            refresh_rows();
        }
    }

    void OriginalAssetView::request_array() {
        if (array_task.valid()) {
            return;
        }
        for (const auto index : rows) {
            const auto &field = fields[index];
            if (!field.group || !field.value || !expanded.contains(field.path)) {
                continue;
            }
            const auto &value = contents(*field.value);
            if (!value.deferred_array || arrays.contains(&value) || array_failures.contains(&value)) {
                continue;
            }
            reading_array = &value;
            array_task = tasks.launch("desktop.original-asset-fields",
                [array = value.deferred_array, lease = record->lease](
                    jobs::TaskContext &context) -> tasks::Result<std::shared_ptr<const asset::DataValue>> {
                const auto stop = context.stop_token();
                diagnostics::Failure failure;
                auto output = std::make_shared<asset::DataValue>();
                if (stop.stop_requested()) {
                    return diagnostics::cancellation_failure();
                }
                if (!lease->verify(failure) || !array->read(*output, failure, stop) || !lease->verify(failure)) {
                    return failure;
                }
                if (stop.stop_requested()) {
                    return diagnostics::cancellation_failure();
                }
                return std::shared_ptr<const asset::DataValue>(std::move(output));
            });
            return;
        }
    }

    void OriginalAssetView::request_bytes(std::size_t begin, std::size_t end) {
        if (!bytes.empty() && begin >= page_offset && covers(bytes.size(), begin - page_offset, end - begin)) {
            return;
        }
        if (requested_size && begin >= requested_offset &&
            covers(requested_size, begin - requested_offset, end - begin)) {
            return;
        }
        bytes_task.cancel();
        bytes_failure = {};
        requested_offset = begin / page_size * page_size;
        requested_size =
            end - requested_offset + std::min((page_size - end % page_size) % page_size, record->body->size - end);
        bytes_task = tasks.launch("desktop.original-asset-bytes",
            [body = record->body, lease = record->lease, offset = requested_offset, size = requested_size](
                jobs::TaskContext &context) -> tasks::Result<std::vector<std::uint8_t>> {
            const auto stop = context.stop_token();
            diagnostics::Failure failure;
            std::vector<std::uint8_t> output(size);
            if (stop.stop_requested()) {
                return diagnostics::cancellation_failure();
            }
            if (!lease->verify(failure) || !body->read_page(offset, output, failure, stop) || !lease->verify(failure)) {
                return failure;
            }
            if (stop.stop_requested()) {
                return diagnostics::cancellation_failure();
            }
            return output;
        });
    }

    void OriginalAssetView::poll() {
        if (array_task.valid() && array_task.ready()) {
            auto result = array_task.get();
            array_task = {};
            const auto *value = std::exchange(reading_array, nullptr);
            if (result) {
                arrays.emplace(value, std::move(result).value());
                build_fields();
                if (clicked_byte) {
                    reveal_byte_field(*clicked_byte);
                }
            } else {
                array_failures.insert_or_assign(value, result.error());
            }
        }
        if (bytes_task.valid() && bytes_task.ready()) {
            auto result = bytes_task.get();
            bytes_task = {};
            if (result) {
                page_offset = requested_offset;
                bytes = std::move(result).value();
            } else {
                bytes_failure = result.error();
            }
        }
    }

    void OriginalAssetView::draw_fields(std::string_view language, const OpenAsset &open_asset) {
        ui::heading(word("ui.DataPreview.parsed_fields", language).c_str());
        if (ImGui::IsItemHovered()) {
            if (record->data_failure) {
                ImGui::SetTooltip("%s", localization::render(record->data_failure->message, language).c_str());
            } else if (record->data_partial || !record->data) {
                ImGui::SetTooltip("%s", word("ui.DataPreview.partial", language).c_str());
            }
        }
        constexpr auto flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable |
            ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;
        if (!ImGui::BeginTable("##original-asset-field-table", 3, flags)) {
            return;
        }
        ImGui::TableSetupColumn(
            word("ui.DataPreview.field", language).c_str(), ImGuiTableColumnFlags_WidthStretch, 2.1F);
        ImGui::TableSetupColumn(
            word("ui.DataPreview.value", language).c_str(), ImGuiTableColumnFlags_WidthStretch, 1.4F);
        ImGui::TableSetupColumn(
            word("ui.DataPreview.cpp_encoding", language).c_str(), ImGuiTableColumnFlags_WidthStretch, 1.3F);
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        const auto line_height = ImGui::GetTextLineHeight();
        const auto marker_width = ImGui::GetFontSize() * 1.35F;
        const auto row_height = line_height + ImGui::GetStyle().CellPadding.y * 2.0F;
        const auto group_background = ImGui::GetColorU32(ImLerp(
            ImGui::GetStyleColorVec4(ImGuiCol_TableRowBg), ImGui::GetStyleColorVec4(ImGuiCol_HeaderHovered), 0.65F));
        ImGuiListClipper clip;
        clip.Begin(static_cast<int>(rows.size()), row_height);
        if (reveal_field) {
            const auto row = std::ranges::lower_bound(rows, *reveal_field);
            if (row != rows.end() && *row == *reveal_field) {
                clip.IncludeItemByIndex(static_cast<int>(row - rows.begin()));
            }
        }
        std::optional<std::size_t> toggle;
        while (clip.Step()) {
            for (int row = clip.DisplayStart; row < clip.DisplayEnd; ++row) {
                const auto index = rows[row];
                const auto &field = fields[index];
                const auto *value = field.value;
                ImGui::PushID(static_cast<int>(index));
                ImGui::TableNextRow();
                if (field.group) {
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, group_background);
                }
                ImGui::TableSetColumnIndex(0);
                const auto at = ImGui::GetCursorScreenPos();
                if (ImGui::Selectable(
                        "##field", selected_field == index, ImGuiSelectableFlags_SpanAllColumns, {0, line_height})) {
                    if (field.group) {
                        toggle = index;
                    } else {
                        selected_field = index;
                        clicked_byte.reset();
                        highlighted = field.bytes;
                        if (field.bytes) {
                            reveal_offset = field.bytes->offset;
                        }
                    }
                }
                const auto *ref = value ? std::get_if<std::shared_ptr<const asset::AssetRef>>(&value->value) : nullptr;
                if (ref && *ref && ImGui::BeginPopupContextItem("##original-field-reference")) {
                    if (ImGui::MenuItem(word("ui.ReferenceDialog.preview_this_asset", language).c_str())) {
                        open_asset(**ref);
                    }
                    ImGui::EndPopup();
                }
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
                    ImGui::BeginTooltip();
                    text_line(field.path);
                    if (!field.label_id.empty()) {
                        text_line(word(field.label_id, language));
                    }
                    if (value) {
                        if (value->encoding) {
                            text_line(value->encoding->format);
                        }
                        if (auto state = state_label(value->state); !state.empty()) {
                            text_line(word(state, language));
                        }
                        if (value->diagnostic) {
                            text_line(localization::render(value->diagnostic->message, language));
                        }
                        if (const auto issue = array_failures.find(&contents(*value)); issue != array_failures.end()) {
                            text_line(localization::render(issue->second.message, language));
                        }
                        const auto parsed = display_value(*value);
                        if (parsed != "—") {
                            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetFontSize() * 36.0F);
                            text_line(parsed);
                            ImGui::PopTextWrapPos();
                        }
                    }
                    ImGui::EndTooltip();
                }
                if (reveal_field == index) {
                    ImGui::SetScrollHereY(0.5F);
                    reveal_field.reset();
                }
                if (field.group) {
                    ImGui::SetCursorScreenPos(at);
                    ImGui::RenderArrow(ImGui::GetWindowDrawList(),
                        at,
                        ImGui::GetColorU32(ImGuiCol_TextDisabled),
                        expanded.contains(field.path) ? ImGuiDir_Down : ImGuiDir_Right,
                        0.66F);
                }
                ImGui::SetCursorScreenPos({at.x + marker_width, at.y});
                text_line(field.name);
                if (ImGui::TableSetColumnIndex(1)) {
                    if (field.count) {
                        text_line(localization::render(
                            localization::message("ui.DataPreview.items", {std::to_string(*field.count)}), language));
                    } else if (value && !field.group) {
                        auto parsed = display_value(*value);
                        std::ranges::replace(parsed, '\n', ' ');
                        std::ranges::replace(parsed, '\r', ' ');
                        text_line(parsed);
                    }
                }
                if (ImGui::TableSetColumnIndex(2) && value) {
                    text_line(cpp_type(value->encoding.get()));
                }
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
        if (toggle) {
            const auto &field = fields[*toggle];
            if (!expanded.erase(field.path)) {
                expanded.insert(field.path);
                if (field.value) {
                    array_failures.erase(&contents(*field.value));
                }
            }
            refresh_rows();
        }
        request_array();
    }

    void OriginalAssetView::draw_bytes(std::string_view language) {
        ui::heading(word("ui.DataPreview.raw_bytes", language).c_str());
        const auto &body = record->body;
        if (!body || !body->size || !body->read_page) {
            ui::detail(word("ui.DataPreview.base_unavailable", language).c_str());
            return;
        }
        const auto origin = ImGui::GetCursorScreenPos();
        const auto area = ImGui::GetContentRegionAvail();
        const auto unit = ImGui::GetFontSize();
        const auto stride = std::ceil(ImGui::GetTextLineHeightWithSpacing() + 2.0F);
        if (area.y < stride * 2 || area.x < unit * 8) {
            return;
        }
        const auto &style = ImGui::GetStyle();
        const auto glyph = ImGui::CalcTextSize("W").x;
        const auto cell = ImGui::CalcTextSize("FF").x + 5.0F;
        const auto digits = std::max<std::size_t>(8, std::format("{:X}", body->size - 1).size());
        const auto size_text = ImGui::CalcTextSize(std::string(digits, '0').c_str()).x;
        const auto hex_x = origin.x + size_text + unit;
        const auto right = origin.x + area.x - style.ScrollbarSize;
        const auto extra_gap = cell * 0.4F;
        const auto hex_start = [&](std::size_t column) {
            return hex_x + static_cast<float>(column) * cell + (column >= 8 ? extra_gap : 0.0F);
        };
        const auto hex_width = [&](std::size_t columns) {
            return static_cast<float>(columns) * cell + (columns > 8 ? extra_gap : 0.0F);
        };
        const auto ascii_start = [&](std::size_t columns) {
            return hex_x + hex_width(columns) + unit * 0.6F;
        };
        const auto fits_ascii = [&](std::size_t columns) {
            return ascii_start(columns) + glyph * static_cast<float>(columns) <= right;
        };
        const std::size_t columns = fits_ascii(16) ? 16 : (hex_x + hex_width(8) <= right ? 8 : 4);
        const auto ascii_x = ascii_start(columns);
        const bool ascii = columns >= 8 && fits_ascii(columns);
        const auto data_y = origin.y + stride;
        const auto visible = static_cast<ImS64>((area.y - stride) / stride);
        const auto lines = static_cast<ImS64>((body->size - 1) / columns + 1);
        const auto last_line = std::max<ImS64>(0, lines - visible);
        auto line = static_cast<ImS64>(first_byte / columns);
        const auto target = reveal_offset
            ? reveal_offset
            : (previous_columns && previous_columns != columns && highlighted ? std::optional{highlighted->offset}
                                                                              : std::nullopt);
        if (target) {
            const auto target_line = static_cast<ImS64>(*target / columns);
            if (target_line < line || target_line - line >= visible) {
                line = target_line - visible / 3;
            }
        }
        reveal_offset.reset();
        previous_columns = columns;
        if (ImGui::IsWindowHovered() && !ImGui::IsAnyItemActive()) {
            line -= static_cast<ImS64>(std::round(ImGui::GetIO().MouseWheel * 3.0F));
        }
        line = std::clamp<ImS64>(line, 0, last_line);
        if (lines > visible) {
            ImGui::ScrollbarEx(ImRect({right, data_y}, {origin.x + area.x, origin.y + area.y}),
                ImGui::GetID("##original-body-scroll"),
                ImGuiAxis_Y,
                &line,
                visible,
                lines);
        }
        first_byte = static_cast<std::size_t>(line) * columns;
        const auto amount = std::min(body->size - first_byte, static_cast<std::size_t>(visible) * columns);
        request_bytes(first_byte, first_byte + amount);
        const auto offset_color = ImGui::GetColorU32(ImGuiCol_TextDisabled);
        const auto value_color = ImGui::GetColorU32(ImGuiCol_Text);
        const auto divider = ImGui::GetColorU32(ImGuiCol_Separator);
        const auto selection_color = ImGui::GetColorU32(ImGuiCol_HeaderActive);
        const auto hover_color = ImGui::GetColorU32(ImGuiCol_HeaderHovered);
        const auto row_color = ImGui::GetColorU32(ImGuiCol_TableRowBgAlt);
        auto *draw = ImGui::GetWindowDrawList();
        const auto text_inset = (stride - ImGui::GetTextLineHeight()) * 0.5F;
        const auto draw_centered = [&](float x, float y, float width, ImU32 color, std::string_view text) {
            const auto *begin = text.data();
            const auto *end = begin + text.size();
            const auto text_width = ImGui::CalcTextSize(begin, end).x;
            draw->AddText({x + (width - text_width) * 0.5F, y + text_inset}, color, begin, end);
        };
        draw->PushClipRect(origin, {right, origin.y + area.y}, true);
        draw->AddText({origin.x, origin.y + text_inset}, offset_color, word("ui.DataPreview.offset", language).c_str());
        constexpr auto hex = "0123456789ABCDEF";
        for (std::size_t column = 0; column < columns; ++column) {
            const char label[] = {'0', hex[column]};
            draw_centered(hex_start(column), origin.y, cell, offset_color, {label, sizeof(label)});
        }
        if (ascii) {
            draw->AddText({ascii_x, origin.y + text_inset}, offset_color, "ASCII");
            draw->AddLine({ascii_x - unit * 0.35F, data_y}, {ascii_x - unit * 0.35F, origin.y + area.y}, divider);
        }
        draw->AddLine({origin.x, data_y - 2}, {right, data_y - 2}, divider);
        ImGui::SetCursorScreenPos({origin.x, data_y});
        const bool click = ImGui::InvisibleButton("##original-body-cells", {right - origin.x, area.y - stride});
        const bool grid_hovered = ImGui::IsItemHovered();
        const auto mouse = ImGui::GetIO().MousePos;
        for (std::size_t start = 0; start < amount; start += columns) {
            const auto y = data_y + static_cast<float>(start / columns) * stride;
            const auto offset = first_byte + start;
            if ((offset / columns) % 2) {
                draw->AddRectFilled({origin.x, y}, {right, y + stride}, row_color);
            }
            const auto label = std::format("{:0{}X}", offset, digits);
            draw->AddText({origin.x, y + text_inset}, offset_color, label.c_str());
            for (std::size_t column = 0; column < columns && start + column < amount; ++column) {
                const auto at = offset + column;
                const auto x = hex_start(column);
                const auto ascii_at = ascii_x + static_cast<float>(column) * glyph;
                const ImRect hex_cell{{x, y}, {x + cell, y + stride}};
                const ImRect ascii_cell{{ascii_at, y}, {ascii_at + glyph, y + stride}};
                const bool loaded = at >= page_offset && at - page_offset < bytes.size();
                const bool hovered =
                    loaded && grid_hovered && (hex_cell.Contains(mouse) || (ascii && ascii_cell.Contains(mouse)));
                if (hovered) {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                    if (click) {
                        select_byte(at);
                    }
                }
                const bool selected =
                    highlighted && at >= highlighted->offset && at - highlighted->offset < highlighted->size;
                if (selected || hovered) {
                    const auto background = selected ? selection_color : hover_color;
                    draw->AddRectFilled(hex_cell.Min, hex_cell.Max, background);
                    if (ascii) {
                        draw->AddRectFilled(ascii_cell.Min, ascii_cell.Max, background);
                    }
                }
                if (loaded) {
                    const auto byte = bytes[at - page_offset];
                    const char pair[] = {hex[byte >> 4], hex[byte & 15]};
                    draw_centered(x, y, cell, value_color, {pair, sizeof(pair)});
                    if (ascii) {
                        const char character = byte >= 0x20 && byte <= 0x7e ? static_cast<char>(byte) : '.';
                        draw_centered(ascii_at, y, glyph, value_color, {&character, 1});
                    }
                } else {
                    draw_centered(x, y, cell, offset_color, "--");
                }
            }
        }
        draw->PopClipRect();
        if (!bytes_failure.code.empty() && ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", localization::render(bytes_failure.message, language).c_str());
        }
    }

    void OriginalAssetView::draw(
        std::shared_ptr<const asset::SourceRecord> source, std::string_view language, const OpenAsset &open_asset) {
        if (source != record) {
            close();
            selected_field.reset();
            clicked_byte.reset();
            highlighted.reset();
            expanded.clear();
            arrays.clear();
            array_failures.clear();
            record = std::move(source);
            build_fields();
            first_byte = 0;
            previous_columns = 0;
            reveal_offset = record->body ? record->body->root : std::nullopt;
            if (!reveal_offset && record->body && record->data_body_range &&
                record->data_body_range->begin < record->body->size) {
                reveal_offset = record->data_body_range->begin;
            }
        }
        poll();
        const auto area = ImGui::GetContentRegionAvail();
        const auto at = ImGui::GetCursorScreenPos();
        const auto unit = ImGui::GetFontSize();
        const auto divider = unit * 0.35F;
        if (area.x <= divider || area.y <= divider + unit * 2) {
            return;
        }
        const bool vertical = area.x < unit * 44.0F;
        auto &fraction = vertical ? row_fraction : column_fraction;
        const auto extent = (vertical ? area.y : area.x) - divider;
        const auto first = extent * fraction;
        constexpr auto flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
        if (ImGui::BeginChild("##original-fields",
                vertical ? ImVec2{area.x, first} : ImVec2{first, area.y},
                ImGuiChildFlags_Borders,
                flags)) {
            draw_fields(language, open_asset);
        }
        ImGui::EndChild();
        ImGui::SetCursorScreenPos(vertical ? ImVec2{at.x, at.y + first} : ImVec2{at.x + first, at.y});
        ImGui::InvisibleButton("##original-split", vertical ? ImVec2{area.x, divider} : ImVec2{divider, area.y});
        if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
            ImGui::SetMouseCursor(vertical ? ImGuiMouseCursor_ResizeNS : ImGuiMouseCursor_ResizeEW);
            ImGui::GetWindowDrawList()->AddRectFilled(
                ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ImGui::GetColorU32(ImGuiCol_SeparatorHovered));
        }
        if (ImGui::IsItemActive()) {
            const auto delta = ImGui::GetIO().MouseDelta;
            fraction = std::clamp(fraction + (vertical ? delta.y : delta.x) / extent, 0.25F, 0.75F);
        }
        ImGui::SetCursorScreenPos(
            vertical ? ImVec2{at.x, at.y + first + divider} : ImVec2{at.x + first + divider, at.y});
        if (ImGui::BeginChild("##original-bytes",
                vertical ? ImVec2{area.x, extent - first} : ImVec2{extent - first, area.y},
                ImGuiChildFlags_Borders,
                flags)) {
            draw_bytes(language);
        }
        ImGui::EndChild();
    }
}
