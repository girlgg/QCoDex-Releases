#include "world_effects.hpp"
#include "world_source.hpp"
#include "fastfile/zone/zone.hpp"
#include <qcodex/serialization/cbor.hpp>
#include "../name_exchange_rules.hpp"
#include "geometry.hpp"
#include "model_record.hpp"
#include "particle_system.hpp"
#include "materials.hpp"
#include <qcodex/asset_readers/iw_fastfile/world_effects.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        using namespace geometry;
        using fastfile::PackageGraph;
        using fastfile::zone::View;
        using iw_fastfile::EffectPlacement;
        using iw_fastfile::ParticleField;
        using iw_fastfile::WorldEffects;

        /// @brief 从实际持有者的记录变体读取场参数，变换与引用使用同一索引。
        bool decode_field(const PackageGraph &graph,
            View field,
            ByteSpan transform,
            ParticleField &out,
            diagnostics::Failure &failure) {
            ByteSpan data;
            const fastfile::LoadedZone *owner;
            View storage;
            if (!graph.bytes(field, data, failure) || !graph.origin(field, owner, failure) ||
                !graph.subview(field, 16, 128, storage, failure)) {
                return false;
            }
            if (data.size() != 144 || data[8] != 1) {
                failure = {"unsupported_layout", "Unsupported particle vector field kind or extent"};
                return false;
            }
            auto read = [&](ByteSpan bytes, std::size_t offset, std::span<float> values) {
                for (auto &v : values) {
                    if (!f32(bytes, offset, v, failure)) {
                        return false;
                    }
                    if (!std::isfinite(v)) {
                        failure = {"invalid_content", "Nonfinite particle vector field"};
                        return false;
                    }
                    offset += 4;
                }
                return true;
            };
            const std::size_t base = owner->session->configured_record_variant(storage) ? 40 : 48;
            std::array<float, 10> t;
            std::array<float, 20> params;
            if (!read(transform, 0, t) || !read(data, 12, out.minimum) || !read(data, 24, out.maximum) ||
                !read(data, base, params) || !read(data, base + 84, {&out.edge, 1})) {
                return false;
            }
            out.origin = {t[1], t[2], t[0]};
            out.x = {t[3], t[4]};
            out.y = {t[5], t[6]};
            auto axis = [&](unsigned i) {
                return std::array{
                    t[3] * params[i] + t[5] * params[i + 1], t[4] * params[i] + t[6] * params[i + 1], params[i + 2]};
            };
            out.flags = data[9];
            out.direction = axis(0);
            out.magnitude = params[3];
            out.tangent = axis(4);
            out.gain = params[7];
            out.frequency = {params[8], params[9]};
            out.speed = params[10];
            out.speed_decay = params[11];
            out.slope = params[12];
            out.pivot = params[13];
            out.amplitude = params[14];
            out.weight = params[15];
            out.time_offset = params[16];
            out.scale = params[17];
            out.bias = params[18];
            out.ceiling = params[19];
            out.octaves = data[base + 80];
            out.iterations = data[base + 81];
            if (out.octaves > 8 || out.iterations > 8 || out.edge < 0) {
                failure = {"unsupported_layout", "Unsupported particle vector field noise parameters"};
                return false;
            }
            return true;
        }

        bool read_fields(const PackageGraph &graph,
            View wrapper,
            asset::SceneGeometry &scene,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::optional<View> world, rows;
            if (!resolve_world_body(graph, wrapper, world, failure)) {
                return false;
            }
            if (!world) {
                return true;
            }
            WorldWeatherLayout weather;
            std::uint32_t count = 0;
            if (!world_weather_layout(graph, *world, weather, failure) ||
                !world_weather_rows(graph, *world, rows, count, failure)) {
                return false;
            }
            if (!rows) {
                return true;
            }
            const auto &table = *weather.core->child("weather_rows");
            const auto &slot = *table.element->child("weather_state");
            iw_fastfile::ParticleWeather content(count);
            for (std::size_t i = 0; i < count; ++i) {
                std::optional<View> state, refs, poses;
                if (!graph.asset_field(*rows, i * table.stride + slot.offset, slot.kind, state, failure)) {
                    return false;
                }
                if (!state) {
                    continue;
                }
                const auto *layout = world_weather_state_layout(graph, *state, failure);
                ByteSpan data;
                if (!layout || !graph.bytes(*state, data, failure)) {
                    return false;
                }
                const auto &desc = *layout->child("weather_descriptor");
                const auto &effects = *desc.element->child("effects");
                const auto &pose = *desc.element->child("array_20");
                std::uint16_t n;
                if (!u16(data, desc.offset + effects.count_offset, n, failure) ||
                    !graph.resolve(*state, desc.offset + effects.offset, refs, failure) ||
                    !graph.resolve(*state, desc.offset + pose.offset, poses, failure)) {
                    return false;
                }
                if (!n || !refs || !poses) {
                    continue;
                }
                ByteSpan transforms;
                if (!graph.bytes(*poses, transforms, failure)) {
                    return false;
                }
                if (pose.stride != 40 || transforms.size() < 40ull * n || refs->size < 8ull * n) {
                    failure = {"invalid_content", "Incomplete weather vector field arrays"};
                    return false;
                }
                for (std::size_t j = 0; j < n; ++j) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    std::optional<View> field;
                    diagnostics::Failure issue;
                    ParticleField value;
                    if (!graph.asset_field(*refs, j * 8, effects.element->child("effect")->kind, field, issue) ||
                        (field && !decode_field(graph, *field, transforms.subspan(j * 40, 40), value, issue))) {
                        if (!asset::isolatable_content_error(issue.code) &&
                            issue.code != "dependency_index_incomplete") {
                            failure = std::move(issue);
                            return false;
                        }
                        scene.diagnostics.push_back({issue.code, issue.message});
                    } else if (field) {
                        content[i].push_back(value);
                    }
                }
            }
            if (std::ranges::any_of(content, [](const auto &v) {
                return !v.empty();
            })) {
                asset::ProviderPayload payload{"native", "ff.particle_fields", 1};
                constexpr glz::opts options{.format = glz::CBOR};
                if (const auto error = glz::write<options>(content, payload.bytes)) {
                    failure = {"invalid_content", glz::format_error(error, payload.bytes)};
                    return false;
                }
                scene.effect_sources.push_back(std::move(payload));
            }
            return true;
        }

        // COD26 30138022 的启动端取行 +12 三轴、+44 时钟偏移、+48 系统。
        // 保留原始行号。重复引用只能共享定义，不能合并放置。
        bool read_table(const PackageGraph &graph,
            std::uint64_t key,
            const ModelStreamReader &stream,
            MaterialReader *materials,
            asset::SceneGeometry &scene,
            asset::ProviderPayload &result,
            diagnostics::Failure &failure,
            std::stop_token stop,
            SceneModelCoverage target) {
            std::optional<View> root;
            if (!graph.assets_by_name(36, key, root, failure)) {
                return false;
            }
            if (!root) {
                return true;
            }
            std::uint32_t build;
            const auto *layouts = graph.model_layouts(*root, failure, &build);
            if (!layouts) {
                return false;
            }
            const auto *record = layouts->features.roots.contains(36)
                ? layouts->features.root_for_source(36, root->size, build)
                : nullptr;
            const auto *tables = record ? record->child("tables") : nullptr;
            const auto *rows = tables && tables->element ? tables->element->child("rows_08") : nullptr;
            const auto *spatial = tables && tables->element ? tables->element->child("rows_10") : nullptr;
            if (!rows || !spatial || !rows->element || rows->element->wire.size != 72 || rows->count_width != 4 ||
                !rows->element->child("effect")) {
                failure = {"unsupported_layout", "MapFxObjects placement layout unavailable"};
                return false;
            }
            WorldEffects table{key};
            ByteSpan header;
            std::uint64_t tree;
            if (!graph.bytes(*root, header, failure) ||
                !u32(header, tables->offset + rows->count_offset, table.count, failure) ||
                !u64(header, tables->offset + spatial->offset, tree, failure)) {
                return false;
            }
            if (table.count == 0) {
                return true;
            }
            table.spatial = tree != 0;
            std::optional<View> array;
            if (!graph.resolve(*root, tables->offset + rows->offset, array, failure)) {
                return false;
            }
            if (!array || table.count > array->size / 72) {
                failure = {"invalid_content", "MapFxObjects placement array is truncated"};
                return false;
            }
            ByteSpan input;
            if (!graph.bytes(*array, input, failure)) {
                return false;
            }
            const auto asset_slot = rows->element->child("effect")->offset;
            asset::ProviderPayload payload{"native", "ff.world_effects", 1};
            payload.bytes.resize(sizeof(table) + sizeof(EffectPlacement) * table.count);
            std::memcpy(payload.bytes.data(), &table, sizeof(table));
            std::vector<EffectReference> systems;
            for (std::size_t i = 0; i < table.count; ++i) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto row = input.subspan(i * 72, 72);
                EffectPlacement placement;
                std::uint32_t offset;
                if (!u64(row, asset_slot, placement.system, failure) || !u32(row, 44, offset, failure) ||
                    !u32(row, 56, placement.condition, failure) || !f32(row, 40, placement.radius, failure)) {
                    return false;
                }
                placement.system &= fastfile::zone::name_mask;
                if (placement.system && placement.system != fastfile::zone::name_mask) {
                    systems.push_back({*array, i * 72 + asset_slot, placement.system});
                }
                placement.start_offset_ms = std::bit_cast<std::int32_t>(offset);
                placement.threshold = row[60];
                placement.selector = row[62];
                placement.value = row[63];
                placement.disabled = row[64];
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    if (!f32(row, axis * 4, placement.position[axis], failure) ||
                        !f32(row, 12 + axis * 4, placement.angles[axis], failure)) {
                        return false;
                    }
                }
                const auto finite = [](float value) {
                    return std::isfinite(value);
                };
                if (!std::isfinite(placement.radius) || !std::ranges::all_of(placement.position, finite) ||
                    !std::ranges::all_of(placement.angles, finite)) {
                    failure = {"invalid_content", std::format("Nonfinite MapFxObjects placement {}", i)};
                    return false;
                }
                std::memcpy(
                    payload.bytes.data() + sizeof(table) + i * sizeof(placement), &placement, sizeof(placement));
            }
            QCODEX_MEASURE_COUNT(Ff25::EffectPlacements, table.count);
            if (materials) {
                std::vector<std::uint64_t> ids;
                if (!read_particle_definitions(
                        graph, systems, key, *materials, scene, stream, ids, failure, stop, &target)) {
                    return false;
                }
                for (std::size_t i = 0; i < systems.size(); ++i) {
                    const auto row = *systems[i].slot / 72;
                    std::memcpy(payload.bytes.data() + sizeof(table) + row * sizeof(EffectPlacement) +
                            offsetof(EffectPlacement, system),
                        &ids[i],
                        sizeof(ids[i]));
                }
            }
            result = std::move(payload);
            return true;
        }
    }

    bool read_world_effects(const fastfile::PackageGraph &graph,
        View wrapper,
        std::uint64_t world_key,
        const ModelStreamReader &stream,
        MaterialReader *materials,
        asset::SceneGeometry &scene,
        diagnostics::Failure &failure,
        std::stop_token stop,
        SceneModelCoverage target) {
        const auto primary = world_key & fastfile::zone::name_mask;
        auto entities = name_exchange::OrdinaryAssetNameHash::from_stem(primary);
        for (const auto byte : std::string_view("_entities")) {
            entities.append(byte);
        }
        for (const auto key : {primary, entities.key()}) {
            asset::ProviderPayload payload;
            diagnostics::Failure lookup;
            if (!read_table(graph, key, stream, materials, scene, payload, lookup, stop, target)) {
                if (!asset::isolatable_content_error(lookup.code) && lookup.code != "dependency_index_incomplete" &&
                    lookup.code != "ambiguous_dependency") {
                    failure = std::move(lookup);
                    return false;
                }
                scene.diagnostics.push_back({lookup.code, lookup.message});
            } else if (!payload.bytes.empty()) {
                scene.effect_sources.push_back(std::move(payload));
            }
        }
        if (materials) {
            diagnostics::Failure issue;
            if (!scene.effect_sources.empty() && !read_fields(graph, wrapper, scene, issue, stop)) {
                if (!asset::isolatable_content_error(issue.code) && issue.code != "dependency_index_incomplete") {
                    failure = std::move(issue);
                    return false;
                }
                scene.diagnostics.push_back({issue.code, issue.message});
            }
            const auto &images = materials->effect_images();
            scene.effect_images.assign(images.begin(), images.end());
        }
        return true;
    }
}
