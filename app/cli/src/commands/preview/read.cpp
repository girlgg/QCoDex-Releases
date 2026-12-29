#include <qcodex/application/preview.hpp>
#include <qcodex/asset/data.hpp>
#include <qcodex/asset/script_graph.hpp>
#include <format>
#include <qcodex/io/error.hpp>
#include "output.hpp"
#include <qcodex/localization/message.hpp>
#include "commands/preview/read.hpp"
#include <qcodex/cli/application.hpp>
#include <qcodex/preview/media_previewer.hpp>
#include <qcodex/sequences/library.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/preview/document.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <fstream>
#include <algorithm>
#include <array>
#include <charconv>
#include <map>
#include <ostream>
#include <ranges>
#include <variant>

namespace qcodex::cli {
    namespace {
        using Json = glz::generic_sorted_u64;
        struct WriteOptions : serialization::JsonWriteOptions {
            std::uint8_t indentation_width = 2;
            constexpr WriteOptions() {
                prettify = true;
            }
        };
        /// @brief 逐条编码真实覆盖行，保留整份 JSON 的校验及发布边界。
        bool encode_projection_report(const Json &report,
            const asset::GeometryCoverage &coverage,
            std::string &output,
            diagnostics::Failure &failure) {
            auto rows = coverage.units | std::views::transform([](const asset::GeometryUnit &unit) {
                Json row = {{"asset_id", unit.asset.asset_id},
                    {"source_revision", unit.asset.source_revision},
                    {"object", unit.object},
                    {"capability", unit.capability},
                    {"available", !unit.diagnostic},
                    {"lod", unit.lod ? Json(*unit.lod) : Json{}},
                    {"surface", unit.surface ? Json(*unit.surface) : Json{}},
                    {"material_slot", unit.material_slot ? Json(*unit.material_slot) : Json{}},
                    {"instance", unit.instance ? Json(*unit.instance) : Json{}},
                    {"mesh", unit.mesh ? Json(*unit.mesh) : Json{}}};
                if (unit.diagnostic) {
                    row["diagnostic"] = {{"code", unit.diagnostic->code},
                        {"message", localization::render(unit.diagnostic->message, "en")}};
                }
                return row;
            });
            // 排序后的根成员借用原报告，覆盖数组按需读取快照中的原始行。
            std::map<std::string_view, std::variant<const Json *, decltype(rows)>, std::less<>> fields;
            for (const auto &[key, value] : report.get_object()) {
                fields.emplace(key, &value);
            }
            fields.emplace("coverage", std::move(rows));
            return encode_json<WriteOptions{}>(fields, output, failure);
        }

        Json describe(const preview::PreviewerInfo &info) {
            const auto &d = info.descriptor;
            Json fields = Json::array_t{};
            for (const auto &f : info.settings.fields) {
                const auto type = f.type == preview::ParameterType::boolean ? "boolean"
                    : f.type == preview::ParameterType::integer             ? "integer"
                    : f.type == preview::ParameterType::string              ? "string"
                                                                            : "array";
                fields.get_array().push_back({{"key", f.key},
                    {"label", qcodex::localization::render(f.label, "en")},
                    {"group", qcodex::localization::render(f.group, "en")},
                    {"type", type},
                    {"minimum", f.minimum},
                    {"maximum", f.maximum},
                    {"default", f.default_value},
                    {"optional", f.optional}});
            }
            return {{"id", d.id},
                {"version", d.version},
                {"name", localization::render(d.name, "en")},
                {"description", qcodex::localization::render(d.description, "en")},
                {"input", {{"id", d.input_contract.id}, {"version", d.input_contract.version}}},
                {"view", {{"id", d.view_contract.id}, {"version", d.view_contract.version}}},
                {"view_id", d.view_id},
                {"settings", {{"schema_version", info.settings.version}, {"fields", std::move(fields)}}}};
        }
        /// @brief 汇报当前原始资产节点自己的盘面编码和直接子项。
        Json data_value_info(const asset::DataValue &value) {
            Json result = Json::object_t{};
            if (const auto &encoding = value.encoding) {
                result["width"] = encoding->size();
                result["encoding"] = encoding->format;
                if (encoding->offset) {
                    result["offset"] = *encoding->offset;
                }
                if (encoding->position) {
                    result["body_offset"] = encoding->position->offset;
                }
                std::string raw;
                constexpr std::string_view hex = "0123456789abcdef";
                for (const auto byte : std::span(encoding->bytes).first((std::min)(encoding->bytes.size(), 32uz))) {
                    raw += hex[byte >> 4];
                    raw += hex[byte & 15];
                }
                if (!raw.empty()) {
                    result["raw_prefix"] = std::move(raw);
                }
            }
            if (const auto &rule = value.read_rule) {
                result["read_rule"] = {{"count", rule->count}, {"stride", rule->stride}};
                if (rule->target) {
                    result["read_rule"]["target"] = rule->target->offset;
                }
            }
            if (value.diagnostic) {
                result["diagnostic"] = {{"code", value.diagnostic->code},
                    {"message", localization::render(value.diagnostic->message, "en")}};
            }
            std::visit([&](const auto &item) {
                using T = std::decay_t<decltype(item)>;
                if constexpr (std::is_arithmetic_v<T> || std::is_same_v<T, std::string>) {
                    result["value"] = item;
                } else if constexpr (std::is_same_v<T, asset::DataValue::Array>) {
                    result["elements"] = item.size();
                } else if constexpr (std::is_same_v<T, asset::DataValue::Object>) {
                    auto names = Json::array_t{};
                    for (const auto &field : item) {
                        names.emplace_back(field.name);
                    }
                    result["fields"] = std::move(names);
                } else if constexpr (std::is_same_v<T, std::shared_ptr<const asset::DataTable>>) {
                    if (item) {
                        result["kind"] = "table";
                        result["rows"] = item->rows;
                        auto names = Json::array_t{};
                        for (const auto &column : item->columns) {
                            names.emplace_back(column.name);
                        }
                        result["columns"] = std::move(names);
                    }
                } else if constexpr (std::is_same_v<T, asset::DataSymbol>) {
                    result["value"] = item.number;
                    result["label"] = item.name;
                } else if constexpr (std::is_same_v<T, asset::DataLocalLink>) {
                    result["local_target"] = item.index;
                    result["label"] = item.name;
                    if (item.native_value) {
                        result["value"] = *item.native_value;
                    }
                } else if constexpr (std::is_same_v<T, std::shared_ptr<const asset::AssetRef>>) {
                    if (item) {
                        result["asset_id"] = item->asset_id;
                        result["type_id"] = item->type_id;
                        result["native_key"] = item->native_key ? Json(*item->native_key) : Json{};
                    }
                }
            }, value.value);
            if (value.deferred_array) {
                result["elements"] = value.deferred_array->count;
            }
            return result;
        }

        /// @brief 每个路径段至多解一次对象引用，不递归构造共享子树。返回当前节点摘要。
        bool script_inspection(const asset::ScriptGraph &graph, std::string_view path, Json &out) {
            using S = asset::ScriptValue;
            const auto *value = &graph.nodes.front();
            while (!path.empty()) {
                path.remove_prefix(1);
                const auto slash = path.find('/');
                const auto part = path.substr(0, slash);
                path = slash == std::string_view::npos ? std::string_view{} : path.substr(slash);
                if (const auto *array = std::get_if<S::Array>(&value->value)) {
                    std::size_t index;
                    const auto end = part.data() + part.size();
                    const auto parsed = std::from_chars(part.data(), end, index);
                    if (parsed.ec != std::errc{} || parsed.ptr != end || index >= array->size()) {
                        return false;
                    }
                    value = &(*array)[index];
                } else if (const auto *fields = std::get_if<S::Object>(&value->value)) {
                    const auto field = std::ranges::find(*fields, part, &asset::ScriptField::name);
                    if (field == fields->end()) {
                        return false;
                    }
                    value = &field->data;
                } else {
                    return false;
                }
                if (const auto *ref = std::get_if<asset::ScriptReference>(&value->value)) {
                    if (ref->index >= graph.nodes.size()) {
                        return false;
                    }
                    value = &graph.nodes[ref->index];
                    if (path.empty()) {
                        out["node"] = ref->index;
                    }
                }
            }
            if (const auto *array = std::get_if<S::Array>(&value->value)) {
                out["elements"] = array->size();
            } else if (const auto *fields = std::get_if<S::Object>(&value->value)) {
                Json::array_t names;
                for (const auto &field : *fields) {
                    names.emplace_back(std::string(field.name));
                }
                out["fields"] = std::move(names);
            } else if (const auto *text = std::get_if<std::string>(&value->value); text && !io::valid_utf8(*text)) {
                std::string bytes;
                for (unsigned char byte : *text) {
                    bytes += std::format("{:02x}", byte);
                }
                out["rawBytesHex"] = std::move(bytes);
            } else {
                asset::DataValue scalar;
                std::visit([&](const auto &item) {
                    if constexpr (requires { scalar.value = item; }) {
                        scalar.value = item;
                    }
                }, value->value);
                out = data_value_info(scalar);
            }
            return true;
        }

        /// @brief 沿原始资产的字段名和零基元素序号定位节点。
        const asset::DataValue *data_node(const asset::DataValue &root,
            std::string_view path,
            std::vector<std::unique_ptr<asset::DataValue>> &loaded,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto *current = &root;
            while (!path.empty() && current) {
                path.remove_prefix(1);
                const auto slash = path.find('/');
                const auto segment = path.substr(0, slash);
                path = slash == std::string_view::npos ? std::string_view{} : path.substr(slash);
                if (const auto *object = std::get_if<asset::DataValue::Object>(&current->value)) {
                    const auto field = std::ranges::find(*object, segment, &asset::DataField::name);
                    current = field == object->end() ? nullptr : &field->data;
                } else {
                    std::size_t index;
                    const auto last = segment.data() + segment.size();
                    const auto parsed = std::from_chars(segment.data(), last, index);
                    if (parsed.ec != std::errc{} || parsed.ptr != last) {
                        return nullptr;
                    }
                    if (const auto &deferred = current->deferred_array) {
                        if (index >= deferred->count) {
                            return nullptr;
                        }
                        auto resolved = std::make_unique<asset::DataValue>();
                        if (!deferred->read(*resolved, failure, stop)) {
                            return nullptr;
                        }
                        current = resolved.get();
                        loaded.push_back(std::move(resolved));
                    }
                    if (const auto *table = std::get_if<std::shared_ptr<const asset::DataTable>>(&current->value)) {
                        if (!*table || path.empty()) {
                            return nullptr;
                        }
                        // 表格使用零基行号和提供方原始列名。由 cell 区分缺失单元和显式空值。
                        path.remove_prefix(1);
                        const auto end = path.find('/');
                        const auto name = path.substr(0, end);
                        path = end == std::string_view::npos ? std::string_view{} : path.substr(end);
                        const auto &columns = (*table)->columns;
                        const auto column = std::ranges::find(columns, name, &asset::DataColumn::name);
                        if (column == columns.end()) {
                            return nullptr;
                        }
                        current = (*table)->cell(index, static_cast<std::size_t>(column - columns.begin()));
                        continue;
                    }
                    const auto *array = std::get_if<asset::DataValue::Array>(&current->value);
                    current = array && index < array->size() ? &(*array)[index] : nullptr;
                }
            }
            return current;
        }

