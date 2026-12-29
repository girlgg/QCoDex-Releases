#include <qcodex/asset/script_graph.hpp>
#include "record_inspection.hpp"
#include "widgets.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/catalog.hpp>
#include <imgui.h>
#include <algorithm>
#include <format>
#include <limits>

namespace qcodex::desktop {
    namespace {
        constexpr std::size_t byte_page_size = 4096, line_bytes = 8;

        bool covers(std::size_t length, std::size_t offset, std::size_t size) {
            return offset <= length && size <= length - offset;
        }

        std::string word(std::string_view id, std::string_view language) {
            return localization::translate(id, language);
        }

        std::string display_value(const asset::DataValue &value, std::string_view language) {
            if (value.deferred_array) {
                return localization::render(
                    localization::message("ui.DataPreview.items", {std::to_string(value.deferred_array->count)}),
                    language);
            }
            if (const auto *token = std::get_if<asset::DataSymbol>(&value.summary)) {
                return std::format("0x{:X}", token->number);
            }
            return std::visit([&](const auto &item) -> std::string {
                using T = std::decay_t<decltype(item)>;
                if constexpr (std::same_as<T, asset::DataValue::Object> || std::same_as<T, asset::DataValue::Array>) {
                    return localization::render(
                        localization::message("ui.DataPreview.items", {std::to_string(item.size())}), language);
                } else if constexpr (std::same_as<T, std::shared_ptr<const asset::DataTable>>) {
                    return item
                        ? localization::render(
                              localization::message("ui.DataPreview.rows", {std::to_string(item->rows)}), language)
                        : "—";
                } else if constexpr (std::same_as<T, std::monostate>) {
                    return "—";
                } else if constexpr (std::same_as<T, std::shared_ptr<const asset::AssetRef>>) {
                    return item ? item->native_key.value_or(item->asset_id) : "—";
                } else if constexpr (std::same_as<T, asset::DataRawRange>) {
                    return ui::format_bytes(item.length);
                } else if constexpr (std::same_as<T, asset::DataSymbol>) {
                    return std::format("0x{:X} {}", item.number, item.name);
                } else if constexpr (std::same_as<T, asset::DataLocalLink>) {
                    return item.native_value ? std::format("0x{:X} {}", *item.native_value, item.name) : item.name;
                } else {
                    return std::format("{}", item);
                }
            }, value.value);
        }

        std::string_view field_state(asset::DataFieldState state) {
            using State = asset::DataFieldState;
            switch (state) {
            case State::decoded:
                return {};
            case State::unknown_use:
                return "ui.DataPreview.unknown_use";
            case State::unknown_bytes:
                return "ui.DataPreview.unknown_bytes";
            case State::padding:
                return "ui.DataPreview.padding_bytes";
            case State::reserved:
                return "ui.DataPreview.reserved_bytes";
            case State::initialization:
                return "ui.DataPreview.initialization_bytes";
            case State::empty_reference:
                return "ui.DataPreview.empty_reference";
            case State::unbound_reference:
                return "ui.DataPreview.unbound_reference";
            case State::read_failed:
                return "ui.DataPreview.read_failed";
            case State::boundary_stop:
                return "ui.DataPreview.boundary_stop";
            }
            return {};
        }

        bool confirm_focused_item() {
            return ImGui::IsItemFocused() &&
                (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false));
        }

        bool same_coordinates(const asset::DataPosition &a, const asset::DataPosition &b) {
            return a.body_coordinate == b.body_coordinate && a.stream == b.stream;
        }

        /// @brief 只在提供方的根字段编码及源坐标与实读根字节吻合时标注 BODY 地址。
        std::optional<asset::DataPosition> root_position(const asset::SourceRecord &record) {
            if (!record.data || !record.data_body_range) {
                return {};
            }
            const auto *fields = std::get_if<asset::DataValue::Object>(&record.data->value);
            if (!fields) {
                return {};
            }
            const std::span<const std::uint8_t> bytes = record.record.bytes;
            for (const auto &field : *fields) {
                const auto &encoding = field.data.encoding;
                if (encoding && encoding->offset && encoding->position && encoding->position->body_coordinate &&
                    encoding->position->offset >= *encoding->offset &&
                    encoding->position->offset - *encoding->offset == record.data_body_range->begin &&
                    !encoding->bytes.empty() && covers(bytes.size(), *encoding->offset, encoding->bytes.size()) &&
                    std::ranges::equal(encoding->bytes, bytes.subspan(*encoding->offset, encoding->bytes.size()))) {
                    auto position = *encoding->position;
                    position.offset = record.data_body_range->begin;
                    return position;
                }
            }
            return {};
        }