        bool report_snapshot(const preview::Snapshot &snapshot,
            const std::filesystem::path &path,
            Json &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            std::string_view data_path = {}) {
            constexpr std::array<std::string_view, 10> kinds = {"model",
                "scene",
                "image",
                "material",
                "animation",
                "audio",
                "record",
                "composition",
                "editor_scene",
                "geometry_projection"};
            Json result = {{"schema", "qcodex.preview-read/2"},
                {"display_name", snapshot.display_name},
                {"source_kind", kinds.at(snapshot.source.index())},
                {"previewer", snapshot.request.previewer_id},
                {"view", {{"id", snapshot.view_contract.id}, {"version", snapshot.view_contract.version}}},
                {"configuration",
                    {{"schema_version", snapshot.request.configuration.schema_version},
                        {"values", snapshot.request.configuration.values}}}};
            switch (preview::snapshot_status(snapshot)) {
            case preview::Status::partial:
                result["state"] = "partial";
                break;
            case preview::Status::unavailable:
                result["state"] = "unavailable";
                break;
            default:
                result["state"] = "ready";
                break;
            }
            if (const auto *scene = std::get_if<std::shared_ptr<const asset::SourceScene>>(&snapshot.source);
                scene && !(*scene)->scene.diagnostics.empty()) {
                Json diagnostic_rows = Json::array_t{};
                for (const auto &issue : (*scene)->scene.diagnostics) {
                    diagnostic_rows.get_array().push_back(
                        {{"code", issue.code}, {"message", localization::render(issue.message, "en")}});
                }
                result["diagnostics"] = std::move(diagnostic_rows);
            }
            if (const auto *source = std::get_if<std::shared_ptr<const asset::SourceMaterial>>(&snapshot.source);
                source && (*source)->material < (*source)->appearance.materials.size()) {
                const auto &adaptation = (*source)->appearance.materials[(*source)->material].adaptation;
                if (adaptation && adaptation->selected < adaptation->candidates.size()) {
                    const auto &support = adaptation->candidates[adaptation->selected].support;
                    if (support.checked) {
                        Json issues = Json::array_t{};
                        for (const auto &issue : support.issues) {
                            issues.get_array().push_back(
                                {{"severity", issue.severity == material::IssueSeverity::warning ? "warning" : "error"},
                                    {"stage", issue.stage},
                                    {"code", issue.code},
                                    {"behavior", issue.behavior},
                                    {"message", localization::render(issue.reason, "en")}});
                        }
                        result["material_support"] = {
                            {"level", std::string(material::support_level_name(support.level))},
                            {"issues", std::move(issues)}};
                    }
                }
            }
            if (!data_path.empty() && snapshot.view_id != "builtin.view.data") {
                operation_failure = {"unsupported_data_path", "Raw asset field lookup requires the data preview"};
                return false;
            }
            if (snapshot.view_id == "builtin.view.data") {
                const auto &record = *std::get<std::shared_ptr<const asset::SourceRecord>>(snapshot.source);
                const auto &value = record.data->value;
                if (record.data_body_range) {
                    const auto &range = *record.data_body_range;
                    result["body_range"] = {
                        {"begin", range.begin}, {"end", range.end}, {"walk_completed", range.walked}};
                }
                if (const auto *table = std::get_if<std::shared_ptr<const asset::DataTable>>(&value); table && *table) {
                    result["data"] = {
                        {"kind", "table"}, {"rows", (*table)->rows}, {"columns", (*table)->columns.size()}};
                } else if (const auto *object = std::get_if<asset::DataValue::Object>(&value)) {
                    result["data"] = {{"kind", "object"}, {"fields", object->size()}};
                    if (record.asset.identity.family_id == "fastfile") {
                        std::size_t members = 0, ranges = 0, views = 0, root_bytes = 0;
                        for (const auto &field : *object) {
                            const auto role = field.native_role();
                            switch (role) {
                            case asset::DataFieldRole::member:
                                ++members;
                                break;
                            case asset::DataFieldRole::byte_range:
                                ++ranges;
                                break;
                            case asset::DataFieldRole::view:
                            case asset::DataFieldRole::automatic:
                                ++views;
                                break;
                            }
                            const auto &encoding = field.data.encoding;
                            if (role != asset::DataFieldRole::view && encoding && encoding->offset) {
                                root_bytes = (std::max)(root_bytes, *encoding->offset + encoding->size());
                            }
                            if (field.data.state == asset::DataFieldState::boundary_stop && field.data.diagnostic) {
                                const auto &issue = *field.data.diagnostic;
                                result["native_read_stop"] = {
                                    {"code", issue.code}, {"message", localization::render(issue.message, "en")}};
                                if (encoding && encoding->position && encoding->position->body_coordinate) {
                                    result["native_read_stop"]["body_offset"] = encoding->position->offset;
                                }
                            }
                        }
                        auto &data = result["data"];
                        data["native_members"] = members;
                        data["byte_ranges"] = ranges;
                        data["related_views"] = views;
                        data["root_wire_bytes"] = root_bytes;
                    }
                } else {
                    result["data"] = {{"kind", "value"}};
                }
                constexpr std::string_view properties = "/Properties";
                if (const auto &graph = record.script_graph) {
                    result["data"]["script_graph"] = {{"nodes", graph->nodes.size()},
                        {"edges", graph->edges},
                        {"shared", graph->shared},
                        {"cycles", graph->cycles},
                        {"depth", graph->depth}};
                }
                if (record.script_graph && (data_path == properties || data_path.starts_with("/Properties/"))) {
                    Json inspected = Json::object_t{};
                    if (!script_inspection(*record.script_graph, data_path.substr(properties.size()), inspected)) {
                        operation_failure = {"missing_data_path", "The requested script property is not available"};
                        return false;
                    }
                    inspected["path"] = data_path;
                    result["data"]["inspection"] = std::move(inspected);
                } else if (!data_path.empty()) {
                    std::vector<std::unique_ptr<asset::DataValue>> loaded;
                    diagnostics::Failure field_failure;
                    const auto *node = data_node(*record.data, data_path, loaded, field_failure, stop);
                    if (!node) {
                        operation_failure = field_failure.code.empty()
                            ? diagnostics::Failure{"missing_data_path",
                                  "The requested raw asset field path is not available"}
                            : std::move(field_failure);
                        return false;
                    }
                    auto inspected = data_value_info(*node);
                    inspected["path"] = data_path;
                    result["data"]["inspection"] = std::move(inspected);
                }
                if (!record.dependencies.empty()) {
                    auto &bound = result["data"]["bound_references"];
                    bound = Json::array_t{};
                    for (const auto &ref : record.dependencies) {
                        bound.get_array().push_back({{"asset_id", ref.asset_id},
                            {"type_id", ref.type_id},
                            {"native_key", ref.native_key ? Json(*ref.native_key) : Json{}},
                            {"source_id", ref.source_id},
                            {"source_generation", ref.source_generation},
                            {"source_revision", ref.source_revision},
                            {"ordinal", ref.ordinal}});
                    }
                }
            }
            const auto *scene = std::visit([](const auto &source) -> const asset::SceneGeometry * {
                using Source = typename std::decay_t<decltype(source)>::element_type;
                if constexpr (std::is_same_v<Source, const asset::SourceScene> ||
                    std::is_same_v<Source, const asset::SourceGeometryPreview>) {
                    return &source->scene;
                } else {
                    return nullptr;
                }
            }, snapshot.source);
            if (snapshot.request.inspect_materials) {
                const auto *scene_source = std::get_if<std::shared_ptr<const asset::SourceScene>>(&snapshot.source);
                if (scene_source && (*scene_source)->appearance) {
                    auto rows = Json::array_t{};
                    for (const auto &slot : (*scene_source)->appearance->model_slots) {
                        if (const auto &source = slot.source) {
                            rows.push_back({{"slot", slot.slot},
                                {"material", slot.material ? Json(*slot.material) : Json{}},
                                {"table_asset", source->table_asset},
                                {"table_row", source->table_row},
                                {"original_slot", source->original_slot},
                                {"selector", source->selector},
                                {"selector_asset", source->selector_asset},
                                {"placement_asset", source->placement_asset},
                                {"scope_asset", source->scope_asset},
                                {"mesh_file_guid", source->mesh_file_guid},
                                {"mesh_export_guid", source->mesh_export_guid},
                                {"compiled_key", source->compiled_key}});
                        }
                    }
                    if (!rows.empty()) {
                        result["material_binding_sources"] = std::move(rows);
                    }
                }
            }
            const auto sky_blend_report = [](const asset::SceneSkyMaskBlend &blend) -> Json {
                return {{"color_asset", blend.color_ref.asset_id},
                    {"color_sha256", blend.color.source_sha256},
                    {"mask_asset", blend.mask_ref.asset_id},
                    {"mask_sha256", blend.mask.source_sha256},
                    {"position_width", Json::array_t{blend.position_width[0], blend.position_width[1]}}};
            };
            const auto sky_distortion_report = [](const asset::SceneSkyDistortion &distortion) -> Json {
                return {{"vectors_asset", distortion.vectors_ref.asset_id},
                    {"vectors_sha256", distortion.vectors.source_sha256},
                    {"blend_asset", distortion.blend_ref.asset_id},
                    {"blend_sha256", distortion.blend.source_sha256},
                    {"sampling",
                        Json::array_t{distortion.sampling[0],
                            distortion.sampling[1],
                            distortion.sampling[2],
                            distortion.sampling[3]}}};
            };
            if (scene && scene->sky) {
                const auto &sky = *scene->sky;
                result["sky"] = {{"state",
                                     sky.distortion                      ? "distortion_atlas_reference"
                                         : sky.mask_blend                ? "masked_blend_atlas"
                                         : sky.timeline.asset_id.empty() ? "material_atlas"
                                         : sky.intervals.empty()         ? "static_atlas_reference"
                                                                         : "sequence_atlas_reference"},
                    {"projection",
                        sky.projection == asset::SceneSkyProjection::packed_hemispheres ? "packed_hemispheres"
                                                                                        : "upper_hemisphere"},
                    {"collision_asset", sky.map_metadata.asset_id},
                    {"material_asset", sky.material.asset_id},
                    {"timeline_asset", sky.timeline.asset_id},
                    {"image_asset", sky.image_ref.asset_id},
                    {"image_sha256", sky.image.source_sha256},
                    {"sample", sky.sample},
                    {"samples", sky.intervals.size() + 1},
                    {"mip", sky.image.selected_mip.value_or(0)},
                    {"width", sky.image.width},
                    {"height", sky.image.height},
                    {"dxgi_format", sky.image.dxgi_format},
                    {"radiance_scale", double(sky.radiance_scale)}};
                if (sky.mask_blend) {
                    result["sky"]["mask_blend"] = sky_blend_report(*sky.mask_blend);
                }
                if (sky.distortion) {
                    result["sky"]["distortion"] = sky_distortion_report(*sky.distortion);
                }
            } else if (scene && scene->panorama_sky) {
                const auto &sky = *scene->panorama_sky;
                const auto vector4 = [](const std::array<float, 4> &v) {
                    return Json::array_t{v[0], v[1], v[2], v[3]};
                };
                result["sky"] = {{"state", "static_panorama_reference"},
                    {"profile_asset", sky.profile.asset_id},
                    {"gradient_asset", sky.images[0].asset_id},
                    {"gradient_uv", vector4(sky.gradient_uv)},
                    {"panorama_uv", vector4(sky.panorama_uv)},
                    {"solar_scattering", vector4(sky.solar_scattering)},
                    {"direction_luminance", vector4(sky.direction_luminance)},
                    {"preview_radiance_scale", sky.preview_radiance_scale},
                    {"panorama_asset", sky.images[1].asset_id},
                    {"mask_asset", sky.images[2].asset_id},
                    {"panorama_sha256", sky.textures[1].source_sha256},
                    {"width", sky.textures[1].width},
                    {"height", sky.textures[1].height},
                    {"mip", sky.textures[1].selected_mip.value_or(0)}};
            } else if (scene && scene->sky_issue) {
                result["sky"] = {{"state", "unavailable"},
                    {"code", scene->sky_issue->code},
                    {"message", localization::render(scene->sky_issue->message, "en")}};
            }
            if (scene && (!scene->sky_regions.empty() || scene->environment_overrides)) {
                auto atlases = Json::array_t{};
                for (const auto &atlas : scene->sky_alternatives) {
                    atlases.push_back({{"atlas", atlases.size() + 1},
                        {"material_asset", atlas.material.asset_id},
                        {"timeline_asset", atlas.timeline.asset_id},
                        {"image_asset", atlas.image_ref.asset_id},
                        {"image_sha256", atlas.image.source_sha256},
                        {"mip", atlas.image.selected_mip.value_or(0)},
                        {"samples", atlas.intervals.size() + 1}});
                    if (atlas.mask_blend) {
                        atlases.back()["mask_blend"] = sky_blend_report(*atlas.mask_blend);
                    }
                    if (atlas.distortion) {
                        atlases.back()["distortion"] = sky_distortion_report(*atlas.distortion);
                    }
                }
                auto regions = Json::array_t{};
                for (const auto &region : scene->sky_regions) {
                    auto groups = Json::array_t{};
                    for (const auto &source_group : region.groups) {
                        auto planes = Json::array_t{};
                        for (const auto &plane : source_group) {
                            planes.emplace_back(Json::array_t{plane[0], plane[1], plane[2], plane[3]});
                        }
                        groups.emplace_back(std::move(planes));
                    }
                    regions.push_back({{"row", region.row},
                        {"atlas", region.atlas ? Json(*region.atlas) : Json{}},
                        {"convex_groups", std::move(groups)}});
                }
                result["sky_regions"] = {{"alternatives", std::move(atlases)}, {"regions", std::move(regions)}};
            }
            if (scene && scene->environment_overrides) {
                const auto &overrides = *scene->environment_overrides;
                auto &states = result["environment_states"];
                states = Json::array_t{};
                for (std::size_t i = 0; i < overrides.sky_atlases.size(); ++i) {
                    Json state{{"state", i + 1}, {"collision_row", overrides.first_row + i}, {"sky_atlas", nullptr}};
                    if (overrides.sky_atlases[i]) {
                        state["sky_atlas"] = *overrides.sky_atlases[i];
                    }
                    states.get_array().push_back(std::move(state));
                }
            }
            if (scene && scene->water) {
                const auto &water = *scene->water;
                const auto height_tiles = std::ranges::count_if(water.tiles, [](const asset::SceneWaterTile &tile) {
                    return tile.height.has_value();
                });
                result["water"] = {{"state", height_tiles ? "height_coverage_reference" : "flat_coverage_reference"},
                    {"asset", water.source.asset_id},
                    {"tile_size", water.tile_size},
                    {"tiles", water.tiles.size()},
                    {"coverage_images", water.masks.size()},
                    {"height_tiles", height_tiles},
                    {"height_images", water.height_maps.size()}};
                Json::array_t coverage_code_images;
                for (std::uint32_t index = 0; index < water.masks.size(); ++index) {
                    const auto &mask = water.masks[index];
                    if (const auto red = mask.constant_red()) {
                        const auto tiles = std::ranges::count(water.tiles, index, &asset::SceneWaterTile::mask);
                        coverage_code_images.push_back({{"asset", mask.source.asset_id},
                            {"image_sha256", mask.image.source_sha256},
                            {"dxgi_format", mask.image.dxgi_format},
                            {"red_unorm8", unsigned(*red)},
                            {"tiles", tiles}});
                    }
                }
                if (!coverage_code_images.empty()) {
                    result["water"]["coverage_code_images"] = std::move(coverage_code_images);
                }
                if (height_tiles) {
                    result["water"]["height_uv"] = Json::array_t{water.height_uv[0], water.height_uv[1]};
                    auto &height_inputs = result["water"]["height_inputs"];
                    height_inputs = Json::array_t{};
                    for (const auto &height : water.height_maps) {
                        height_inputs.get_array().push_back({{"asset", height.source.asset_id},
                            {"width", height.image.width},
                            {"height", height.image.height},
                            {"layers", height.image.array_layers},
                            {"image_sha256", height.image.source_sha256}});
                    }
                }
                if (!water.flow_maps.empty()) {
                    auto inputs = Json::array_t{};
                    for (const auto &flow : water.flow_maps) {
                        const auto &image = flow.image;
                        inputs.push_back({{"asset", flow.source.asset_id},
                            {"extent", Json::array_t{image.width, image.height, image.array_layers}},
                            {"dxgi_format", image.dxgi_format},
                            {"image_sha256", image.source_sha256},
                            {"mip", *image.selected_mip},
                            {"bytes", image.native_payload().size()}});
                    }
                    auto tiles = Json::array_t{};
                    for (const auto &tile : water.tiles) {
                        if (tile.flow) {
                            tiles.push_back({{"origin", Json::array_t{tile.origin[0], tile.origin[1], tile.origin[2]}},
                                {"image", tile.flow->image},
                                {"layer", tile.flow->layer}});
                        }
                    }
                    const auto flow_tile_count = tiles.size();
                    result["water"]["flow"] = {
                        {"images", std::move(inputs)}, {"tiles", std::move(tiles)}, {"bound_tiles", flow_tile_count}};
                }
                if (water.flow_velocity_scale) {
                    result["water"]["flow"]["velocity_scale"] = *water.flow_velocity_scale;
                }
                auto depth_images = Json::array_t{};
                if (!water.depth_maps.empty()) {
                    for (const auto &texture : water.depth_maps) {
                        const auto &image = texture.image;
                        Json row{{"asset", texture.source.asset_id},
                            {"extent", Json::array_t{image.width, image.height, image.array_layers}},
                            {"dxgi_format", image.dxgi_format},
                            {"srgb", image.srgb},
                            {"image_sha256", image.source_sha256},
                            {"mip_count", image.mip_count},
                            {"retained_mips", image.native_mips().size()}};
                        if (const auto red = texture.constant_red()) {
                            row["red_unorm8"] = unsigned(*red);
                        }
                        depth_images.push_back(std::move(row));
                    }
                }
                const auto write_tile_depth =
                    [&](std::optional<asset::SceneWaterTileDepth> asset::SceneWaterTile::*member, const char *name) {
                    auto depth_tiles = Json::array_t{};
                    std::size_t bound_depth_tiles = 0, code_depth_tiles = 0;
                    for (const auto &tile : water.tiles) {
                        const auto &input = tile.*member;
                        if (!input) {
                            continue;
                        }
                        const auto &depth = *input;
                        Json row{{"origin", Json::array_t{tile.origin[0], tile.origin[1], tile.origin[2]}},
                            {"source", depth.code_image ? "code_image" : "tile_image"}};
                        if (depth.image) {
                            row["state"] = "bound";
                            row["image"] = *depth.image;
                            row["layer"] = depth.layer;
                            row["scale_bias"] = Json::array_t{depth.scale_bias[0], depth.scale_bias[1]};
                            ++bound_depth_tiles;
                            code_depth_tiles += depth.code_image;
                        } else if (depth.diagnostic) {
                            row["state"] = "unavailable";
                            row["diagnostic"] = {{"code", depth.diagnostic->code},
                                {"message", localization::render(depth.diagnostic->message, "en")}};
                        }
                        depth_tiles.push_back(std::move(row));
                    }
                    if (!depth_tiles.empty()) {
                        result["water"][name] = {{"declared_tiles", depth_tiles.size()},
                            {"bound_tiles", bound_depth_tiles},
                            {"code_image_tiles", code_depth_tiles},
                            {"images", depth_images},
                            {"tiles", std::move(depth_tiles)}};
                    }
                };
                write_tile_depth(&asset::SceneWaterTile::depth, "tile_depth");
                write_tile_depth(&asset::SceneWaterTile::wave_depth, "wave_tile_depth");
                write_tile_depth(&asset::SceneWaterTile::thin_film_depth, "thin_film_tile_depth");
                if (water.wave_shore) {
                    auto ranges = Json::array_t{};
                    std::size_t wave_tiles = 0;
                    for (const auto &tile : water.tiles) {
                        if (tile.wave_shore) {
                            ranges.push_back({{"origin", Json::array_t{tile.origin[0], tile.origin[1], tile.origin[2]}},
                                {"first", tile.wave_shore->first},
                                {"count", tile.wave_shore->count}});
                            wave_tiles += tile.wave_fade_distance.has_value();
                        }
                    }
                    const auto &distance = water.wave_shore->fade_distance;
                    result["water"]["wave_shoreline"] = {{"segments", water.wave_shore->segments.size()},
                        {"fade_distance", Json::array_t{distance[0], distance[1]}},
                        {"wave_tiles", wave_tiles},
                        {"tile_ranges", std::move(ranges)}};
                }
                if (water.optics) {
                    const auto &optics = *water.optics;
                    auto &report = result["water"]["optics"];
                    auto profiles = Json::array_t{};
                    auto masks = Json::array_t{};
                    auto tiles = Json::array_t{};
                    const auto rgb = [](asset::Vec3 value) {
                        return Json::array_t{value[0], value[1], value[2]};
                    };
                    for (const auto &profile : optics.profiles) {
                        Json row = {{"phase", profile.phase},
                            {"scattering", rgb(profile.scattering)},
                            {"absorption", rgb(profile.absorption)}};
                        if (profile.base_surface_layers) {
                            const auto &layers = *profile.base_surface_layers;
                            row["base_surface_layers"] = Json::array_t(layers.begin(), layers.end());
                        }
                        if (profile.base_surface_alpha_scale_bias) {
                            row["base_surface_alpha_scale_bias"] = *profile.base_surface_alpha_scale_bias;
                        }
                        if (profile.thin_film) {
                            const auto &film = *profile.thin_film;
                            const char *state = !film.enabled() ? "author_disabled"
                                : film.tile_depth_affine        ? "tile_depth_affine"
                                : !film.configuration           ? "configuration_unavailable"
                                : !film.texture                 ? "image_unavailable"
                                : film.code_image_selected      ? "code_image_bound"
                                                                : "bound";
                            auto &entry = row["thin_film"];
                            entry = {{"state", state},
                                {"scale_bias", Json::array_t{film.scale_bias[0], film.scale_bias[1]}},
                                {"world_frequency", film.world_frequency}};
                            if (film.configuration) {
                                entry["water_vis"] = film.configuration->asset_id;
                                entry["code_image_selected"] = film.code_image_selected;
                            }
                            if (film.texture) {
                                const auto &texture = optics.thin_film_masks[*film.texture];
                                entry["image"] = {{"asset", texture.source.asset_id},
                                    {"native_key", texture.source.native_key.value_or("")},
                                    {"image_sha256", texture.image.source_sha256},
                                    {"dxgi_format", texture.image.dxgi_format},
                                    {"extent", Json::array_t{texture.image.width, texture.image.height}},
                                    {"mip", *texture.image.selected_mip},
                                    {"retained_mips", texture.image.native_mips().size()}};
                            }
                        }
                        if (profile.surface_response) {
                            const auto &surface = *profile.surface_response;
                            row["surface_response"] = {{"color", rgb(surface.color)},
                                {"reflectance", surface.reflectance},
                                {"authored_texture_branch", surface.textured}};
                            if (surface.smoothness) {
                                const auto &curve = surface.smoothness->distance_curve;
                                row["surface_response"]["smoothness"] = {{"base", surface.smoothness->base},
                                    {"distance_curve", Json::array_t{curve[0], curve[1], curve[2], curve[3]}}};
                            }
                            if (surface.foam) {
                                const auto &foam = *surface.foam;
                                row["surface_response"]["foam"] = {{"constant_color", rgb(foam.constant_color)},
                                    {"constant_reflectance", foam.constant_reflectance},
                                    {"texture_row", foam.texture_row ? Json(*foam.texture_row) : Json(nullptr)}};
                                if (foam.vertex) {
                                    const auto &vertex = *foam.vertex;
                                    auto &vertex_foam_report = row["surface_response"]["foam"]["vertex"];
                                    vertex_foam_report = {{"wave_response_scale_bias",
                                                              Json::array_t{vertex.wave_response_scale_bias[0],
                                                                  vertex.wave_response_scale_bias[1]}},
                                        {"multiply_inverse_mask", vertex.multiply_inverse_mask},
                                        {"clamp_profile_response", vertex.clamp_profile_response}};
                                    if (vertex.crest_phase_widths) {
                                        vertex_foam_report["crest_phase_widths"] = Json::array_t{
                                            (*vertex.crest_phase_widths)[0], (*vertex.crest_phase_widths)[1]};
                                    }
                                    if (vertex.surface_smoothness) {
                                        vertex_foam_report["surface_smoothness"] = *vertex.surface_smoothness;
                                    }
                                }
                                if (foam.projected) {
                                    const auto &projected = *foam.projected;
                                    auto &projected_foam_report = row["surface_response"]["foam"]["projected"];
                                    projected_foam_report["state"] = !projected.world_frequency ? "author_disabled"
                                        : !projected.configuration ? "configuration_unavailable"
                                        : projected.texture        ? "bound"
                                        : projected.image_declared ? "image_unavailable"
                                                                   : "no_image_declared";
                                    if (projected.world_frequency) {
                                        projected_foam_report["world_frequency"] = *projected.world_frequency;
                                    }
                                    if (projected.configuration) {
                                        projected_foam_report["water_vis"] = projected.configuration->asset_id;
                                    }
                                    if (projected.texture) {
                                        const auto &image = optics.projected_foam_masks[*projected.texture];
                                        projected_foam_report["image"] = {{"asset", image.source.asset_id},
                                            {"native_key",
                                                image.source.native_key ? Json(*image.source.native_key) : Json{}},
                                            {"image_sha256", image.image.source_sha256},
                                            {"extent", Json::array_t{image.image.width, image.image.height}},
                                            {"dxgi_format", image.image.dxgi_format},
                                            {"retained_mips", image.image.native_mips().size()}};
                                    }
                                }
                                if (foam.local) {
                                    const auto &local = *foam.local;
                                    const auto pair = [](const asset::Vec2 &values) {
                                        return Json::array_t{values[0], values[1]};
                                    };
                                    auto &local_report = row["surface_response"]["foam"]["local"];
                                    local_report = {{"animation_enabled", local.animation_enabled},
                                        {"depth_coverage_scale_bias", pair(local.depth_coverage_scale_bias)},
                                        {"texture_coverage_scale_bias", pair(local.texture_coverage_scale_bias)}};
                                    if (local.detail_coverage_enabled.has_value()) {
                                        local_report["detail_coverage_enabled"] = *local.detail_coverage_enabled;
                                    }
                                    if (local.coverage_remap_width) {
                                        local_report["coverage_remap_width"] = *local.coverage_remap_width;
                                    }
                                    const auto image_report = [](const asset::SceneWaterLocalFoamImage &binding,
                                                                  const std::vector<asset::SceneWaterImage> &images,
                                                                  bool configured) {
                                        Json image = {{"state",
                                            !configured ? "configuration_unavailable"
                                                : binding.code_image_selected
                                                ? (binding.texture ? "code_image_bound" : "code_image_unavailable")
                                                : binding.texture  ? "bound"
                                                : binding.declared ? "image_unavailable"
                                                                   : "selection_unknown"}};
                                        if (binding.texture) {
                                            const auto &texture = images[*binding.texture];
                                            const auto &data = texture.image;
                                            image["asset"] = texture.source.asset_id;
                                            image["native_key"] =
                                                texture.source.native_key ? Json(*texture.source.native_key) : Json{};
                                            image["image_sha256"] = data.source_sha256;
                                            image["extent"] = Json::array_t{data.width, data.height};
                                            image["dxgi_format"] = data.dxgi_format;
                                            image["selected_mip"] = *data.selected_mip;
                                            image["declared_mips"] = data.mip_count;
                                            image["retained_mips"] = data.native_mips().size();
                                        }
                                        return image;
                                    };
                                    if (local.detail) {
                                        const auto &detail = *local.detail;
                                        auto &detail_report = local_report["detail"];
                                        detail_report = {{"uv_scale", pair(detail.uv_scale)},
                                            {"edge_width_power", pair(detail.edge_width_power)},
                                            {"coverage_scale", detail.coverage_scale},
                                            {"image",
                                                image_report(detail.image,
                                                    optics.local_foam_images,
                                                    detail.configuration.has_value())}};
                                        if (detail.configuration) {
                                            detail_report["water_vis"] = detail.configuration->asset_id;
                                        }
                                        if (detail.red_scale_bias_slope) {
                                            detail_report["red_scale_bias_slope"] = *detail.red_scale_bias_slope;
                                        }
                                    }
                                    if (local.motion) {
                                        const auto &motion = *local.motion;
                                        const bool configured = motion.configuration.has_value();
                                        local_report["motion"] = {
                                            {"mask_direction_frequency", pair(motion.mask_direction_frequency)},
                                            {"coordinate_offset_scale", motion.coordinate_offset_scale},
                                            {"direction_strength", motion.direction_strength},
                                            {"tile_flow_mix", motion.tile_flow_mix},
                                            {"phase_speed", motion.phase_speed},
                                            {"phase_period", motion.phase_period},
                                            {"phase_frequency", motion.phase_frequency},
                                            {"phase_variation_frequency", motion.phase_variation_frequency},
                                            {"mask_scale_bias", pair(motion.mask_scale_bias)},
                                            {"drive_scale_bias", pair(motion.drive_scale_bias)},
                                            {"animated_mask",
                                                image_report(
                                                    motion.animated_mask, optics.projected_foam_masks, configured)},
                                            {"direction",
                                                image_report(motion.direction, optics.local_foam_images, configured)}};
                                        if (motion.configuration) {
                                            local_report["motion"]["water_vis"] = motion.configuration->asset_id;
                                        }
                                    } else if (local.animation_enabled) {
                                        local_report["state"] = "invalid_motion_parameters";
                                    }
                                }
                            }
                            if (surface.color_configuration) {
                                row["surface_response"]["color_configuration"] = surface.color_configuration->asset_id;
                            }
                            if (surface.color_texture) {
                                const auto &texture = optics.surface_colors[*surface.color_texture];
                                row["surface_response"]["color_texture"] = {{"asset", texture.source.asset_id},
                                    {"image_sha256", texture.image.source_sha256},
                                    {"extent", Json::array_t{texture.image.width, texture.image.height}},
                                    {"mip", *texture.image.selected_mip},
                                    {"dxgi_format", texture.image.dxgi_format},
                                    {"reflectance_scale_bias",
                                        Json::array_t{surface.texture_reflectance[0], surface.texture_reflectance[1]}}};
                            }
                        }
                        if (profile.waves) {
                            auto waves = Json::array_t{};
                            for (const auto &wave : *profile.waves) {
                                waves.push_back({{"wave_number", wave.wave_number},
                                    {"amplitude", wave.amplitude},
                                    {"angular_speed", wave.angular_speed},
                                    {"horizontal_strength", wave.horizontal_strength},
                                    {"direction", Json::array_t{wave.direction[0], wave.direction[1]}},
                                    {"phase", wave.phase}});
                            }
                            row["waves"] = std::move(waves);
                        }
                        if (profile.wave_response) {
                            const auto &response = *profile.wave_response;
                            row["wave_response"] = {
                                {"distance", Json::array_t{response.distance[0], response.distance[1]}},
                                {"vertical_depth_scale", response.vertical_depth_scale},
                                {"multiply_inverse_mask", response.multiply_inverse_mask}};
                        }
                        if (profile.moving_normal) {
                            const auto &normal = *profile.moving_normal;
                            row["moving_normal"] = {{"water_vis", normal.configuration.asset_id},
                                {"state",
                                    normal.texture              ? "bound"
                                        : normal.image_declared ? "image_unavailable"
                                                                : "no_image_declared"},
                                {"frequency", normal.world_frequency},
                                {"speed_multiplier", normal.speed_multiplier},
                                {"uv_scale", Json::array_t{normal.uv_scale[0], normal.uv_scale[1]}},
                                {"velocity_scale_bias",
                                    Json::array_t{normal.velocity_scale_bias[0], normal.velocity_scale_bias[1]}},
                                {"cell_frequency", normal.cell_frequency},
                                {"cell_uv_scale", normal.cell_uv_scale},
                                {"flow_mip_floor", normal.flow_mip_floor}};
                            if (normal.texture) {
                                const auto &texture = optics.moving_normals[*normal.texture];
                                row["moving_normal"]["image"] = {{"asset", texture.source.asset_id},
                                    {"image_sha256", texture.image.source_sha256},
                                    {"dxgi_format", texture.image.dxgi_format},
                                    {"extent", Json::array_t{texture.image.width, texture.image.height}},
                                    {"selected_mip", texture.image.selected_mip.value()},
                                    {"declared_mips", texture.image.mip_count},
                                    {"retained_mips", texture.image.native_mips().size()},
                                    {"slope_scale", normal.slope_scale}};
                            }
                        }
                        profiles.push_back(std::move(row));
                    }
                    for (const auto &mask : optics.masks) {
                        const auto &image = mask.image;
                        masks.push_back({{"asset", mask.source.asset_id},
                            {"image_sha256", image.source_sha256},
                            {"dxgi_format", image.dxgi_format},
                            {"extent", Json::array_t{image.width, image.height, image.array_layers}},
                            {"mip", *image.selected_mip},
                            {"mip_count", image.mip_count},
                            {"bytes", image.native_payload().size()}});
                    }
                    for (const auto &tile : water.tiles) {
                        if (tile.optical_layers.empty()) {
                            continue;
                        }
                        auto layers = Json::array_t{};
                        for (const auto &layer : tile.optical_layers) {
                            layers.push_back(
                                {{"profile", layer.profile}, {"mask", layer.mask}, {"mask_layer", layer.layer}});
                        }
                        Json row = {{"origin", rgb(tile.origin)}, {"layers", std::move(layers)}};
                        if (tile.wave_fade_distance) {
                            const auto &fade = *tile.wave_fade_distance;
                            row["wave_fade_distance"] = Json::array_t{fade[0], fade[1]};
                        }
                        tiles.push_back(std::move(row));
                    }
                    report = {{"state", "static_layered_transmission_reference"},
                        {"asset", optics.source.asset_id},
                        {"mask_uv", Json::array_t{optics.mask_uv[0], optics.mask_uv[1]}},
                        {"profiles", std::move(profiles)},
                        {"masks", std::move(masks)},
                        {"tiles", std::move(tiles)}};
                    if (optics.center_half_smoothness_scale) {
                        report["center_half_smoothness_scale"] = *optics.center_half_smoothness_scale;
                    }
                    if (const auto &shadow = optics.static_sun_depth) {
                        Json::array_t projection;
                        for (const auto &row : shadow->projection) {
                            projection.emplace_back(Json::array_t{row[0], row[1], row[2], row[3]});
                        }
                        Json::array_t streaming_sources;
                        for (const auto &source : shadow->streaming_sources) {
                            streaming_sources.emplace_back(Json{{"asset", source.asset_id},
                                {"generation", source.source_generation},
                                {"revision", source.source_revision}});
                        }
                        report["static_sun_depth"] = {{"asset", shadow->source.asset_id},
                            {"extent", shadow->extent},
                            {"tile_extent", shadow->tile_extent},
                            {"nodes", shadow->nodes.size()},
                            {"streamed_roots", shadow->streamed_roots},
                            {"streaming_sources", std::move(streaming_sources)},
                            {"projection", std::move(projection)}};
                    }
                    if (optics.hg_phase) {
                        const auto &phase = *optics.hg_phase;
                        report["hg_phase"] = {{"asset", phase.source.asset_id},
                            {"image_sha256", phase.image.source_sha256},
                            {"dxgi_format", phase.image.dxgi_format},
                            {"extent", Json::array_t{phase.image.width, phase.image.height, phase.image.depth}},
                            {"mip", *phase.image.selected_mip}};
                    }
                    if (optics.uses_local_foam_phase()) {
                        Json phase_input{{"state", "unavailable"}};
                        if (optics.local_foam_phase) {
                            const auto &phase = *optics.local_foam_phase;
                            phase_input = {{"state", "bound"},
                                {"asset", phase.source.asset_id},
                                {"image_sha256", phase.image.source_sha256},
                                {"dxgi_format", phase.image.dxgi_format},
                                {"extent", Json::array_t{phase.image.width, phase.image.height}},
                                {"mip", *phase.image.selected_mip}};
                        }
                        report["local_foam_phase"] = std::move(phase_input);
                    }
                    if (optics.environment_brdf) {
                        const auto &table = *optics.environment_brdf;
                        report["environment_brdf"] = {{"asset", table.source.asset_id},
                            {"image_sha256", table.image.source_sha256},
                            {"dxgi_format", table.image.dxgi_format},
                            {"extent", Json::array_t{table.image.width, table.image.height}},
                            {"mip", *table.image.selected_mip}};
                    }
                    if (optics.thin_film_lut) {
                        const auto &table = *optics.thin_film_lut;
                        report["thin_film_lut"] = {{"asset", table.source.asset_id},
                            {"native_key", table.source.native_key.value_or("")},
                            {"image_sha256", table.image.source_sha256},
                            {"dxgi_format", table.image.dxgi_format},
                            {"extent", Json::array_t{table.image.width, table.image.height}},
                            {"mip", *table.image.selected_mip}};
                    }
                    if (optics.base_surface) {
                        const auto &base = *optics.base_surface;
                        auto &base_report = report["base_surface"];
                        base_report = {{"state",
                            base.declared                  ? "unavailable"
                                : base.code_image_selected ? "code_image_unavailable"
                                                           : "no_world_image"}};
                        if (base.texture) {
                            const auto &texture = *base.texture;
                            const auto &image = texture.image;
                            base_report = {{"state", base.code_image_selected ? "code_image_bound" : "bound"},
                                {"asset", texture.source.asset_id},
                                {"native_key", texture.source.native_key.value_or("")},
                                {"image_sha256", image.source_sha256},
                                {"dxgi_format", image.dxgi_format},
                                {"srgb", image.srgb},
                                {"extent", Json::array_t{image.width, image.height, image.array_layers}},
                                {"mip", *image.selected_mip}};
                            if (base.code_image_selected) {
                                const auto &rgba = image.native_payload();
                                base_report["code_image_rgba8"] = Json::array_t(rgba.begin(), rgba.end());
                            }
                        } else if (base.diagnostic) {
                            base_report["diagnostic"] = {{"code", base.diagnostic->code},
                                {"message", localization::render(base.diagnostic->message, "en")}};
                        }
                    }
                }
            }
            const auto directional_light_json = [](const asset::SceneDirectionalLight &light) {
                Json entry{{"state", "static_directional_reference"},
                    {"asset", light.source.asset_id},
                    {"record_ids", Json::array_t{}},
                    {"direction", Json::array_t{light.direction[0], light.direction[1], light.direction[2]}},
                    {"linear_rgb", Json::array_t{light.linear_rgb[0], light.linear_rgb[1], light.linear_rgb[2]}},
                    {"intensity", light.intensity},
                    {"preview_radiance_scale", light.preview_radiance_scale},

                    {"author_enabled",
                        light.intensity > 0.0f && std::ranges::any_of(light.linear_rgb, [](float channel) {
                    return channel > 0.0f;
                })}};
                if (light.disk) {
                    entry["disk"] = Json{{"angular_radius_radians", light.disk->angular_radius},
                        {"specular_scale", light.disk->specular_scale}};
                }
                for (const auto id : light.record_ids) {
                    entry["record_ids"].get_array().push_back(id);
                }
                return entry;
            };
            if (scene && scene->directional_lighting) {
                const auto &selection = *scene->directional_lighting;
                auto &entry = result["lighting"];
                entry = selection.rows.front().light ? directional_light_json(*selection.rows.front().light)
                                                     : Json::object_t{};
                entry["state"] = "environment_row_directional_reference";
                entry["collision_asset"] = selection.collision.asset_id;
                auto &rows = entry["rows"];
                rows = Json::array_t{};
                for (std::size_t i = 0; i < selection.rows.size(); ++i) {
                    const auto &row = selection.rows[i];
                    Json value{{"row", i},
                        {"selector", row.selector},
                        {"sun_angular_diameter_degrees",
                            row.sun_angular_diameter_degrees ? Json(*row.sun_angular_diameter_degrees) : Json(nullptr)},
                        {"water_sun_smoothness_scale",
                            row.water_sun_smoothness_scale ? Json(*row.water_sun_smoothness_scale) : Json(nullptr)},
                        {"state",
                            row.light          ? "bound"
                                : row.selector ? "unbound"
                                               : "author_disabled"}};
                    if (row.light) {
                        value["light"] = directional_light_json(*row.light);
                    }
                    rows.get_array().push_back(std::move(value));
                }
            } else if (scene && scene->directional_light) {
                result["lighting"] = directional_light_json(*scene->directional_light);
            }
            if (scene && scene->local_lighting) {
                const auto &lighting = *scene->local_lighting;
                auto &entry = result["local_lighting"];
                const bool has_soft_distance = std::ranges::any_of(lighting.spot_lights, [](const auto &light) {
                    return light.soft_distance.has_value();
                });
                entry = {{"state",
                             has_soft_distance || !lighting.point_lights.empty() || lighting.area
                                 ? "static_local_light_reference"
                                 : "static_analytic_spot_reference"},
                    {"asset", lighting.source.asset_id},
                    {"spot_lights", Json::array_t{}}};
                for (const auto &light : lighting.spot_lights) {
                    Json row{{"id", light.record_id},
                        {"position", Json::array_t{light.position[0], light.position[1], light.position[2]}},
                        {"direction", Json::array_t{light.direction[0], light.direction[1], light.direction[2]}},
                        {"segment", Json::array_t{light.segment[0], light.segment[1], light.segment[2]}},
                        {"linear_rgb", Json::array_t{light.linear_rgb[0], light.linear_rgb[1], light.linear_rgb[2]}},
                        {"intensity", light.intensity},
                        {"radius", light.radius},
                        {"fade_fraction", light.fade_fraction},
                        {"cone_axis_offset", light.cone_axis_offset},
                        {"cone_scale", light.cone_scale},
                        {"cone_bias", light.cone_bias}};
                    if (light.soft_distance) {
                        const auto &distance = *light.soft_distance;
                        row["soft_distance"] = Json{{"width", distance.width},
                            {"center", Json::array_t{distance.center[0], distance.center[1], distance.center[2]}},
                            {"half_extent",
                                Json::array_t{
                                    distance.half_extent[0], distance.half_extent[1], distance.half_extent[2]}},
                            {"state_index", distance.state_index},
                            {"enabled", distance.enabled},
                            {"radial_cone", distance.radial_cone},
                            {"shadow_near", distance.shadow_near},
                            {"shadow_up",
                                Json::array_t{distance.shadow_up[0], distance.shadow_up[1], distance.shadow_up[2]}},
                            {"shadow_filter", distance.shadow_filter},
                            {"shadow_bias", distance.shadow_bias},
                            {"wide_filter", distance.wide_filter},
                            {"near_offset", distance.near_offset},
                            {"radiance_scale", distance.radiance_scale},
                            {"camera_fade_start", distance.camera_fade_start},
                            {"camera_fade_length", distance.camera_fade_length}};
                    }
                    if (light.camera_window) {
                        const auto &window = *light.camera_window;
                        row["camera_distance_window"] = {
                            {"fade_in", Json::array_t{window.fade_in_start, window.fade_in_end}},
                            {"fade_out", Json::array_t{window.fade_out_start, window.fade_out_end}},
                            {"reverse_fade_out", window.reverse_fade_out}};
                    }
                    if (light.finite_segment) {
                        const auto &emitter = *light.finite_segment;
                        row["finite_segment"] = {{"width", emitter.width},
                            {"near_offset", emitter.near_offset},
                            {"radiance_scale", emitter.radiance_scale}};
                    }
                    entry["spot_lights"].get_array().push_back(std::move(row));
                }
                if (!lighting.point_lights.empty()) {
                    auto &points = entry["point_lights"];
                    points = Json::array_t{};
                    for (const auto &point : lighting.point_lights) {
                        Json row{{"asset", point.source.asset_id},
                            {"source_offset", point.source_offset},
                            {"position", Json::array_t{point.position[0], point.position[1], point.position[2]}},
                            {"linear_rgb",
                                Json::array_t{point.linear_rgb[0], point.linear_rgb[1], point.linear_rgb[2]}},
                            {"intensity_candelas", point.intensity},
                            {"radius", point.radius},
                            {"preview_radiance_scale", point.preview_radiance_scale}};
                        if (point.cone) {
                            const auto &cone = *point.cone;
                            row["cone"] = Json{
                                {"direction", Json::array_t{cone.direction[0], cone.direction[1], cone.direction[2]}},
                                {"scale", cone.scale},
                                {"bias", cone.bias}};
                        }
                        if (point.profile) {
                            const auto &binding = *point.profile;
                            const auto &profile = lighting.profiles[binding.layer];
                            row["profile"] = Json{{"asset", profile.source.asset_id},
                                {"mip_sha256", profile.image.source_sha256},
                                {"layer", binding.layer}};
                        }
                        points.get_array().push_back(std::move(row));
                    }
                }
                if (const auto &area = lighting.area) {
                    const auto vector = [](const asset::Vec3 &value) {
                        return Json::array_t{value[0], value[1], value[2]};
                    };
                    auto &lights = entry["area_spot_lights"];
                    lights = Json::array_t{};
                    for (const auto &light : area->spot_lights) {
                        lights.get_array().push_back(Json{{"asset", light.source.asset_id},
                            {"source_offset", light.source_offset},
                            {"position", vector(light.position)},
                            {"half_tangent", vector(light.half_tangent)},
                            {"half_bitangent", vector(light.half_bitangent)},
                            {"cone_origin", vector(light.cone_origin)},
                            {"cone_direction", vector(light.cone.direction)},
                            {"cone_scale", light.cone.scale},
                            {"cone_bias", light.cone.bias},
                            {"diffuse", light.diffuse},
                            {"specular", light.specular},
                            {"linear_rgb", vector(light.linear_rgb)},
                            {"radiance", light.radiance},
                            {"radius", light.radius},
                            {"preview_radiance_scale", light.preview_radiance_scale}});
                    }
                    auto &rectangles = entry["rectangular_lights"];
                    rectangles = Json::array_t{};
                    for (const auto &light : area->rectangular_lights) {
                        rectangles.get_array().push_back(Json{{"asset", light.source.asset_id},
                            {"source_offset", light.source_offset},
                            {"position", vector(light.position)},
                            {"half_tangent", vector(light.half_tangent)},
                            {"half_bitangent", vector(light.half_bitangent)},
                            {"diffuse", light.diffuse},
                            {"specular", light.specular},
                            {"linear_rgb", vector(light.linear_rgb)},
                            {"radiance", light.radiance},
                            {"radius", light.radius},
                            {"preview_radiance_scale", light.preview_radiance_scale}});
                    }
                }
            }
            const auto describe_lighting_image = [](const asset::ImageData &image) {
                return Json{{"sha256", image.source_sha256},
                    {"dxgi_format", image.dxgi_format},
                    {"bytes", image.native_payload().size()},
                    {"extent", Json::array_t{image.width, image.height, image.depth}}};
            };
            if (scene && !scene->baked_lighting.empty()) {
                const auto describe_volume = [&](const auto &baked) -> Json {
                    return {{"zone_asset", baked.zone.asset_id},
                        {"partition", baked.partition},
                        {"sample_count", baked.sample_count},
                        {"band_encoding", "explicit_quadratic"},
                        {"moment_weight",
                            baked.moment_weight == asset::SceneBakedMomentWeight::rgb_sum ? "rgb_sum" : "luminance"},
                        {"static_samples",
                            std::ranges::count_if(baked.samples,
                                [](const auto &sample) {
                        return sample.has_value();
                    })},
                        {"model_placements", baked.placements.size()},
                        {"lighting", describe_lighting_image(baked.lighting)},
                        {"high_bands", describe_lighting_image(baked.high_bands)}};
                };
                auto summary = describe_volume(scene->baked_lighting.front());
                summary["state"] = "resident_volume_source";
                Json::array_t partitions;
                for (const auto &volume : scene->baked_lighting) {
                    partitions.push_back(describe_volume(volume));
                }
                summary["partitions"] = std::move(partitions);
                result["baked_lighting"] = std::move(summary);
            }
            if (scene && !scene->surface_lightmaps.empty()) {
                const auto describe_atlas = [&](const auto &lightmap) -> Json {
                    return {{"zone_asset", lightmap.zone.asset_id},
                        {"partition", lightmap.partition},
                        {"layer", lightmap.layer},
                        {"mesh_receivers", lightmap.receivers.size()},
                        {"weight", describe_lighting_image(lightmap.weight)},
                        {"lighting", describe_lighting_image(lightmap.lighting)},
                        {"direction", describe_lighting_image(lightmap.direction)}};
                };
                auto summary = describe_atlas(scene->surface_lightmaps.front());
                summary["state"] = "resident_surface_lightmap";
                Json::array_t atlases;
                std::size_t receivers = 0;
                for (const auto &lightmap : scene->surface_lightmaps) {
                    atlases.push_back(describe_atlas(lightmap));
                    receivers += lightmap.receivers.size();
                }
                summary["atlases"] = std::move(atlases);
                summary["mesh_receivers"] = receivers;
                result["surface_lightmap"] = std::move(summary);
            }
            if (scene && !scene->decals.empty()) {
                const auto describe_partition = [](const asset::SceneDecals &decals) {
                    Json entry = {{"state", "static_opaque_projection_reference"},
                        {"zone_asset", decals.zone.asset_id},
                        {"partition", decals.partition},
                        {"source_count", decals.source_count},
                        {"projections", Json::array_t{}},
                        {"inputs", Json::array_t{}},
                        {"textures", Json::array_t{}}};
                    const auto floats = [](const auto &values) {
                        return Json::array_t(values.begin(), values.end());
                    };
                    const auto matrix = [&](const auto &rows) {
                        Json::array_t value;
                        for (const auto &row : rows) {
                            value.emplace_back(floats(row));
                        }
                        return value;
                    };
                    for (const auto &volume : decals.volumes) {
                        entry["projections"].get_array().push_back({{"index", volume.record_index},
                            {"images", volume.images},
                            {"projection_rows", matrix(volume.projection_rows)},
                            {"facing", floats(volume.facing)},
                            {"surface_uv", matrix(volume.surface_uv)},
                            {"mask_uv", matrix(volume.mask_uv)},
                            {"edge_fade", floats(volume.edge_fade)},
                            {"mask_range", floats(volume.mask_range)},
                            {"center", floats(volume.center)},
                            {"plane_radius", volume.plane_radius},
                            {"opacity", volume.opacity},
                            {"distance_scale", volume.distance_scale},
                            {"distance_class", volume.distance_class},
                            {"additive_normal", volume.normal_mode != asset::SceneDecalNormalMode::interpolate},
                            {"normal_mode", static_cast<std::uint8_t>(volume.normal_mode)}});
                    }
                    for (const auto &images : decals.images) {
                        Json input = {{"material_binding", images.material_binding.asset_id},
                            {"material", images.material.asset_id},
                            {"mask", images.mask.asset_id},
                            {"color_image", images.color_image.asset_id},
                            {"coverage_image", images.coverage_image.asset_id},
                            {"modulation_image", images.modulation_image.asset_id},
                            {"mask_image", images.mask_image.asset_id},
                            {"mask_reuses_coverage", images.mask_origin == asset::SceneDecalMaskOrigin::coverage},
                            {"mask_uses_code_image", images.mask_origin == asset::SceneDecalMaskOrigin::code_image},
                            {"projected_normal_image", images.surface_image.asset_id},
                            {"projected_normal_strength", images.projected_normal_strength},
                            {"modulation_color", floats(images.modulation_color)}};
                        if (images.projected_reflectance_range) {
                            input["projected_reflectance_range"] = floats(*images.projected_reflectance_range);
                        }
                        if (images.projected_gloss_range) {
                            input["projected_gloss_range"] = floats(*images.projected_gloss_range);
                        }
                        entry["inputs"].get_array().push_back(std::move(input));
                    }
                    for (const auto &texture : decals.textures) {
                        const auto &image = *texture.image;
                        entry["textures"].get_array().push_back({{"asset", texture.source.asset_id},
                            {"image_sha256", image.source_sha256},
                            {"dxgi_format", image.dxgi_format},
                            {"extent", Json::array_t{image.width, image.height}},
                            {"selected_mip", *image.selected_mip},
                            {"mip_count", image.mip_count},
                            {"bytes", image.native_payload().size()}});
                    }
                    return entry;
                };
                if (scene->decals.size() == 1) {
                    result["decals"] = describe_partition(scene->decals.front());
                } else {
                    Json::array_t partitions;
                    std::uint64_t declared = 0, projected = 0;
                    for (const auto &partition : scene->decals) {
                        partitions.push_back(describe_partition(partition));
                        declared += partition.source_count;
                        projected += partition.volumes.size();
                    }
                    result["decals"] = {{"state", "static_opaque_projection_reference"},
                        {"source_count", declared},
                        {"bound_projection_count", projected},
                        {"partitions", std::move(partitions)}};
                }
            }
            if (scene && scene->virtual_texture) {
                const auto &textures = *scene->virtual_texture;
                Json::array_t sets;
                for (const auto &set : textures.sets) {
                    std::size_t resident = 0, streamed = 0, decoded_streams = 0, empty = 0;
                    Json::array_t layers, stream_pages;
                    for (std::size_t row = 0; row < set.pages.size(); ++row) {
                        const auto &pair = set.pages[row];
                        for (std::size_t slot = 0; slot < pair.size(); ++slot) {
                            const auto &page = pair[slot];
                            if (page.stream_key) {
                                ++streamed;
                                decoded_streams += !page.decoded_layers.empty();
                                std::uint64_t minimum_decoded_bytes = 0;
                                Json::array_t stream_layers;
                                for (std::size_t index = 0; index < page.stream_layers.size(); ++index) {
                                    if (const auto &layer = page.stream_layers[index]) {
                                        minimum_decoded_bytes = (std::max)(minimum_decoded_bytes, layer->end());
                                        Json layer_report = {{"layer", index},
                                            {"width", layer->width},
                                            {"height", layer->height},
                                            {"dxgi_format", layer->dxgi_format},
                                            {"byte_offset", layer->byte_offset},
                                            {"storage_bytes", layer->storage_bytes},
                                            {"encoded_bytes", layer->encoded_bytes}};
                                        if (!page.decoded_layers.empty()) {
                                            const auto &image = *page.decoded_layers[index];
                                            layer_report["source"] = image.source;
                                            layer_report["sha256"] = image.source_sha256;
                                        }
                                        stream_layers.push_back(std::move(layer_report));
                                    }
                                }
                                Json page_report = {{"row", row},
                                    {"slot", slot},
                                    {"stream_key", std::format("0x{:016x}", page.stream_key)},
                                    {"layer_count", page.stream_layers.size()},
                                    {"minimum_decoded_bytes", minimum_decoded_bytes},
                                    {"layers", std::move(stream_layers)},
                                    {"state",
                                        !page.decoded_layers.empty() ? "decoded"
                                            : page.stream_diagnostic ? "unavailable"
                                                                     : "not_requested"}};
                                if (const auto &failure = page.stream_diagnostic) {
                                    page_report["diagnostic"] = {{"code", failure->code},
                                        {"message", localization::render(failure->message, "en")}};
                                }
                                stream_pages.push_back(std::move(page_report));
                                continue;
                            }
                            resident += !page.decoded_layers.empty();
                            empty += page.decoded_layers.empty();
                            for (std::size_t index = 0; index < page.decoded_layers.size(); ++index) {
                                const auto &layer = page.decoded_layers[index];
                                if (layer) {
                                    layers.push_back({{"row", row},
                                        {"slot", slot},
                                        {"layer", index},
                                        {"width", layer->width},
                                        {"height", layer->height},
                                        {"dxgi_format", layer->dxgi_format},
                                        {"bytes", layer->native_payload().size()},
                                        {"sha256", layer->source_sha256}});
                                }
                            }
                        }
                    }
                    sets.push_back({{"selector", Json::array_t{set.selector[0], set.selector[1]}},
                        {"rows", set.pages.size()},
                        {"resident", resident},
                        {"streamed", streamed},
                        {"decoded_streams", decoded_streams},
                        {"empty", empty},
                        {"resident_layers", std::move(layers)},
                        {"stream_pages", std::move(stream_pages)}});
                }
                result["virtual_texture"] = {{"source_asset", textures.source.asset_id},
                    {"minimum", Json::array_t{textures.minimum[0], textures.minimum[1]}},
                    {"extent", Json::array_t{textures.extent[0], textures.extent[1]}},
                    {"sets", std::move(sets)}};
            }
            if (scene && scene->terrain_texture_bindings) {
                const auto &terrain = *scene->terrain_texture_bindings;
                const auto describe_rows = [](const auto &rows) {
                    Json::array_t bindings;
                    for (const auto &row : rows) {
                        Json::array_t slots;
                        for (const auto &slot : row) {
                            slots.push_back(slot ? Json(*slot) : Json{});
                        }
                        bindings.push_back(std::move(slots));
                    }
                    return bindings;
                };
                Json::array_t images;
                for (std::size_t i = 0; i < terrain.images.size(); ++i) {
                    if (const auto &image = terrain.images[i]) {
                        images.push_back({{"slot", i},
                            {"asset_id", image->asset_id},
                            {"native_key", image->native_key ? Json(*image->native_key) : Json{}}});
                    }
                }
                result["terrain_texture_bindings"] = {{"source_asset", terrain.source.asset_id},
                    {"enabled", terrain.enabled},
                    {"image_count", terrain.images.size()},
                    {"bound_images", std::move(images)},
                    {"layer_image_slots", describe_rows(terrain.layers)},
                    {"procedural_decal_image_slots", describe_rows(terrain.procedural_decals)},
                    {"projected_decal_image_slots", describe_rows(terrain.projected_decals)}};
                if (terrain.high_lod_topology) {
                    const auto &topology = *terrain.high_lod_topology;
                    result["terrain_texture_bindings"]["high_lod_topology"] = {{"patch_count", topology.patch_count},
                        {"vertices_per_patch", topology.vertices_per_patch},
                        {"index_count", topology.indices.size()},
                        {"index_count_per_patch", topology.indices.size() / topology.patch_count}};
                }
                if (terrain.height_source) {
                    const auto &height = *terrain.height_source;
                    Json::array_t banks, pages;
                    for (const auto &bank : height.banks) {
                        Json::array_t nodes;
                        for (const auto &node : bank.nodes) {
                            nodes.push_back(node ? Json(*node) : Json{});
                        }
                        banks.push_back({{"selector", bank.selector},
                            {"levels", bank.levels},
                            {"extent", Json::array_t{bank.extent[0], bank.extent[1]}},
                            {"nodes", std::move(nodes)}});
                    }
                    for (const auto &page : height.pages) {
                        Json description = {
                            {"width", page.width}, {"height", page.height}, {"texel_bytes", page.texels.size()}};
                        if (page.stream_key) {
                            description["stream_key"] = std::format("0x{:016x}", *page.stream_key);
                        }
                        if (page.diagnostic) {
                            description["diagnostic"] = {{"code", page.diagnostic->code},
                                {"message", localization::render(page.diagnostic->message, "en")}};
                        }
                        pages.push_back(std::move(description));
                    }
                    result["terrain_texture_bindings"]["height_source"] = {{"asset_id", height.source.asset_id},
                        {"bounds_midpoint",
                            Json::array_t{
                                height.bounds_midpoint[0], height.bounds_midpoint[1], height.bounds_midpoint[2]}},
                        {"bounds_half_size",
                            Json::array_t{
                                height.bounds_half_size[0], height.bounds_half_size[1], height.bounds_half_size[2]}},
                        {"height_bias", height.height_bias},
                        {"height_scale", height.height_scale},
                        {"banks", std::move(banks)},
                        {"pages", std::move(pages)}};
                }
                if (terrain.projected_decal_regions) {
                    auto regions = Json::array_t{};
                    for (const auto &region : *terrain.projected_decal_regions) {
                        auto groups = Json::array_t{};
                        for (const auto &group : region.groups) {
                            const auto &counts = group.range_counts;
                            Json item = {{"range_counts", Json::array_t{counts[0], counts[1], counts[2]}},
                                {"count", group.placements.size()}};
                            if (!group.placements.empty()) {
                                const auto &first = group.placements.front();
                                Json placement = {{"definition", first.definition},
                                    {"center", Json::array_t{first.center[0], first.center[1]}},
                                    {"half_axis_u", Json::array_t{first.half_axis_u[0], first.half_axis_u[1]}},
                                    {"half_axis_v", Json::array_t{first.half_axis_v[0], first.half_axis_v[1]}},
                                    {"blend_selector", first.blend_selector},
                                    {"flip_u", first.flip_u},
                                    {"flip_v", first.flip_v},
                                    {"tint", Json::array_t{first.tint[0], first.tint[1], first.tint[2], first.tint[3]}},
                                    {"saturation", first.saturation}};
                                if (first.page) {
                                    placement["page"] = {
                                        {"index", first.page->index}, {"subindex", first.page->subindex}};
                                }
                                item["first_placement"] = std::move(placement);
                            }
                            groups.push_back(std::move(item));
                        }
                        Json report_region = {{"groups", std::move(groups)}};
                        if (region.diagnostic) {
                            report_region["diagnostic"] = {{"code", region.diagnostic->code},
                                {"message", localization::render(region.diagnostic->message, "en")}};
                        }
                        regions.push_back(std::move(report_region));
                    }
                    result["terrain_texture_bindings"]["projected_decal_regions"] = std::move(regions);
                }
                if (!terrain.surface_textures.empty()) {
                    auto textures = Json::array_t{};
                    for (std::size_t i = 0; i < terrain.surface_textures.size(); ++i) {
                        const auto &texture = terrain.surface_textures[i];
                        if (!texture) {
                            continue;
                        }
                        Json item = {{"slot", i}, {"asset_id", terrain.images[i]->asset_id}};
                        if (texture->diagnostic) {
                            item["diagnostic"] = {{"code", texture->diagnostic->code},
                                {"message", localization::render(texture->diagnostic->message, "en")}};
                        } else {
                            item["dxgi_format"] = texture->dxgi_format;
                            item["mip"] = *texture->selected_mip;
                            item["width"] = texture->width;
                            item["height"] = texture->height;
                            item["srgb"] = texture->srgb;
                            item["native_bytes"] = texture->native_payload().size();
                            item["source_sha256"] = texture->source_sha256;
                        }
                        textures.push_back(std::move(item));
                    }
                    result["terrain_texture_bindings"]["surface_textures"] = std::move(textures);
                }
            }
            if (scene && scene->veil) {
                const auto &veil = *scene->veil;
                result["veil"] = {{"configuration_asset", veil.configuration.asset_id},
                    {"state",
                        veil.weight > 0     ? "original_source_bound"
                            : veil.authored ? "disabled_by_source"
                                            : "disabled_by_default"},
                    {"weight", veil.weight},
                    {"authored", veil.authored},
                    {"clamp_hdr_input", veil.clamp_hdr_input}};
            }
            if (scene && scene->local_exposure) {
                const auto &exposure = *scene->local_exposure;
                result["local_exposure"] = {{"configuration_asset", exposure.configuration.asset_id},
                    {"state",
                        exposure.weight > 0            ? "original_source_bound"
                            : exposure.weight_authored ? "disabled_by_source"
                                                       : "disabled_by_default"},
                    {"weight", exposure.weight},
                    {"log_luminance_deadzone", exposure.log_luminance_deadzone},
                    {"weight_authored", exposure.weight_authored},
                    {"deadzone_authored", exposure.deadzone_authored},
                    {"pyramid_guide", exposure.pyramid_guide},
                    {"blend",
                        exposure.blend == asset::SceneLocalExposureBlend::linear_multiplier ? "linear_multiplier"
                                                                                            : "logarithmic_gain"}};
            }
            if (scene && scene->color_grade) {
                const auto &grade = *scene->color_grade;
                result["color_grade"] = {{"state", "static_pq_volume_reference"},
                    {"configuration_asset", grade.configuration.asset_id},
                    {"asset", grade.source.asset_id},
                    {"image_asset", grade.image_ref.asset_id},
                    {"image_sha256", grade.image.source_sha256},
                    {"dxgi_format", grade.image.dxgi_format},
                    {"extent", Json::array_t{grade.image.width, grade.image.height, grade.image.depth}}};
            }
            const auto fog_detail = [](const asset::SceneAtmosphericFog &fog, std::size_t index) {
                return Json{{"state", "static_atmospheric_reference"},
                    {"index", index},
                    {"configuration_asset", fog.configuration.asset_id},
                    {"asset", fog.source.asset_id},
                    {"image_asset", fog.image_ref.asset_id},
                    {"image_sha256", fog.curve.source_sha256},
                    {"curve_samples", fog.curve.width},
                    {"start_distance", fog.start_distance},
                    {"half_distance", fog.half_distance},
                    {"range", fog.range},
                    {"height_base", fog.height_base},
                    {"height_half_distance", fog.height_half_distance},
                    {"height_clamp_depth", fog.height_clamp_depth},
                    {"height_density_add", fog.height_density_add},
                    {"direction", Json::array_t{fog.direction[0], fog.direction[1], fog.direction[2]}},
                    {"rayleigh_albedo",
                        Json::array_t{fog.rayleigh_albedo[0], fog.rayleigh_albedo[1], fog.rayleigh_albedo[2]}},
                    {"mie_albedo", Json::array_t{fog.mie_albedo[0], fog.mie_albedo[1], fog.mie_albedo[2]}},
                    {"mie_blend", fog.mie_blend},
                    {"mie_anisotropy", fog.mie_anisotropy},
                    {"extinction_neutral_blend", fog.extinction_neutral_blend},
                    {"scattering_radiance", fog.scattering_radiance}};
            };
            if (scene && scene->atmospheric_fog) {
                result["atmospheric_fog"] = fog_detail(*scene->atmospheric_fog, 0);
            }
            if (scene && !scene->atmospheric_fog_states.empty()) {
                Json::array_t states;
                for (const auto &fog : scene->atmospheric_fog_states) {
                    states.push_back(fog_detail(fog, states.size() + 1));
                }
                result["atmospheric_fog_states"] = std::move(states);
            }
            if (scene && scene->weather) {
                const auto &weather = *scene->weather;
                const auto wetness = weather.common_base_wetness();
                Json::array_t rows;
                for (const auto &row : weather.rows) {
                    Json entry{{"row", row.row},
                        {"state_asset", row.state.asset_id},
                        {"weather_asset", row.configuration.asset_id},
                        {"base_wetness", row.surface_parameters_verified ? Json(row.base_wetness) : Json(nullptr)},
                        {"surface_enabled", row.surface_enabled ? Json(*row.surface_enabled) : Json(nullptr)}};
                    if (row.base_puddles) {
                        entry["base_puddles"] = *row.base_puddles;
                        entry["base_puddles_prepared"] = row.prepared_base_puddles().has_value();
                    }
                    if (row.timing) {
                        entry["timing"] = {{"duration_minutes", row.timing->duration_minutes},
                            {"duration_milliseconds", row.timing->duration_milliseconds},
                            {"end_policy", row.timing->end_policy}};
                    }
                    if (row.constant_rain) {
                        entry["constant_rain"] = {{"curve_asset", row.constant_rain->curve_configuration.asset_id},
                            {"strength", row.constant_rain->strength}};
                    }
                    if (row.rain_curve) {
                        const auto &curve = *row.rain_curve;
                        Json::array_t knots;
                        for (const auto &knot : curve.knots) {
                            constexpr std::array interpolation_names{"linear", "step", "cubic", "cubic_segment"};
                            Json knot_fields{{"phase", knot.phase},
                                {"value", knot.value},
                                {"interpolation", interpolation_names[static_cast<std::size_t>(knot.interpolation)]}};
                            if (knot.interpolation >= asset::SceneWeatherRainInterpolation::cubic) {
                                knot_fields["polynomial"] = knot.polynomial;
                            }
                            knots.push_back(std::move(knot_fields));
                        }
                        entry["rain_curve"] = {{"curve_asset", curve.curve_configuration.asset_id},
                            {"scale", curve.scale},
                            {"knots", std::move(knots)}};
                    }
                    if (!row.regional_rain.empty()) {
                        Json::array_t regions;
                        for (const auto &region : row.regional_rain) {
                            Json fields{{"volume", region.volume},
                                {"cache_index", region.cache_index},
                                {"accumulation_index", region.accumulation_index},
                                {"rain_asset", region.rain_source.asset_id},
                                {"accumulation_asset", region.accumulation_source.asset_id},
                                {"rain_knot_count", region.rain_knots.size()},
                                {"nearest_page_prepared", region.nearest_page.has_value()}};
                            if (region.nearest_page && region.nearest_page->precipitation_projection) {
                                const auto &projection = *region.nearest_page->precipitation_projection;
                                fields["precipitation_projection"] = {
                                    {"extent", Json::array_t{projection.extent[0], projection.extent[1]}},
                                    {"scale", Json::array_t{projection.scale[0], projection.scale[1]}},
                                    {"offset", Json::array_t{projection.offset[0], projection.offset[1]}},
                                    {"border", projection.border},
                                    {"image_asset",
                                        projection.image ? Json(projection.image->asset_id) : Json(nullptr)}};
                            }
                            regions.push_back(std::move(fields));
                        }
                        entry["regional_rain"] = std::move(regions);
                    }
                    const auto source_asset = [](const std::optional<asset::AssetRef> &source) {
                        return source ? Json(source->asset_id) : Json(nullptr);
                    };
                    const auto describe_layer_images = [&](const asset::SceneWeatherLayerImages &layer) {
                        return Json{{"slot", layer.slot},
                            {"layer_asset", layer.source.asset_id},
                            {"override_images", layer.override_images},
                            {"colour_reflectance_asset", source_asset(layer.colour_reflectance)},
                            {"normal_surface_asset", source_asset(layer.normal_surface)},
                            {"coverage_asset", source_asset(layer.coverage)},
                            {"emission_asset", source_asset(layer.emission)}};
                    };
                    if (!row.surface_layer_images.empty()) {
                        Json::array_t layers;
                        for (const auto &layer : row.surface_layer_images) {
                            layers.push_back(describe_layer_images(layer));
                        }
                        entry["surface_layer_images"] = std::move(layers);
                    }
                    if (!row.spatial_layers.empty()) {
                        Json::array_t layers;
                        for (const auto &layer : row.spatial_layers) {
                            auto fields = describe_layer_images(layer.images);
                            fields["frame_slot"] = layer.frame_slot;
                            fields["author_enabled"] = layer.author_enabled;
                            if (layer.author_enabled) {
                                fields["world_uv_scale"] = layer.world_uv_scale;
                                fields["coverage_transition_width"] = layer.coverage_transition_width;
                                fields["coverage_ramp"] = layer.coverage_ramp;
                                if (layer.sampling) {
                                    const auto &sampling = *layer.sampling;
                                    Json sampling_fields = Json::object_t{};
                                    sampling_fields["reflectance"] = sampling.reflectance;
                                    sampling_fields["smoothness"] = sampling.smoothness;
                                    sampling_fields["normal_scale"] = sampling.normal_scale;
                                    sampling_fields["emission_scale"] = sampling.emission_scale;
                                    sampling_fields["emission_rgb"] = sampling.emission_rgb;
                                    sampling_fields["coverage_target"] = sampling.coverage_target;
                                    fields["sampling"] = std::move(sampling_fields);
                                }
                                Json::array_t surfaces;
                                for (const auto &surface : layer.surface_weights) {
                                    Json surface_fields = {{"slope_bias", surface.slope_bias},
                                        {"smoothness_exponent", surface.smoothness_exponent}};
                                    if (surface.local_mask_ramps) {
                                        Json ramps = Json::object_t{};
                                        ramps["slope_only"] = surface.local_mask_ramps->slope_only;
                                        ramps["smoothness_weighted"] = surface.local_mask_ramps->smoothness_weighted;
                                        surface_fields["local_mask_ramps"] = std::move(ramps);
                                    }
                                    if (surface.occlusion_bias) {
                                        surface_fields["occlusion_bias"] = *surface.occlusion_bias;
                                    }
                                    surfaces.push_back(std::move(surface_fields));
                                }
                                fields["surface_weights"] = std::move(surfaces);
                            }
                            layers.push_back(std::move(fields));
                        }
                        entry["spatial_layers"] = std::move(layers);
                    }
                    if (row.spatial_volume_count) {
                        entry["spatial_volume_count"] = *row.spatial_volume_count;
                    }
                    if (!row.spatial_volumes.empty()) {
                        entry["regional_puddles_prepared"] = row.has_prepared_puddles();
                        entry["nearest_wetness_prepared"] = row.has_nearest_wetness();
                        Json::array_t volumes;
                        for (const auto &volume : row.spatial_volumes) {
                            const auto &bounds = volume.bounds;
                            Json::array_t axes;
                            for (const auto &axis : bounds.axes) {
                                axes.emplace_back(Json::array_t(axis.begin(), axis.end()));
                            }
                            Json volume_fields = {{"center", Json::array_t(bounds.center.begin(), bounds.center.end())},
                                {"axes", std::move(axes)},
                                {"extents", Json::array_t(bounds.extents.begin(), bounds.extents.end())},
                                {"classified_layer_amount", volume.classified_layer_amount},
                                {"lower_layer_amount", volume.lower_layer_amount}};
                            if (volume.nearest_wetness) {
                                const auto &nearest_wetness = *volume.nearest_wetness;
                                Json fields{
                                    {"amounts", Json::array_t{nearest_wetness.amounts[0], nearest_wetness.amounts[1]}}};
                                if (nearest_wetness.projection_channel) {
                                    fields["projection_channel"] = *nearest_wetness.projection_channel;
                                }
                                volume_fields["nearest_wetness"] = std::move(fields);
                            }
                            if (volume.puddle_input) {
                                Json puddles = {{"amount",
                                                    volume.puddle_input->amount ? Json(*volume.puddle_input->amount)
                                                                                : Json(nullptr)},
                                    {"claims_base", volume.puddle_input->claims_base},
                                    {"spatial", volume.puddle_input->spatial}};
                                if (volume.puddle_input->projection_channel) {
                                    puddles["projection_channel"] = *volume.puddle_input->projection_channel;
                                }
                                volume_fields["puddle_input"] = std::move(puddles);
                            }
                            if (volume.classified_input) {
                                const auto &input = *volume.classified_input;
                                Json classified = {{"edge_reciprocal_width", input.edge_reciprocal_width},
                                    {"priority", input.priority},
                                    {"contributes_base", input.contributes_base},
                                    {"subtracts_projection", input.subtracts_projection},
                                    {"projection_extent",
                                        Json::array_t(input.projection_extent.begin(), input.projection_extent.end())},
                                    {"projection_scale",
                                        Json::array_t(input.projection_scale.begin(), input.projection_scale.end())},
                                    {"projection_offset",
                                        Json::array_t(input.projection_offset.begin(), input.projection_offset.end())},
                                    {"projection_border",
                                        Json::array_t(input.projection_border.begin(), input.projection_border.end())},
                                    {"projection_image_index", input.projection_image_index},
                                    {"projection_slot_empty", input.projection_slot_empty}};
                                if (input.projection_image) {
                                    classified["projection_image_asset_id"] = input.projection_image->asset_id;
                                }
                                if (input.secondary_projection_image_index) {
                                    classified["secondary_projection_image_index"] =
                                        *input.secondary_projection_image_index;
                                }
                                if (input.secondary_projection) {
                                    const auto &second = *input.secondary_projection;
                                    Json projection = {
                                        {"extent", Json::array_t(second.extent.begin(), second.extent.end())},
                                        {"scale", Json::array_t(second.scale.begin(), second.scale.end())},
                                        {"offset", Json::array_t(second.offset.begin(), second.offset.end())},
                                        {"border", Json::array_t(second.border.begin(), second.border.end())},
                                        {"slot_empty", second.slot_empty}};
                                    if (second.image) {
                                        projection["asset_id"] = second.image->asset_id;
                                    }
                                    classified["secondary_projection"] = std::move(projection);
                                }
                                volume_fields["classified_input"] = std::move(classified);
                            }
                            volumes.push_back(std::move(volume_fields));
                        }
                        entry["spatial_volumes"] = std::move(volumes);
                    }
                    if (row.spatial_defaults) {
                        const auto &defaults = *row.spatial_defaults;
                        entry["spatial_defaults"] = {{"lower_layer_amount", defaults.lower_layer_amount},
                            {"classified_layer_amount", defaults.classified_layer_amount},
                            {"height_mask_amount", defaults.height_mask_amount}};
                    }
                    rows.push_back(std::move(entry));
                }
                const bool enabled = std::ranges::any_of(weather.rows, [](const auto &row) {
                    return row.surface_enabled.value_or(false);
                });
                const bool unverified = std::ranges::any_of(weather.rows, [](const auto &row) {
                    return !row.surface_parameters_verified;
                });
                result["weather"] = {{"state",
                                         unverified     ? "surface_parameters_unverified"
                                             : !enabled ? "author_disabled"
                                             : wetness  ? "static_base_wetness"
                                                        : "requires_active_weather_state"},
                    {"common_base_wetness", wetness ? Json(*wetness) : Json(nullptr)},
                    {"rows", std::move(rows)}};
                if (weather.dynamic_depth) {
                    const auto &depth = *weather.dynamic_depth;
                    Json::array_t steps;
                    for (const auto step : depth.cascade_steps) {
                        steps.push_back(step);
                    }
                    result["weather"]["dynamic_depth"] = {
                        {"authored_height_range",
                            Json::array_t{depth.authored_height_range[0], depth.authored_height_range[1]}},
                        {"edge_texels", depth.edge_texels},
                        {"cascade_steps", std::move(steps)}};
                    if (depth.authored_tiles) {
                        Json::array_t tiles;
                        for (const auto &tile : depth.tiles) {
                            tiles.push_back({{"index", tile.index},
                                {"asset_id", tile.source.asset_id},
                                {"source_id", tile.source.source_id},
                                {"minimum_xy", Json::array_t{tile.minimum_xy[0], tile.minimum_xy[1]}},
                                {"extent", tile.extent},
                                {"nodes", tile.nodes.size()}});
                        }
                        result["weather"]["dynamic_depth"]["authored_tiles"] = *depth.authored_tiles;
                        result["weather"]["dynamic_depth"]["tiles"] = std::move(tiles);
                    }
                }
                if (weather.sparse_tiles) {
                    const auto &sparse = *weather.sparse_tiles;
                    Json::array_t tiles;
                    const auto describe = [](const asset::SceneImageSource &texture) {
                        const auto &image = texture.image;
                        return Json{{"asset_id", texture.source.asset_id},
                            {"source_id", texture.source.source_id},
                            {"dxgi_format", image.dxgi_format},
                            {"size", Json::array_t{image.width, image.height, image.depth}},
                            {"native_bytes", image.native_payload().size()},
                            {"source_sha256", image.source_sha256}};
                    };
                    for (const auto &tile : sparse.tiles) {
                        Json::array_t variants;
                        for (const auto &variant : tile.variants) {
                            if (variant) {
                                Json::array_t scales;
                                for (const auto &scale : variant->coordinate_scales) {
                                    scales.emplace_back(Json::array_t{scale[0], scale[1], scale[2]});
                                }
                                variants.push_back({{"coordinate_scales", std::move(scales)},
                                    {"index_image", describe(variant->index_image)},
                                    {"lookup_image", describe(variant->lookup_image)}});
                            } else {
                                variants.emplace_back(nullptr);
                            }
                        }
                        Json entry{{"slot", tile.slot},
                            {"base_variant_count", tile.base_variant_count},
                            {"variants", std::move(variants)}};
                        if (tile.replacement) {
                            entry["replacement_asset_id"] = tile.replacement->asset_id;
                            entry["replacement_source_id"] = tile.replacement->source_id;
                        }
                        tiles.push_back(std::move(entry));
                    }
                    result["weather"]["sparse_tiles"] = {{"grid_selector", sparse.grid_selector},
                        {"control_byte", sparse.control_byte},
                        {"author_enabled", sparse.author_enabled()},
                        {"tiles", std::move(tiles)}};
                }
                if (!weather.surface_layer_textures.empty()) {
                    Json::array_t textures;
                    for (const auto &texture : weather.surface_layer_textures) {
                        const auto &image = texture.image;
                        Json::array_t mips;
                        for (const auto &mip : image.native_mips()) {
                            mips.push_back({{"level", mip.level},
                                {"width", mip.width},
                                {"height", mip.height},
                                {"bytes", mip.bytes.size()}});
                        }
                        textures.push_back({{"image_asset", texture.source.asset_id},
                            {"dxgi_format", image.dxgi_format},
                            {"width", image.width},
                            {"height", image.height},
                            {"selected_mip", image.selected_mip.value()},
                            {"declared_mips", image.mip_count},
                            {"source_sha256", image.source_sha256},
                            {"mips", std::move(mips)}});
                    }
                    result["weather"]["surface_layer_textures"] = std::move(textures);
                }
            }
            if (scene && scene->cloud_probe_gain) {
                const auto &gain = *scene->cloud_probe_gain;
                result["cloud_probe_gain"] = {{"state", "original_source_bound"},
                    {"configuration_asset", gain.configuration.asset_id},
                    {"gain", gain.gain},
                    {"authored", gain.authored}};
                if (gain.world_fallback_partition) {
                    result["cloud_probe_gain"]["world_fallback_partition"] = gain.world_fallback_partition->asset_id;
                }
                if (gain.camera_phase) {
                    result["cloud_probe_gain"]["camera_phase"] = *gain.camera_phase;
                }
            }
            if (scene && scene->fallback_probes) {
                const auto &probes = *scene->fallback_probes;
                const bool reproject_boundary = scene->sky_svd && scene->sky_svd->boundary_projection;
                const auto describe = [reproject_boundary](const asset::SceneFallbackProbe &probe) {
                    const auto radiance = std::span(probe).first<27>();
                    Json entry{{"radiance_nonzero_half_lanes",
                                   std::ranges::count_if(radiance,
                                       [](std::uint16_t value) {
                        return (value & 0x7fffu) != 0;
                    })},
                        {"nonfinite_half_lanes", std::ranges::count_if(probe, [](std::uint16_t value) {
                        return (value & 0x7c00u) == 0x7c00u;
                    })}};
                    if (reproject_boundary) {
                        Json::array_t rows;
                        for (std::size_t channel = 0; channel < 3; ++channel) {
                            const auto coefficients = radiance.subspan(channel * 9, 4);
                            rows.emplace_back(Json::array_t(coefficients.begin(), coefficients.end()));
                        }
                        entry["boundary_probe_half_words"] = std::move(rows);
                    }
                    return entry;
                };
                Json::array_t variants, states;
                for (const auto &probe : probes.variants) {
                    variants.push_back(describe(probe));
                }
                const auto describe_texture = [](const asset::ImageData &image) {
                    return Json{{"sha256", image.source_sha256},
                        {"size", Json::array_t{image.width, image.height}},
                        {"layers", image.array_layers},
                        {"dxgi_format", image.dxgi_format},
                        {"bytes", image.native_payload().size()}};
                };
                for (const auto &state : probes.states) {
                    auto row = describe(state.coefficients);
                    if (state.selection_mask) {
                        row["selection_mask"] = std::format("0x{:016x}", *state.selection_mask);
                    }
                    if (state.scale_exponent) {
                        row["scale_exponent"] = *state.scale_exponent;
                    }
                    if (state.sky_texture_gate) {
                        row["sky_texture_gate"] = *state.sky_texture_gate;
                    }
                    if (state.sky_textures) {
                        const auto &textures = *state.sky_textures;
                        row["sky_textures"] = {{"world_asset", textures.source.asset_id},
                            {"stream_key", std::format("0x{:016x}", textures.stream_key)},
                            {"dc", describe_texture(textures.dc)},
                            {"bands", describe_texture(textures.bands)}};
                    }
                    states.push_back(std::move(row));
                }
                result["fallback_probes"] = {{"state", "original_source_bound"},
                    {"inline", describe(probes.inline_probe)},
                    {"variants", std::move(variants)},
                    {"states", std::move(states)}};
                if (probes.root_view_regions) {
                    const auto &view = *probes.root_view_regions;
                    Json::array_t regions;
                    for (std::size_t index = 0; index < view.rows.size(); ++index) {
                        const auto &row = view.rows[index];
                        if (row) {
                            regions.push_back({{"row", index},
                                {"center", Json::array_t{row->center[0], row->center[1], row->center[2]}},
                                {"half_extent",
                                    Json::array_t{row->half_extent[0], row->half_extent[1], row->half_extent[2]}}});
                        } else {
                            regions.push_back({{"row", index}, {"state", "unavailable_bounds"}});
                        }
                    }
                    result["fallback_probes"]["root_view_regions"] = {
                        {"first_on_miss", view.first_on_miss}, {"rows", std::move(regions)}};
                }
            }
            const auto cloud_shape_entry = [](const asset::SceneCloudShape &cloud) {
                const auto &image = cloud.distance_field;
                return Json{{"state", "static_signed_distance_reference"},
                    {"asset", cloud.source.asset_id},
                    {"image_asset", cloud.image_ref.asset_id},
                    {"image_sha256", image.source_sha256},
                    {"image_size", Json::array_t{image.width, image.height, image.depth}},
                    {"minimum", Json::array_t{cloud.minimum[0], cloud.minimum[1], cloud.minimum[2]}},
                    {"extent", Json::array_t{cloud.extent[0], cloud.extent[1], cloud.extent[2]}}};
            };
            const auto image_entry = [](const asset::SceneImageSource &input) {
                const auto &data = input.image;
                return Json{{"asset", input.source.asset_id},
                    {"image_sha256", data.source_sha256},
                    {"extent", Json::array_t{data.width, data.height, data.depth}},
                    {"dxgi_format", data.dxgi_format},
                    {"source_mip_count", data.mip_count},
                    {"selected_mip", data.selected_mip.value_or(0)},
                    {"bytes", data.native_payload().size()}};
            };
            if (scene && scene->sky_svd) {
                const auto &source = *scene->sky_svd;
                const auto components = [](const auto &values) {
                    Json::array_t channels;
                    for (const auto value : values) {
                        channels.emplace_back(value);
                    }
                    return channels;
                };
                result["sky_svd"] = {{"state", "original_source_bound"},
                    {"source_layout",
                        source.source_layout == asset::SceneSkySvd::SourceLayout::direct_world ? "direct_world"
                                                                                               : "environment_frame"},
                    {"detail_mask", image_entry(source.detail_mask)},
                    {"height_map", image_entry(source.height_map)},
                    {"minimum_xy", components(source.minimum_xy)},
                    {"maximum_xy", components(source.maximum_xy)},
                    {"normal_offset", source.normal_offset},
                    {"column_height_ranges", components(source.column_height_ranges)},
                    {"height_uv", components(source.height_uv)},
                    {"basis_uv", components(source.basis_uv)},
                    {"depth_uv", components(source.depth_uv)},
                    {"lighting_colors",
                        Json::array_t{components(source.lighting_colors[0]),
                            components(source.lighting_colors[1]),
                            components(source.lighting_colors[2])}}};
                auto &entry = result["sky_svd"];
                if (source.baked_volume_blend_radius) {
                    entry["baked_volume_blend_radius"] = *source.baked_volume_blend_radius;
                }
                if (source.boundary_projection) {
                    entry["boundary_projection"] = *source.boundary_projection;
                }
                if (source.variants.empty()) {
                    entry["coefficients"] = image_entry(source.coefficients);
                    entry["basis"] = image_entry(source.basis);
                    entry["basis"]["array_layers"] = source.basis.image.array_layers;
                    entry["coefficient_bias"] = components(source.coefficient_bias);
                    entry["coefficient_scale"] = components(source.coefficient_scale);
                    entry["basis_bias"] =
                        Json::array_t{components(source.basis_bias[0]), components(source.basis_bias[1])};
                } else {
                    Json::array_t variants;
                    for (const auto &variant : source.variants) {
                        auto basis = image_entry(variant.basis);
                        basis["array_layers"] = variant.basis.image.array_layers;
                        auto row = Json{{"state_mask", std::format("0x{:016x}", variant.mask)},
                            {"stream_key", std::format("0x{:016x}", variant.stream_key)},
                            {"coefficients", image_entry(variant.coefficients)},
                            {"basis", std::move(basis)},
                            {"coefficient_bias", components(variant.coefficient_bias)},
                            {"coefficient_scale", components(variant.coefficient_scale)},
                            {"basis_bias",
                                Json::array_t{components(variant.basis_bias[0]), components(variant.basis_bias[1])}}};
                        if (variant.boundary_coefficients) {
                            const auto &boundary = *variant.boundary_coefficients;
                            row["boundary_coefficients"] =
                                Json::array_t{components(boundary[0]), components(boundary[1])};
                        }
                        variants.push_back(std::move(row));
                    }
                    entry["variants"] = std::move(variants);
                }
                if (source.boundary_coefficients) {
                    const auto &coefficients = *source.boundary_coefficients;
                    entry["boundary_coefficients"] =
                        Json::array_t{components(coefficients[0]), components(coefficients[1])};
                }
                if (source.blocks) {
                    const auto &blocks = *source.blocks;
                    entry["blocks"] = {{"indirection", image_entry(blocks.indirection)},
                        {"atlas", image_entry(blocks.atlas)},
                        {"cell_scale", components(blocks.cell_scale)},
                        {"indirection_scale", components(blocks.indirection_scale)},
                        {"atlas_inv_extent", components(blocks.atlas_inv_extent)}};
                    if (blocks.secondary_distance) {
                        entry["blocks"]["secondary_distance"] = components(*blocks.secondary_distance);
                    }
                }
            }
            if (scene && scene->reflection_probes) {
                const auto &source = *scene->reflection_probes;
                Json::array_t partitions;
                for (const auto &partition : source.partitions) {
                    Json::array_t responses;
                    std::size_t bound = 0;
                    for (const auto &probe : partition.probes) {
                        bound += probe.octahedron.has_value();
                        if (probe.response) {
                            const auto &response = *probe.response;
                            responses.push_back(Json{{"candidate", probe.candidate},
                                {"descriptor", probe.descriptor},
                                {"state_radiance",
                                    Json::array_t{response.radiance[0],
                                        response.radiance[1],
                                        response.radiance[2],
                                        response.radiance[3]}},
                                {"orientation",
                                    Json::array_t{response.orientation[0],
                                        response.orientation[1],
                                        response.orientation[2],
                                        response.orientation[3]}},
                                {"directional_edge_fade", response.directional_edge_fade},
                                {"bypass_parallax", response.bypass_parallax},
                                {"limit_to_scene_irradiance", response.limit_to_scene_irradiance},
                                {"runtime_selection", response.runtime_selection}});
                        }
                    }
                    partitions.push_back(Json{{"partition", partition.partition},
                        {"asset", partition.source.asset_id},
                        {"candidates", partition.probes.size()},
                        {"statically_disabled",
                            std::ranges::count_if(partition.probes, &asset::SceneReflectionProbe::statically_disabled)},
                        {"octahedron_bound", bound},
                        {"responses", std::move(responses)}});
                }
                Json::array_t octahedra;
                for (const auto &image : source.octahedra) {
                    auto entry = image_entry(image);
                    entry["key"] = image.image.logical_key;
                    Json::array_t mip_bytes;
                    for (const auto &mip : image.image.native_mips()) {
                        mip_bytes.emplace_back(mip.bytes.size());
                    }
                    entry["mip_bytes"] = std::move(mip_bytes);
                    octahedra.push_back(std::move(entry));
                }
                result["reflection_probe_sources"] = {{"state", "original_source_bound"},
                    {"partitions", std::move(partitions)},
                    {"angular_lut",
                        source.angular_lut.source.asset_id.empty() ? Json(nullptr) : image_entry(source.angular_lut)},
                    {"roughness_lut",
                        source.roughness_lut.source.asset_id.empty() ? Json(nullptr)
                                                                     : image_entry(source.roughness_lut)},
                    {"octahedra", std::move(octahedra)}};
                if (source.environment_brdf) {
                    result["reflection_probe_sources"]["environment_brdf"] = image_entry(*source.environment_brdf);
                }
            }
            const auto direction_entry = [&](const asset::SceneCloudDirectLight &direct) {
                return Json{{"configuration_asset", direct.configuration.asset_id},
                    {"phase_table", image_entry(direct.phase_table)},
                    {"gain", direct.gain},
                    {"anisotropy", direct.anisotropy},
                    {"shadow_density_scale", direct.shadow_density_scale},
                    {"shadow_distance", direct.shadow_distance},
                    {"jittered_shadow", direct.jittered_shadow},
                    {"phase_mode", direct.phase_coefficients ? "analytic_two_lobes" : "original_hg_lookup"}};
            };
            if (scene && scene->cloud_jitter) {
                auto source = image_entry(scene->cloud_jitter->texture);
                source["array_layers"] = scene->cloud_jitter->texture.image.array_layers;
                if (scene->cloud_shape || scene->weather_clouds) {
                    result["cloud_jitter"] = source;
                }
                if (scene->weather) {
                    result["weather"]["spatial_noise"] = std::move(source);
                }
            }
            if (scene && scene->cloud_gain_field) {
                const auto &field = *scene->cloud_gain_field;
                result["cloud_directional_gain_field"] = {{"world_asset", field.source.asset_id},
                    {"fallback_gain", field.fallback_gain},
                    {"minimum", Json::array_t{field.minimum[0], field.minimum[1], field.minimum[2]}},
                    {"maximum", Json::array_t{field.maximum[0], field.maximum[1], field.maximum[2]}},
                    {"grid_extent", Json::array_t{field.grid_extent[0], field.grid_extent[1], field.grid_extent[2]}},
                    {"cell_count", field.cells.size()},
                    {"shape_count", field.shapes.size()},
                    {"local_region_count", field.local_regions.size()},
                    {"global_region_count", field.global_regions.size()}};
            }
            if (scene && scene->cloud_shape) {
                const auto &cloud = *scene->cloud_shape;
                result["cloud_shape"] = cloud_shape_entry(cloud);
                if (cloud.profile) {
                    result["cloud_profile"] = {{"state", "vertical_density_profile_reference"},
                        {"type_map", image_entry(cloud.profile->type_map)},
                        {"profiles", image_entry(cloud.profile->profiles)}};
                }
                if (cloud.rgb_noise) {
                    const auto &optics = *cloud.rgb_noise;
                    result["cloud_rgb_noise"] = {{"noise_volume", image_entry(optics.noise_volume)},
                        {"color", Json::array_t{optics.color[0], optics.color[1], optics.color[2]}},
                        {"frequencies",
                            Json::array_t{optics.frequencies[0], optics.frequencies[1], optics.frequencies[2]}},
                        {"density",
                            Json::array_t{optics.density[0], optics.density[1], optics.density[2], optics.density[3]}},
                        {"exponent", optics.exponent},
                        {"lod_scale", optics.lod_scale}};
                    if (optics.direct_light) {
                        result["cloud_directional_scattering"] = direction_entry(*optics.direct_light);
                    }
                }
                if (cloud.optics) {
                    const auto &optics = *cloud.optics;
                    result["cloud_density"] = {{"state", "static_bounded_density_reference"},
                        {"density_mode", optics.linear_noise ? 1 : 0},
                        {"type_map", image_entry(optics.type_map)},
                        {"profiles", image_entry(optics.profiles)},
                        {"noise_volume", image_entry(optics.noise_volume)},
                        {"color", Json::array_t{optics.color[0], optics.color[1], optics.color[2]}},
                        {"extinction", optics.phase_anisotropy},
                        {"phase_anisotropy", optics.phase_anisotropy},
                        {"density",
                            Json::array_t{optics.density[0], optics.density[1], optics.density[2], optics.density[3]}},
                        {"noise", Json::array_t{optics.noise[0], optics.noise[1], optics.noise[2]}}};
                    if (optics.linear_noise) {
                        result["cloud_density"]["noise_offset"] = optics.linear_noise->offset;
                        result["cloud_density"]["noise_center"] = optics.linear_noise->center;
                    }
                    if (optics.ambient_occlusion_scale) {
                        result["cloud_density"]["ambient_occlusion_scale"] = *optics.ambient_occlusion_scale;
                    }
                    if (optics.direct_light) {
                        result["cloud_directional_scattering"] = direction_entry(*optics.direct_light);
                    }
                }
            }
            if (scene && scene->weather_clouds) {
                const auto &clouds = *scene->weather_clouds;
                Json::array_t rows, shapes;
                for (const auto slot : clouds.rows) {
                    rows.push_back(slot ? Json(*slot) : Json(nullptr));
                }
                for (const auto &cloud : clouds.shapes) {
                    auto shape = cloud_shape_entry(cloud);
                    if (cloud.optics) {
                        const auto &optics = *cloud.optics;
                        shape["optical_inputs"] = {{"type_map", image_entry(optics.type_map)},
                            {"profiles", image_entry(optics.profiles)},
                            {"phase_anisotropy", optics.phase_anisotropy},
                            {"noise_volume", image_entry(optics.noise_volume)},
                            {"density_mode", optics.linear_noise ? 1 : 0}};
                        if (optics.linear_noise) {
                            shape["optical_inputs"]["noise_offset"] = optics.linear_noise->offset;
                            shape["optical_inputs"]["noise_center"] = optics.linear_noise->center;
                        }
                        if (optics.ambient_occlusion_scale) {
                            shape["optical_inputs"]["ambient_occlusion_scale"] = *optics.ambient_occlusion_scale;
                        }
                        if (optics.direct_light) {
                            shape["cloud_directional_scattering"] = direction_entry(*optics.direct_light);
                        }
                    }
                    shapes.push_back(std::move(shape));
                }
                result["cloud_shape"] = {
                    {"state", "weather_rows"}, {"rows", std::move(rows)}, {"shapes", std::move(shapes)}};
            }
            if (scene && scene->projected_weather) {
                const auto &weather = *scene->projected_weather;
                const auto describe_projection = [](Json &report, const asset::SceneWeatherProjection &source) {
                    Json::array_t projection;
                    for (const auto &row : source.projection) {
                        projection.emplace_back(Json::array_t{row[0], row[1], row[2], row[3]});
                    }
                    report["depth_asset"] = source.depth.source.asset_id;
                    report["depth_sha256"] = source.depth.image.source_sha256;
                    report["depth_extent"] = Json::array_t{source.depth.image.width, source.depth.image.height};
                    report["projection"] = std::move(projection);
                    report["depth_jitter"] = source.depth_jitter;
                    report["radius"] = source.radius;
                };
                Json::array_t regions, receivers;
                for (std::size_t i = 0; i < weather.regions.size(); ++i) {
                    const auto &region = weather.regions[i];
                    Json row{{"row", i},
                        {"state",
                            !region.has_geometry    ? "author_disabled"
                                : region.projection ? "bound"
                                                    : "no_depth"}};
                    if (region.bounds) {
                        row["center"] = region.bounds->center;
                        row["half_extent"] = region.bounds->half_extent;
                    }
                    if (region.projection) {
                        describe_projection(row, *region.projection);
                    }
                    regions.push_back(std::move(row));
                }
                receivers.reserve(weather.receivers.size());
                for (const auto index : weather.receivers) {
                    receivers.emplace_back(index);
                }
                Json projected_weather{{"configuration", weather.configuration.asset_id},
                    {"rain_asset", weather.rain ? Json(weather.rain->source.asset_id) : Json(nullptr)},
                    {"rain_sha256", weather.rain ? Json(weather.rain->image.source_sha256) : Json(nullptr)},
                    {"wetness", weather.wetness},
                    {"rain_strength", weather.rain_strength},
                    {"regions", std::move(regions)},
                    {"receiver_materials", std::move(receivers)}};
                if (weather.regions.size() == 1 && weather.regions.front().projection) {
                    describe_projection(projected_weather, *weather.regions.front().projection);
                }
                result["projected_weather"] = std::move(projected_weather);
            }
            if (scene && scene->global_wind) {
                const auto &wind = *scene->global_wind;
                const auto texture = [](const asset::SceneImageSource &image) {
                    return Json{{"asset", image.source.asset_id},
                        {"image_sha256", image.image.source_sha256},
                        {"dxgi_format", image.image.dxgi_format},
                        {"source_mip_count", image.image.mip_count},
                        {"selected_mip", image.image.selected_mip.value_or(0)},
                        {"bytes", image.image.native_payload().size()}};
                };
                result["global_wind"] = {{"state", "authored_global_wind_reference"},
                    {"weathermap_asset", wind.configuration.asset_id},
                    {"map_entities_asset", wind.entities.asset_id},
                    {"flow", texture(wind.flow)},
                    {"ripple", texture(wind.ripple)},
                    {"direction", Json::array_t{wind.direction[0], wind.direction[1]}},
                    {"speed", wind.speed},
                    {"cell_size", wind.cell_size},
                    {"page_extent", Json::array_t{8, 8}}};
            }
            if (scene && !scene->diagnostics.empty()) {
                auto &entries = result["scene_diagnostics"];
                entries = Json::array_t{};
                for (const auto &diagnostic : scene->diagnostics) {
                    entries.get_array().push_back(
                        Json{{"code", diagnostic.code}, {"message", localization::render(diagnostic.message, "en")}});
                }
            }
            if (const auto *document =
                    std::get_if<std::shared_ptr<const composition::ModelDocument>>(&snapshot.source)) {
                result["parts"] = Json::array_t{};
                for (const auto &part : (*document)->parts) {
                    Json row = {{"asset_id", part.asset_ref().asset_id},
                        {"lod", part.lod() ? Json(*part.lod()) : Json{}},
                        {"meshes", part.meshes().size()},
                        {"placed", !part.placement_error}};
                    if (part.preview) {
                        row["coverage"] = Json::array_t{};
                        for (const auto &unit : part.preview->coverage.units) {
                            Json item = {{"object", unit.object},
                                {"capability", unit.capability},
                                {"available", !unit.diagnostic},
                                {"lod", unit.lod ? Json(*unit.lod) : Json{}},
                                {"surface", unit.surface ? Json(*unit.surface) : Json{}},
                                {"material_slot", unit.material_slot ? Json(*unit.material_slot) : Json{}},
                                {"mesh", unit.mesh ? Json(*unit.mesh) : Json{}}};
                            if (unit.diagnostic) {
                                item["diagnostic"] = {{"code", unit.diagnostic->code},
                                    {"message", qcodex::localization::render(unit.diagnostic->message, "en")}};
                            }
                            row["coverage"].get_array().push_back(std::move(item));
                        }
                    }
                    if (part.placement_error) {
                        row["placement_error"] = {{"code", part.placement_error->code},
                            {"message", qcodex::localization::render(part.placement_error->message, "en")}};
                    }
                    result["parts"].get_array().push_back(std::move(row));
                }
            }
            if (!path.empty()) {
                if (!path.parent_path().empty()) {
                    std::error_code error;
                    std::filesystem::create_directories(path.parent_path(), error);
                    if (error) {
                        operation_failure = diagnostics::Failure{
                            "io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                        return false;
                    }
                }
                qcodex::preview::DocumentInfo info_input_value;
                if (!preview::save_document(path, snapshot, info_input_value, operation_failure, stop)) {
                    return false;
                }
                auto info = std::move(info_input_value);
                std::string read_1;
                if (!io::encode_path(path, read_1, operation_failure)) {
                    return false;
                }
                result["document"] = {{"path", std::move(read_1)},
                    {"version", info.version},
                    {"bytes", info.bytes},
                    {"sha256", info.sha256}};
            }
            operation_output = std::move(result);
            return true;
        }
    } // namespace
    int preview_command(std::ostream &errors,
        std::ostream &output,
        const catalog::Service &catalog,
        const preview::Service &previews,
        const std::optional<source::SourceContext> &installation,
        const cli::CommandLine &args,
        std::stop_token stop) try {
        const auto &options = args.preview();
        if ((stop).stop_requested()) {
            return report_failure(errors, diagnostics::cancellation_failure());
        }

        if (options.operation == cli::PreviewOperation::describe) {
            const auto list = previews.previewers();
            const auto found = std::ranges::find_if(list, [&](const auto &info) {
                return info.descriptor.id == options.previewer;
            });
            if (found == list.end()) {
                return report_failure(errors,
                    diagnostics::Failure{"unsupported_previewer",
                        qcodex::localization::message("message.commands.unknown_previewer_id")});
            }
            diagnostics::Failure write_failure;
            if (!write_json<WriteOptions{}>(output, describe(*found), write_failure)) {
                return report_failure(errors, write_failure);
            }
            if (!output.good()) {
                return report_failure(errors, diagnostics::Failure{"io_error", "Could not write preview output"});
            }
            return 0;
        }
        if (options.operation == cli::PreviewOperation::list) {
            Json list = Json::array_t{};
            std::string reason;
            if (installation) {
                catalog::CatalogEntry read_1_input_value;
                if (diagnostics::Failure read_1_input_failure;
                    !catalog.asset(*installation, args.asset_id, read_1_input_value, read_1_input_failure, stop)) {
                    return report_failure(errors, read_1_input_failure);
                }
                auto read_1 = std::move(read_1_input_value);
                qcodex::preview::Support support_input_value;
                if (diagnostics::Failure support_input_failure; !previews.inspect(
                        *installation, std::move(read_1).ref, support_input_value, support_input_failure, stop)) {
                    return report_failure(errors, support_input_failure);
                }
                auto support = std::move(support_input_value);
                reason = localization::render(support.reason, "en");
                for (const auto &info : support.previewers) {
                    list.get_array().push_back(describe(info));
                }
            } else {
                for (const auto &info : previews.previewers()) {
                    list.get_array().push_back(describe(info));
                }
            }
            const Json report{{"schema", "qcodex.preview-list/1"},
                {"previewers", std::move(list)},
                {"reason", localization::render(reason, "en")}};
            diagnostics::Failure write_failure;
            if (!write_json<WriteOptions{}>(output, report, write_failure)) {
                return report_failure(errors, write_failure);
            }
            if (!output.good()) {
                return report_failure(errors, diagnostics::Failure{"io_error", "Could not write preview output"});
            }
            return 0;
        }
        if (!installation) {
            return report_failure(errors,
                diagnostics::Failure{"invalid_arguments",
                    qcodex::localization::message(
                        "message.commands.a_native_preview_read_requires_its_game_installation")});
        }
        catalog::CatalogEntry entry_input_value;
        if (diagnostics::Failure entry_input_failure;
            !catalog.asset(*installation, args.asset_id, entry_input_value, entry_input_failure, stop)) {
            return report_failure(errors, entry_input_failure);
        }
        auto entry = std::move(entry_input_value);
        if (!args.text_encoding.empty() && entry.display_names) {
            const std::array targets{asset::DisplayNameTarget{entry.ref}};
            catalog::DisplayNameRefresh names_input_value;
            if (diagnostics::Failure names_input_failure;
                !catalog.refresh_display_names(*installation, targets, names_input_value, names_input_failure, stop)) {
                return report_failure(errors, names_input_failure);
            }
            auto names = std::move(names_input_value);
            if (names.cancelled) {
                return report_failure(errors, diagnostics::cancellation_failure());
            }
        }
        preview::Request request;
        request.origin = preview::AssetOrigin{entry.ref};
        request.previewer_id = options.previewer;
        request.max_edge = options.max_edge;
        request.window_bytes = options.window_bytes;

        request.inspect_materials = options.inspect_materials;
        for (const auto &id : args.dependency_assets) {
            catalog::CatalogEntry dependency;
            diagnostics::Failure failure;
            if (!catalog.asset(*installation, id, dependency, failure, stop)) {
                return report_failure(errors, failure);
            }
            request.dependency_selections.push_back(std::move(dependency.ref));
        }
        if (!options.configuration.empty()) {
            preview::Configuration configuration_input_value;
            if (diagnostics::Failure configuration_input_failure; !application::read_preview_configuration(
                    options.configuration, configuration_input_value, configuration_input_failure, stop)) {
                return report_failure(errors, configuration_input_failure);
            }
            auto configuration = std::move(configuration_input_value);
            request.configuration = std::move(configuration);
        }
        preview::Session session_input_value;
        if (diagnostics::Failure session_input_failure; !application::open_preview(
                previews, *installation, std::move(request), session_input_value, session_input_failure)) {
            return report_failure(errors, session_input_failure);
        }
        auto session = std::move(session_input_value);
        std::shared_ptr<const qcodex::preview::Snapshot> snapshot_input_value;
        if (diagnostics::Failure snapshot_input_failure;
            !session.wait(snapshot_input_value, snapshot_input_failure, stop)) {
            return report_failure(errors, snapshot_input_failure);
        }
        auto snapshot = std::move(snapshot_input_value);
        // 单次命令在拿到已发布快照后结束会话，后续来源核验和保存由快照持有租约。
        session = {};
        if (diagnostics::Failure checked_failure; !preview::verify_source(snapshot->source, checked_failure)) {
            return report_failure(errors, checked_failure);
        }
        Json result_input_value;
        if (diagnostics::Failure result_input_failure; !report_snapshot(
                *snapshot, args.output, result_input_value, result_input_failure, stop, options.data_path)) {
            return report_failure(errors, result_input_failure);
        }
        diagnostics::Failure write_failure;
        if (const auto *projection =
                std::get_if<std::shared_ptr<const asset::SourceGeometryPreview>>(&snapshot->source)) {
            std::string text;
            if (!encode_projection_report(result_input_value, (*projection)->coverage, text, write_failure)) {
                return report_failure(errors, write_failure);
            }
            snapshot.reset();
            output << text << '\n';
        } else {
            snapshot.reset();
            if (!write_json<WriteOptions{}>(output, result_input_value, write_failure)) {
                return report_failure(errors, write_failure);
            }
        }
        if (!output.good()) {
            return report_failure(errors, diagnostics::Failure{"io_error", "Could not write preview output"});
        }
        return 0;

    } catch (const std::ios_base::failure &error) {
        return report_failure(errors, diagnostics::Failure{"io_error", error.what()});
    }

    int preview_compose(std::ostream &errors,
        std::ostream &output,
        Services &runtime,
        const cli::CommandLine &args,
        std::stop_token stop) try {
        if ((stop).stop_requested()) {
            return report_failure(errors, diagnostics::cancellation_failure());
        }

        const auto &options = args.preview();
        if (options.max_edge > 16384) {
            return report_failure(errors,
                diagnostics::Failure{
                    "invalid_preview", qcodex::localization::message("message.commands.invalid_preview_image_extent")});
        }
        qcodex::application::PreviewSelection selection_input_value;
        if (diagnostics::Failure selection_input_failure; !application::read_preview_selection(
                options.selection, selection_input_value, selection_input_failure, stop)) {
            return report_failure(errors, selection_input_failure);
        }
        auto selection = std::move(selection_input_value);
        source::Registration registration_input_value;
        if (diagnostics::Failure registration_input_failure; !runtime.resource_library.inspect(
                selection.registration, registration_input_value, registration_input_failure, stop)) {
            return report_failure(errors, registration_input_failure);
        }
        auto registration = std::move(registration_input_value);
        if (registration.installation.identity != selection.identity) {
            return report_failure(errors,
                diagnostics::Failure{"identity_mismatch", "Composition selection and registered game build differ"});
        }
        preview::Request request;
        request.max_edge = options.max_edge;
        request.inspect_materials = options.inspect_materials;

        preview::Session session_input_value;
        if (diagnostics::Failure session_input_failure; !application::open_composition(runtime.previews,
                runtime.characters,
                runtime.weapons,
                registration.id,
                registration.installation,
                selection.source,
                std::move(request),
                session_input_value,
                session_input_failure,
                stop)) {
            return report_failure(errors, session_input_failure);
        }
        auto session = std::move(session_input_value);
        std::shared_ptr<const qcodex::preview::Snapshot> snapshot_input_value;
        if (diagnostics::Failure snapshot_input_failure;
            !session.wait(snapshot_input_value, snapshot_input_failure, stop)) {
            return report_failure(errors, snapshot_input_failure);
        }
        auto snapshot = std::move(snapshot_input_value);
        session = {};
        if (diagnostics::Failure checked_failure; !preview::verify_source(snapshot->source, checked_failure)) {
            return report_failure(errors, checked_failure);
        }
        Json result_input_value;
        if (diagnostics::Failure result_input_failure;
            !report_snapshot(*snapshot, args.output, result_input_value, result_input_failure, stop)) {
            return report_failure(errors, result_input_failure);
        }
        auto result = std::move(result_input_value);
        result["schema"] = "qcodex.preview-compose/1";
        const auto &document = *std::get<std::shared_ptr<const composition::ModelDocument>>(snapshot->source);
        result["composition"] = {{"parts", document.parts.size()},
            {"bones", document.skeleton ? document.skeleton->bones.size() : 0},
            {"scopes", document.scopes.size()}};
        snapshot.reset();
        diagnostics::Failure write_failure;
        if (!write_json<WriteOptions{}>(output, result, write_failure)) {
            return report_failure(errors, write_failure);
        }
        if (!output.good()) {
            return report_failure(errors, diagnostics::Failure{"io_error", "Could not write preview output"});
        }
        return 0;

    } catch (const std::ios_base::failure &error) {
        return report_failure(errors, diagnostics::Failure{"io_error", error.what()});
    }
} // namespace qcodex::cli