        std::size_t line_count(std::size_t size) {
            return size / line_bytes + (size % line_bytes != 0);
        }
    }

    RecordInspection::RecordInspection(jobs::TaskScope &jobs) : jobs(jobs) {}

    std::size_t RecordInspection::Region::size() const {
        return encoding && encoding->read_page ? encoding->size() : bytes.size();
    }

    std::size_t RecordInspection::Region::page_size() const {
        return std::min(byte_page_size, size() - page);
    }

    void RecordInspection::close() {
        byte_read.task.cancel();
        byte_read = {};
        array_task.cancel();
        array_task = {};
        reading_array = nullptr;
    }

    void RecordInspection::project_record() {
        byte_read.task.cancel();
        byte_read = {};
        fields.clear();
        regions.clear();
        ranges.clear();
        record_descriptions.value = std::monostate{};
        selected_field.reset();
        selected_byte.reset();
        reveal_field.reset();
        reveal_byte.reset();
        std::optional<Range> root;
        if (!record->record.bytes.empty()) {
            regions.push_back({.position = root_position(*record), .bytes = record->record.bytes});
            root = Range{0, 0, record->record.bytes.size()};
        }
        if (record->data) {
            project(*record->data, {}, {}, root);
        } else if (!record->record.fields.empty()) {
            asset::DataValue::Object descriptions;
            descriptions.reserve(record->record.fields.size());
            for (const auto &field : record->record.fields) {
                descriptions.push_back({field.role, {field.value}});
            }
            record_descriptions.value = std::move(descriptions);
            const auto &values = std::get<asset::DataValue::Object>(record_descriptions.value);
            for (std::size_t index = 0; index < values.size(); ++index) {
                const auto &description = record->record.fields[index];
                const auto &value = values[index];
                std::optional<Range> bytes;
                if (root && description.width && covers(root->size, description.offset, description.width)) {
                    bytes = Range{root->region, description.offset, description.width};
                    regions[root->region].fields.push_back(fields.size());
                }
                fields.push_back({value.name, &value.data, {}, bytes});
            }
        }
    }

    std::optional<RecordInspection::Range> RecordInspection::locate(
        const std::shared_ptr<const asset::DataEncoding> &encoding,
        std::string_view path,
        std::optional<Range> parent,
        bool root_member) {
        if (!encoding || !encoding->size()) {
            return {};
        }
        if (const auto previous = ranges.find(encoding.get()); previous != ranges.end()) {
            return previous->second;
        }
        if (parent) {
            const auto &region = regions[parent->region];
            std::optional<std::uint64_t> offset;
            if (encoding->position && region.position) {
                if (same_coordinates(*encoding->position, *region.position) &&
                    encoding->position->offset >= region.position->offset) {
                    offset = encoding->position->offset - region.position->offset;
                }
            } else if (root_member && encoding->offset && covers(parent->size, *encoding->offset, encoding->size())) {
                offset = parent->offset + *encoding->offset;
            }
            if (offset && *offset <= region.bytes.size() && !encoding->bytes.empty() && !encoding->read_page &&
                covers(region.bytes.size(), static_cast<std::size_t>(*offset), encoding->bytes.size()) &&
                std::ranges::equal(
                    encoding->bytes, region.bytes.subspan(static_cast<std::size_t>(*offset), encoding->bytes.size()))) {
                const Range range{parent->region, static_cast<std::size_t>(*offset), encoding->size()};
                ranges.emplace(encoding.get(), range);
                return range;
            }
        }
        const Range range{regions.size(), 0, encoding->size()};
        regions.push_back({.label = std::string(path),
            .position = encoding->position,
            .bytes = encoding->bytes,
            .encoding = encoding});
        ranges.emplace(encoding.get(), range);
        return range;
    }

    void RecordInspection::project(const asset::DataValue &value,
        std::string path,
        std::string_view label,
        std::optional<Range> parent,
        bool root_member) {
        const auto bytes = locate(value.encoding, path, parent, root_member);
        const auto scope = bytes ? bytes : parent;
        const auto *object = std::get_if<asset::DataValue::Object>(&value.value);
        const auto *array = std::get_if<asset::DataValue::Array>(&value.value);
        const auto *table = std::get_if<std::shared_ptr<const asset::DataTable>>(&value.value);
        const bool group = object || array || table;
        if (!path.empty() && !std::holds_alternative<asset::DataRawRange>(value.value) &&
            (!group || bytes || value.deferred_array)) {
            if (bytes) {
                regions[bytes->region].fields.push_back(fields.size());
            }
            fields.push_back({path, &value, label, bytes});
        }
        if (const auto loaded = arrays.find(&value); loaded != arrays.end()) {
            project(*loaded->second, std::move(path), {}, scope);
            return;
        }
        if (object) {
            for (const auto &child : *object) {
                const auto child_path = path.empty() ? child.name : path + "." + child.name;
                project(child.data, child_path, child.label_id, scope, path.empty());
            }
        } else if (array) {
            for (std::size_t index = 0; index < array->size(); ++index) {
                project((*array)[index], std::format("{}[{}]", path, index), {}, scope);
            }
        } else if (table && *table) {
            for (std::size_t row = 0; row < (*table)->rows; ++row) {
                const auto prefix = std::format("{}[{}].", path, row);
                for (std::size_t column = 0; column < (*table)->columns.size(); ++column) {
                    const auto *cell = (*table)->cell(row, column);
                    if (cell) {
                        const auto &info = (*table)->columns[column];
                        project(*cell, prefix + info.name, info.label_id, scope);
                    }
                }
            }
        }
    }

    void RecordInspection::start_array(const asset::DataValue &value) {
        reading_array = &value;
        array_task = jobs.launch("desktop.original-asset-fields",
            [array = value.deferred_array, lease = record->lease](
                jobs::TaskContext &context) -> tasks::Result<std::shared_ptr<const asset::DataValue>> {
            const auto stop = context.stop_token();
            if (stop.stop_requested()) {
                return diagnostics::cancellation_failure();
            }
            diagnostics::Failure failure;
            auto output = std::make_shared<asset::DataValue>();
            if (!lease->verify(failure) || !array->read(*output, failure, stop) || !lease->verify(failure)) {
                return failure;
            }
            if (stop.stop_requested()) {
                return diagnostics::cancellation_failure();
            }
            return std::shared_ptr<const asset::DataValue>(std::move(output));
        });
    }

    void RecordInspection::start_byte_page(std::size_t region_index) {
        const auto &region = regions[region_index];
        byte_read.region = region_index;
        byte_read.page = region.page;
        byte_read.task = jobs.launch("desktop.original-asset-bytes",
            [encoding = region.encoding, lease = record->lease, offset = region.page, size = region.page_size()](
                jobs::TaskContext &context) -> tasks::Result<std::vector<std::uint8_t>> {
            if (context.stop_token().stop_requested()) {
                return diagnostics::cancellation_failure();
            }
            diagnostics::Failure failure;
            std::vector<std::uint8_t> output(size);
            if (!lease->verify(failure) || !encoding->read_page(offset, output, failure) || !lease->verify(failure)) {
                return failure;
            }
            if (context.stop_token().stop_requested()) {
                return diagnostics::cancellation_failure();
            }
            return output;
        });
    }

    void RecordInspection::poll() {
        if (array_task.valid() && array_task.ready()) {
            auto result = array_task.get();
            array_task = {};
            const auto *value = std::exchange(reading_array, nullptr);
            if (result) {
                arrays.emplace(value, std::move(result).value());
                project_record();
            } else {
                array_failures.insert_or_assign(value, result.error());
            }
        }
        if (byte_read.task.valid() && byte_read.task.ready()) {
            auto result = byte_read.task.get();
            auto &region = regions[byte_read.region];
            if (region.page == byte_read.page) {
                if (result) {
                    region.page_bytes = std::move(result).value();
                } else {
                    region.failure = result.error();
                }
            }
            byte_read = {};
        }
    }

    void RecordInspection::choose_page(Region &region, std::size_t page) {
        if (region.page != page) {
            region.page = page;
            region.page_bytes.clear();
            region.failure = {};
        }
    }

    void RecordInspection::select_field(std::size_t index) {
        selected_field = index;
        selected_byte = fields[index].bytes;
        reveal_byte = selected_byte;
        if (selected_byte) {
            auto &region = regions[selected_byte->region];
            choose_page(region, selected_byte->offset / byte_page_size * byte_page_size);
        }
    }

    void RecordInspection::select_byte(std::size_t region, std::size_t offset) {
        selected_byte = Range{region, offset, 1};
        selected_field.reset();
        std::size_t best = (std::numeric_limits<std::size_t>::max)();
        for (const auto index : regions[region].fields) {
            const auto &range = *fields[index].bytes;
            if (offset < range.offset || offset - range.offset >= range.size) {
                continue;
            }
            if (range.size < best) {
                best = range.size;
                selected_field = index;
            } else if (range.size == best) {
                selected_field.reset();
            }
        }
        reveal_field = selected_field;
    }

    void RecordInspection::draw_fields(std::string_view language, const OpenAsset &open_asset) {
        if (fields.empty()) {
            ui::detail(word("ui.DataPreview.empty_rows", language).c_str());
            return;
        }
        if (!ImGui::BeginTable("##original-fields-table",
                2,
                ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp |
                    ImGuiTableFlags_Resizable | ImGuiTableFlags_NoSavedSettings)) {
            return;
        }
        ImGui::TableSetupColumn(
            word("ui.DataPreview.field", language).c_str(), ImGuiTableColumnFlags_WidthStretch, 1.0F);
        ImGui::TableSetupColumn(
            word("ui.DataPreview.value", language).c_str(), ImGuiTableColumnFlags_WidthStretch, 1.0F);
        ImGui::TableHeadersRow();
        const auto line = ImGui::GetFrameHeight();
        const auto stride = line + ImGui::GetStyle().CellPadding.y * 2.0F;
        if (reveal_field) {
            ImGui::SetScrollY(
                std::max(0.0F, static_cast<float>(*reveal_field) * stride - ImGui::GetWindowHeight() * 0.35F));
            reveal_field.reset();
        }
        ImGuiListClipper clip;
        clip.Begin(static_cast<int>(fields.size()), stride);
        while (clip.Step()) {
            for (int index = clip.DisplayStart; index < clip.DisplayEnd; ++index) {
                const auto &field = fields[static_cast<std::size_t>(index)];
                const auto &value = *field.value;
                ImGui::PushID(index);
                ImGui::TableNextRow(ImGuiTableRowFlags_None, stride);
                ImGui::TableSetColumnIndex(0);
                const auto caption = field.path + "###field";
                const bool clicked = ui::selectable_row(caption.c_str(),
                    selected_field == static_cast<std::size_t>(index),
                    ImGuiSelectableFlags_SpanAllColumns,
                    line);
                if (clicked || confirm_focused_item()) {
                    select_field(static_cast<std::size_t>(index));
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", field.path.c_str());
                }
                if (ImGui::TableSetColumnIndex(1)) {
                    const auto text = display_value(value, language);
                    if (const auto *ref = std::get_if<std::shared_ptr<const asset::AssetRef>>(&value.value);
                        ref && *ref && ImGui::SmallButton((text + "###reference").c_str())) {
                        open_asset(**ref);
                    } else if (!ref || !*ref) {
                        auto description = text;
                        if (value.encoding && !value.encoding->format.empty()) {
                            description += " · " + value.encoding->format;
                        }
                        if (const auto state = field_state(value.state); !state.empty()) {
                            description += " · " + word(state, language);
                        }
                        if (value.deferred_array && !arrays.contains(&value)) {
                            const auto failed = array_failures.find(&value);
                            const bool loading = reading_array == &value;
                            const auto action =
                                word(loading ? "ui.DataPreview.reading"
                                             : (failed == array_failures.end() ? "ui.DataPreview.read_fields"
                                                                               : "ui.DataPreview.retry_fields"),
                                    language);
                            ImGui::BeginDisabled(array_task.valid());
                            if (ImGui::SmallButton((action + "###load").c_str())) {
                                start_array(value);
                            }
                            ImGui::EndDisabled();
                            if (failed != array_failures.end()) {
                                description += " · " + localization::render(failed->second.message, language);
                            }
                            ImGui::SameLine();
                        }
                        auto single_line = description;
                        std::ranges::replace(single_line, '\n', ' ');
                        std::ranges::replace(single_line, '\r', ' ');
                        ImGui::AlignTextToFramePadding();
                        ImGui::TextUnformatted(single_line.c_str());
                        if (ImGui::IsItemHovered()) {
                            auto tooltip = description;
                            if (!field.label_id.empty()) {
                                tooltip += "\n" + word(field.label_id, language);
                            }
                            if (value.diagnostic) {
                                tooltip += "\n" + localization::render(value.diagnostic->message, language);
                            }
                            ImGui::SetTooltip("%s", tooltip.c_str());
                        }
                    }
                }
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }

    void RecordInspection::draw_byte_line(
        std::size_t index, std::size_t offset, const std::vector<std::string> &hex_digits) {
        const auto &region = regions[index];
        const auto data = region.encoding && region.encoding->read_page
            ? std::span<const std::uint8_t>(region.page_bytes)
            : region.bytes.subspan(region.page, region.page_size());
        if (data.empty()) {
            ImGui::Dummy({1, ImGui::GetFrameHeight()});
            return;
        }
        const std::uint64_t base =
            region.position ? region.position->offset : (region.encoding ? region.encoding->offset.value_or(0) : 0);
        const auto address = std::format("0x{:08X}", base + offset);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(address.c_str());
        const float cell_width = ImGui::CalcTextSize("FF").x + ImGui::GetStyle().FramePadding.x;
        const auto count = std::min(line_bytes, data.size() - (offset - region.page));
        for (std::size_t column = 0; column < count; ++column) {
            const auto at = offset + column;
            ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
            ImGui::PushID(static_cast<int>(column));
            const bool active = selected_byte && selected_byte->region == index && at >= selected_byte->offset &&
                at - selected_byte->offset < selected_byte->size;
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0F);
            ImGui::PushStyleColor(ImGuiCol_Button, active ? ImGui::GetStyleColorVec4(ImGuiCol_Header) : ImVec4{});
            const bool clicked =
                ImGui::Button(hex_digits[data[at - region.page]].c_str(), {cell_width, ImGui::GetFrameHeight()});
            ImGui::PopStyleColor();
            ImGui::PopStyleVar();
            if (clicked || confirm_focused_item()) {
                select_byte(index, at);
            }
            ImGui::PopID();
        }
    }

    void RecordInspection::draw_bytes(std::string_view language) {
        if (regions.empty()) {
            ui::detail(word("ui.DataPreview.base_unavailable", language).c_str());
            return;
        }
        int lines = 0;
        for (auto &region : regions) {
            region.first_line = lines;
            lines += 1 + static_cast<int>(line_count(region.page_size()));
        }
        const float stride = ImGui::GetFrameHeightWithSpacing();
        if (reveal_byte) {
            const auto &region = regions[reveal_byte->region];
            const auto row = region.first_line + 1 + static_cast<int>((reveal_byte->offset - region.page) / line_bytes);
            ImGui::SetScrollY(std::max(0.0F, static_cast<float>(row) * stride - ImGui::GetWindowHeight() * 0.35F));
            reveal_byte.reset();
        }
        static const auto hex_digits = [] {
            std::vector<std::string> values;
            for (unsigned byte = 0; byte < 256; ++byte) {
                values.push_back(std::format("{:02X}", byte));
            }
            return values;
        }();
        ImGuiListClipper clip;
        clip.Begin(lines, stride);
        while (clip.Step()) {
            for (int row = clip.DisplayStart; row < clip.DisplayEnd; ++row) {
                const auto found = std::ranges::upper_bound(regions, row, {}, &Region::first_line) - 1;
                const auto index = static_cast<std::size_t>(found - regions.begin());
                auto &region = *found;
                if (region.encoding && region.encoding->read_page && region.page_bytes.empty() &&
                    !byte_read.task.valid() && region.failure.code.empty()) {
                    start_byte_page(index);
                }
                ImGui::PushID(row);
                if (row == region.first_line) {
                    const auto label =
                        region.label.empty() ? word("ui.DataPreview.root_record", language) : region.label;
                    if (region.size() > byte_page_size) {
                        ImGui::BeginDisabled(region.page == 0);
                        if (ImGui::SmallButton("<##previous")) {
                            choose_page(region, region.page - byte_page_size);
                        }
                        ImGui::EndDisabled();
                        ImGui::SameLine();
                        ImGui::BeginDisabled(region.size() - region.page <= byte_page_size);
                        if (ImGui::SmallButton(">##next")) {
                            choose_page(region, region.page + byte_page_size);
                        }
                        ImGui::EndDisabled();
                        ImGui::SameLine();
                    }
                    auto title = label;
                    if (region.position && region.position->body_coordinate) {
                        title += " · BODY";
                    } else if (!region.position) {
                        title += " · " +
                            word(region.encoding && region.encoding->offset ? "ui.DataPreview.relative_offset"
                                                                            : "ui.DataPreview.range_offset",
                                language);
                    }
                    if (region.position && region.position->stream) {
                        title += " · " +
                            localization::render(localization::message("ui.DataPreview.read_stream",
                                                     {std::to_string(*region.position->stream)}),
                                language);
                    }
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted(title.c_str());
                    if (ImGui::IsItemHovered()) {
                        const auto detail = region.failure.code.empty()
                            ? title
                            : localization::render(region.failure.message, language);
                        ImGui::SetTooltip("%s", detail.c_str());
                    }
                    if (!region.failure.code.empty()) {
                        ImGui::SameLine();
                        ui::detail(word("ui.DataPreview.read_failed", language).c_str());
                    }
                } else {
                    const auto offset =
                        region.page + static_cast<std::size_t>(row - region.first_line - 1) * line_bytes;
                    if (offset - region.page < region.page_size()) {
                        draw_byte_line(index, offset, hex_digits);
                    } else {
                        ImGui::Dummy({1, ImGui::GetFrameHeight()});
                    }
                }
                ImGui::PopID();
            }
        }
    }

    namespace {
        void copy_value(const std::string &text, std::string_view language) {
            if (ImGui::BeginPopupContextItem("##copy")) {
                if (ImGui::MenuItem(word("ui.DataPreview.copy", language).c_str())) {
                    ImGui::SetClipboardText(text.c_str());
                }
                ImGui::EndPopup();
            }
        }

        /// @brief 按当前路径展开引用，同一对象在其他分支仍可访问。分页索引随 ImGui 节点保存。
        void graph_node(const asset::ScriptGraph &graph,
            const asset::ScriptValue &value,
            std::string_view label,
            std::vector<std::size_t> &path,
            std::string_view language) {
            using S = asset::ScriptValue;
            ImGui::PushID(&value);
            if (const auto *ref = std::get_if<asset::ScriptReference>(&value.value)) {
                if (ref->index >= graph.nodes.size() || std::ranges::find(path, ref->index) != path.end()) {
                    ImGui::TextDisabled("%.*s -> n%zu (cycle)", int(label.size()), label.data(), ref->index);
                } else {
                    path.push_back(ref->index);
                    graph_node(
                        graph, graph.nodes[ref->index], std::format("{} -> n{}", label, ref->index), path, language);
                    path.pop_back();
                }
            } else if (const auto *array = std::get_if<S::Array>(&value.value)) {
                if (ImGui::TreeNodeEx("##array",
                        ImGuiTreeNodeFlags_SpanAvailWidth,
                        "%.*s  [%zu]",
                        int(label.size()),
                        label.data(),
                        array->size())) {
                    constexpr int page_size = 128;
                    const auto pages = std::max(1, int((array->size() + page_size - 1) / page_size));
                    const auto id = ImGui::GetID("page");
                    auto *storage = ImGui::GetStateStorage();
                    int page = std::clamp(storage->GetInt(id, 1), 1, pages);
                    if (pages > 1 && ImGui::SliderInt("##page", &page, 1, pages)) {
                        storage->SetInt(id, page);
                    }
                    const auto begin = std::size_t(page - 1) * page_size;
                    for (auto i = begin; i < std::min(array->size(), begin + page_size); ++i) {
                        graph_node(graph, (*array)[i], std::format("[{}]", i), path, language);
                    }
                    ImGui::TreePop();
                }
            } else if (const auto *fields = std::get_if<S::Object>(&value.value)) {
                const auto *key = fields->empty() || fields->front().name != "key"
                    ? nullptr
                    : std::get_if<asset::DataSymbol>(&fields->front().data.value);
                const auto title = key ? std::format("{}  0x{:016x}", label, key->number) : std::string(label);
                if (ImGui::TreeNodeEx("##object", ImGuiTreeNodeFlags_SpanAvailWidth, "%s", title.c_str())) {
                    for (const auto &field : *fields) {
                        graph_node(graph, field.data, field.name, path, language);
                    }
                    ImGui::TreePop();
                }
            } else {
                asset::DataValue scalar;
                std::visit([&](const auto &item) {
                    if constexpr (requires { scalar.value = item; }) {
                        scalar.value = item;
                    }
                }, value.value);
                const auto text = display_value(scalar, language);
                ImGui::TextDisabled("%.*s", int(label.size()), label.data());
                ImGui::SameLine();
                ImGui::TextUnformatted(text.c_str());
                copy_value(text, language);
            }
            ImGui::PopID();
        }

        /// @brief 仅展开当前可见的对象；重复键通过条目序号区分。
        void script_node(std::string_view label, const asset::DataValue &value, std::string_view language) {
            using V = asset::DataValue;
            const auto *array = std::get_if<V::Array>(&value.value);
            const auto *object = std::get_if<V::Object>(&value.value);
            ImGui::PushID(&value);
            if (!array && !object) {
                const auto text = display_value(value, language);
                ImGui::TextDisabled("%.*s", int(label.size()), label.data());
                ImGui::SameLine();
                ImGui::TextUnformatted(text.c_str());
                copy_value(text, language);
            } else {
                std::string summary = display_value(value, language);
                if (object && !object->empty() && object->front().name == "key") {
                    const auto name = std::ranges::find(*object, "name", &asset::DataField::name);
                    summary = (name == object->end() ? std::string{} : display_value(name->data, language) + "  ") +
                        display_value(object->front().data, language) + "   " +
                        display_value(object->back().data, language);
                }
                if (ImGui::TreeNodeEx("##node",
                        ImGuiTreeNodeFlags_SpanAvailWidth,
                        "%.*s    %s",
                        int(label.size()),
                        label.data(),
                        summary.c_str())) {
                    if (object) {
                        for (const auto &child : *object) {
                            script_node(child.name, child.data, language);
                        }
                    } else {
                        for (std::size_t i = 0; i < array->size(); ++i) {
                            script_node(std::format("[{}]", i), (*array)[i], language);
                        }
                    }
                    ImGui::TreePop();
                }
            }
            ImGui::PopID();
        }
    }

    /** @brief 按显示字典索引取值。搜索覆盖所有列，横向分组避免超过 ImGui 列数上限。 */
    void RecordInspection::draw_table(const asset::DataTable &table, std::string_view language) {
        constexpr int page_size = 48;
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 15);
        if (ImGui::InputTextWithHint(
                "##filter", word("ui.DataPreview.find", language).c_str(), filter, sizeof(filter))) {
            matches.clear();
            if (filter[0]) {
                std::vector<bool> found(table.rows);
                for (const auto &column : table.columns) {
                    std::vector<bool> hit;
                    for (const auto &item : column.values) {
                        hit.push_back(display_value(item, language).find(filter) != std::string::npos);
                    }
                    for (std::size_t row = 0; row < table.rows; ++row) {
                        if (row < column.indices.size() && column.indices[row] < hit.size() &&
                            hit[column.indices[row]]) {
                            found[row] = true;
                        }
                    }
                }
                for (std::size_t row = 0; row < found.size(); ++row) {
                    if (found[row]) {
                        matches.push_back(row);
                    }
                }
            }
        }
        const auto count = filter[0] ? matches.size() : table.rows;
        ImGui::SameLine();
        ImGui::TextDisabled("%zu / %zu  ×  %zu", count, table.rows, table.columns.size());
        if (table.columns.size() > page_size) {
            const int pages = static_cast<int>((table.columns.size() + page_size - 1) / page_size);
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
            ImGui::SliderInt("##column-page", &column_page, 1, pages, "%d", ImGuiSliderFlags_AlwaysClamp);
        }
        const auto begin = std::size_t(column_page - 1) * page_size;
        const auto end = std::min(begin + page_size, table.columns.size());
        if (!count || begin >= end) {
            ui::detail(word("ui.DataPreview.empty_rows", language).c_str());
            return;
        }
        const auto flags = ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable |
            ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg;
        if (!ImGui::BeginTable("##string-table", int(end - begin) + 1, flags)) {
            return;
        }
        ImGui::TableSetupScrollFreeze(1, 1);
        ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 4);
        for (auto i = begin; i < end; ++i) {
            const auto &column = table.storage->columns[i];
            const auto title = std::format("{} {} ({})", table.columns[i].name, column.encoding, column.tag);
            ImGui::TableSetupColumn(title.c_str(), ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 13);
        }
        ImGui::TableHeadersRow();
        ImGuiListClipper clip;
        clip.Begin(int(count));
        while (clip.Step()) {
            for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                const auto row = filter[0] ? matches[i] : std::size_t(i);
                ImGui::PushID(i);
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextDisabled("%zu", row);
                for (auto c = begin; c < end; ++c) {
                    if (!ImGui::TableSetColumnIndex(int(c - begin) + 1)) {
                        continue;
                    }
                    const auto *cell = table.cell(row, c);
                    const auto text = cell ? display_value(*cell, language) : "—";
                    auto line = text;
                    std::ranges::replace(line, '\n', ' ');
                    std::ranges::replace(line, '\r', ' ');
                    ImGui::PushID(int(c));
                    ImGui::TextUnformatted(line.empty() ? "\"\"" : line.c_str());
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", text.c_str());
                    }
                    copy_value(text, language);
                    ImGui::PopID();
                }
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }

    void RecordInspection::draw(
        std::shared_ptr<const asset::SourceRecord> source, std::string_view language, const OpenAsset &open_asset) {
        if (record != source) {
            close();
            arrays.clear();
            array_failures.clear();
            record = std::move(source);
            filter[0] = 0;
            column_page = 1;
            structure = false;
            matches.clear();
            if (!record->configuration_field && !record->script_graph) {
                project_record();
            } else {
                fields.clear();
                regions.clear();
                ranges.clear();
                record_descriptions.value = std::monostate{};
            }
        }
        poll();
        if ((record->configuration_field || record->script_graph) && record->data) {
            if (ImGui::Checkbox(word("ui.DataPreview.structure_view", language).c_str(), &structure) && structure) {
                project_record();
            }
            if (!structure) {
                if (record->data_partial) {
                    ImGui::SameLine();
                    ui::detail(word("ui.DataPreview.partial", language).c_str());
                }
                if (const auto &graph = record->script_graph) {
                    if (ImGui::BeginChild("##bundle", {}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar)) {
                        std::vector<std::size_t> path{0};
                        graph_node(*graph,
                            graph->nodes.front(),
                            std::format("ScriptBundle  n0  ({} nodes)", graph->nodes.size()),
                            path,
                            language);
                    }
                    ImGui::EndChild();
                    return;
                }
                const auto &root = std::get<asset::DataValue::Object>(record->data->value);
                const auto &body = root.at(*record->configuration_field).data;
                if (const auto *table = std::get_if<std::shared_ptr<const asset::DataTable>>(&body.value)) {
                    draw_table(**table, language);
                } else {
                    if (ImGui::BeginChild("##bundle", {}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar)) {
                        const auto &entries = std::get<asset::DataValue::Array>(body.value);
                        ui::heading(std::format("ScriptBundle  ({})", entries.size()).c_str());
                        for (std::size_t i = 0; i < entries.size(); ++i) {
                            script_node(std::format("[{}]", i), entries[i], language);
                        }
                    }
                    ImGui::EndChild();
                }
                return;
            }
        }
        if (record->data_failure) {
            ImGui::TextWrapped("%s", localization::render(record->data_failure->message, language).c_str());
        } else if (record->data_partial || !record->data) {
            ui::detail(word("ui.DataPreview.partial", language).c_str());
        }
        const auto area = ImGui::GetContentRegionAvail();
        const auto origin = ImGui::GetCursorScreenPos();
        const auto unit = ImGui::GetFontSize();
        const auto divider = unit * 0.35F;
        if (area.x <= divider || area.y <= divider + unit * 2) {
            return;
        }
        const bool vertical = area.x < unit * 38.0F;
        auto &fraction = vertical ? row_fraction : column_fraction;
        const auto extent = (vertical ? area.y : area.x) - divider;
        const auto first = extent * fraction;
        if (ImGui::BeginChild("##original-fields",
                vertical ? ImVec2{area.x, first} : ImVec2{first, area.y},
                ImGuiChildFlags_Borders,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
            ui::heading(word("ui.DataPreview.parsed_fields", language).c_str());
            if (ImGui::BeginChild("##original-field-rows")) {
                draw_fields(language, open_asset);
            }
            ImGui::EndChild();
        }
        ImGui::EndChild();

        ImGui::SetCursorScreenPos(vertical ? ImVec2{origin.x, origin.y + first} : ImVec2{origin.x + first, origin.y});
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
            vertical ? ImVec2{origin.x, origin.y + first + divider} : ImVec2{origin.x + first + divider, origin.y});
        if (ImGui::BeginChild("##original-bytes",
                vertical ? ImVec2{area.x, extent - first} : ImVec2{extent - first, area.y},
                ImGuiChildFlags_Borders,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
            ui::heading(word("ui.DataPreview.raw_bytes", language).c_str());
            if (ImGui::BeginChild("##original-byte-rows", {}, 0, ImGuiWindowFlags_HorizontalScrollbar)) {
                draw_bytes(language);
            }
            ImGui::EndChild();
        }
        ImGui::EndChild();
    }
}
