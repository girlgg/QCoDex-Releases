#include "ebx.hpp"
#include "cloth.hpp"
#include "depot.hpp"
#include "local_lighting.hpp"
#include "transform.hpp"

#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <format>
#include <numbers>
#include <set>
#include <tuple>
#include <utility>

namespace qcodex::asset_readers::frostbite {
    namespace {
        constexpr auto menu_layer_type = "native:frostbite:ebx:4af56ba03807a43f4b89e684fa831844";

        struct Document {
            Body body;
            Ebx ebx;
        };

        /** @brief 已逐指令核验的表现程序布局。偏移仅适用于完全匹配的原始资源。 */
        struct TrackMotionProgram {
            std::string_view file, sha256, author_sha256;
            std::size_t scale, drive_divisor, origin, left_point;
            // 原编译图按左导向轮、左驱动轮、右导向轮、右驱动轮执行覆盖。
            std::array<std::uint32_t, 4> wheel_inputs;
            // 原始碰撞长度常数，以及左右负重轮的首组 wheel、track、arm 输入。
            std::size_t clearance, extension, bump;
            std::uint32_t road_wheels;
            std::array<std::uint32_t, 2> suspension_inputs;
            // 已核验的负重轮局部摆动上下限，单位为度。
            std::size_t wobble_minimum, wobble_maximum;
        };
        constexpr std::array track_motion_programs{
            TrackMotionProgram{"4b35ef156bc0f845bda548fea3040b95",
                "ce6ac072ae5e6ec53a3ec484146f9ec63e684e9c6f446f338284903955a3ad74",
                "6bd86ea1084d22ba5b849794cf9ffcc147b55134e992f452a4ffa973e314d56f",
                768 + 2572,
                768 + 2580,
                0,
                0,
                {208, 232, 688, 712},
                768 + 2584,
                768 + 2588,
                768 + 2592,
                6,
                {256, 736},
                768 + 2608,
                768 + 2604},
            TrackMotionProgram{"794c8bc6d4d6db45ac064bcc1035f5c8",
                "8979e686c53d0498aa934c4a35cda14f5b91205ce121dd641cb2ad973a66c7d4",
                "31b753b1457564c4d216f7bdec867f59317ff242cbf4be85bc69f2218613f390",
                832 + 2956,
                832 + 2964,
                832 + 64,
                832 + 80,
                {240, 264, 792, 816},
                832 + 2972,
                832 + 2976,
                832 + 2976,
                7,
                {288, 840},
                832 + 2992,
                832 + 2988}};

        /** @brief 编译输入所引用的原始 GameplayBone，以及显式选择骨架时的 SkeletonID 字段。 */
        struct TrackBoneSource {
            std::size_t selector_field = 0;
            std::size_t bone_field = 0;
        };

        /** @brief 已认证表现图中的原输入表位置。借用图文档。 */
        struct TrackMotionSources {
            const Document *graph = nullptr;
            std::size_t resource_field = 0;
        };

        /** @brief 原独立角度及最近一次实际执行骨骼覆盖的步号。 */
        struct TrackWheelRotation {
            float angle = 0.0f;
            std::size_t step = 0;
        };

        /** @brief 最近一次执行负重轮覆盖的实体输入和原履带侧别角度，时间序号从 1 开始。 */
        struct RoadWheelReplay {
            asset::VehicleRoadWheelState state;
            std::array<float, 2> track_angles;
            std::size_t step;
        };

        /** @brief 当前回放帧的材质相位与各写入路径的时间状态。 */
        struct TrackMotionFrame {
            std::array<float, 2> phases;
            std::array<TrackWheelRotation, 4> wheels;
            std::optional<RoadWheelReplay> road_wheels;
        };

        /** @brief 原骨架中解析的关节序号及其 GameplayBone 发生项的原始哈希。 */
        struct TrackSuspensionJoint {
            std::uint16_t index;
            std::uint32_t marker;
        };

        /** @brief 一个已选车身或履带实例的原骨架及局部变化。共享骨架资源的实例各自蒙皮。 */
        struct VehicleBonePose {
            const Document *rig = nullptr;
            std::size_t root = 0;
            std::size_t variant = 0;
            std::size_t cache_id = 0;
            MeshReferenceTransforms deltas;
        };

        /** @brief 原表现图中使用的 X 轴局部旋转。 */
        asset::SceneTransform track_rotation_x(float angle) {
            const float cosine = std::cos(angle), sine = std::sin(angle);
            auto delta = identity;
            delta[5] = delta[10] = cosine;
            delta[6] = sine;
            delta[9] = -sine;
            return delta;
        }

        /** @brief 重放原负重轮均匀随机路径，UInt32 加法保留原寄存器折返。 */
        float road_wheel_random(std::uint32_t marker, std::uint32_t entity_seed) {
            std::uint32_t state = (marker + entity_seed + 0x759dc150u) & 0x7fffffffu;
            state = std::max(state, 1u);
            for (const std::uint32_t factor : {0x5e30u, 0x661fu}) {
                const auto low = (state & 0xffffu) * factor;
                const auto high = (state >> 16) * factor + (low >> 16);
                state = ((high & 0x7fffu) << 16) + (high >> 15) + (low & 0xffffu) + 0x80000001u;
                state += (state & 0x80000000u) ? 0x7fffffffu : 0u;
            }
            const auto fraction = ((state | 0x80u) >> 7) + 1;
            return static_cast<float>(fraction) * 0x1p-24f;
        }

        /** @brief 计算原图在车体速度分支读取的投影速率。 */
        float track_body_rate(
            const asset::VehicleTrackBodyMotion &motion, const asset::Vec3 &origin, asset::Vec3 point, float scale) {
            for (std::size_t i = 0; i < point.size(); ++i) {
                point[i] -= origin[i];
            }
            const auto &omega = motion.angular_velocity;
            const auto &linear = motion.linear_velocity;
            const auto &forward = motion.forward;
            const float x = (omega[1] * point[2] - omega[2] * point[1]) + linear[0];
            const float y = (omega[2] * point[0] - omega[0] * point[2]) + linear[1];
            const float z = (omega[0] * point[1] - omega[1] * point[0]) + linear[2];
            return ((x * forward[0] + y * forward[1]) + z * forward[2]) / scale;
        }

        /** @brief 原表现程序的 Float32 角度折返。保留原 fmodf 输入和正负分支。 */
        float wrap_track_angle(float angle) {
            constexpr auto pi = std::bit_cast<float>(0x40490fdbu);
            constexpr auto two_pi = std::bit_cast<float>(0x40c90fdbu);
            constexpr auto three_pi = std::bit_cast<float>(0x4116cbe4u);
            if (angle >= 0.0f) {
                const float remainder = std::fmod(angle + pi, two_pi);
                const float reduced = remainder - pi;
                return reduced >= 0.0f ? reduced : remainder + pi;
            }
            const float remainder = std::fmod(angle - pi, two_pi);
            const float reduced = remainder + pi;
            return reduced >= 0.0f ? reduced : remainder + three_pi;
        }

        /** @brief 从参考状态重放各侧原材质相位以及导向轮和驱动轮的独立角度。 */
        bool replay_track_motion(const TrackMotionProgram &program,
            View bytes,
            std::span<const asset::VehicleTrackMotionStep> steps,
            TrackMotionFrame &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto original_float = [&](std::size_t at) {
                return std::bit_cast<float>(little<std::uint32_t>(bytes, at));
            };
            const auto original_vector = [&](std::size_t at) -> asset::Vec3 {
                return {original_float(at), original_float(at + 4), original_float(at + 8)};
            };
            if (!contains(bytes, program.scale, 4) || !contains(bytes, program.drive_divisor, 4) ||
                (program.origin &&
                    (!contains(bytes, program.origin, 12) || !contains(bytes, program.left_point, 12)))) {
                return invalid_content(failure, "The Frostbite track motion program lacks its original constants");
            }
            const float scale = original_float(program.scale);
            const float drive_divisor = original_float(program.drive_divisor);
            std::array<float, 2> angles{};
            std::size_t ordinal = 0;
            for (const auto &step : steps) {
                ++ordinal;
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (!std::isfinite(step.delta_seconds) || step.delta_seconds < 0.0f) {
                    failure = {"invalid_preview", "Track motion time must be finite and nonnegative"};
                    return false;
                }
                std::array<float, 2> rates;
                if (const auto *wheel = std::get_if<std::array<float, 2>>(&step.motion)) {
                    rates = *wheel;
                } else {
                    if (!program.origin) {
                        return unavailable_content(
                            failure, "The original track motion graph declares only wheel rates");
                    }
                    const auto &body = std::get<asset::VehicleTrackBodyMotion>(step.motion);
                    const auto origin = original_vector(program.origin);
                    const auto left = original_vector(program.left_point);
                    const asset::Vec3 right{-left[0], left[1], left[2]};
                    rates = {track_body_rate(body, origin, left, scale), track_body_rate(body, origin, right, scale)};
                }
                for (std::size_t side = 0; side < angles.size(); ++side) {
                    const float scaled = rates[side] * scale;
                    const float guide_rate = scaled / scale;
                    const float delta = guide_rate * step.delta_seconds;
                    const float angle = angles[side] + delta;
                    if (!std::isfinite(angle)) {
                        failure = {"invalid_preview", "Track motion exceeds the finite range of the original graph"};
                        return false;
                    }
                    angles[side] = wrap_track_angle(angle);
                    auto &guide = output.wheels[2 * side];
                    if (guide_rate != 0.0f) {
                        guide = {wrap_track_angle(guide.angle + delta), ordinal};
                    }
                    const float drive_rate = scaled / drive_divisor;
                    auto &drive = output.wheels[2 * side + 1];
                    if (drive_rate != 0.0f) {
                        const float drive_angle = drive.angle + drive_rate * step.delta_seconds;
                        if (!std::isfinite(drive_angle)) {
                            failure = {
                                "invalid_preview", "Drive wheel motion exceeds the finite range of the original graph"};
                            return false;
                        }
                        drive = {wrap_track_angle(drive_angle), ordinal};
                    }
                }
                if (step.road_wheel_state) {
                    const auto &state = *step.road_wheel_state;
                    if (std::ranges::any_of(state.side_health, [](float health) {
                        return !std::isfinite(health) || health < 0.0f || health > 1.0f;
                    })) {
                        failure = {"invalid_preview", "Road wheel side health must be finite and in [0, 1]"};
                        return false;
                    }
                    output.road_wheels.emplace(state, angles, ordinal);
                }
            }
            constexpr auto two_pi = std::bit_cast<float>(0x40c90fdbu);
            for (std::size_t side = 0; side < angles.size(); ++side) {
                const float phase = angles[side] / two_pi;
                output.phases[side] = phase == 1.0f ? 0.0f : phase;
            }
            return true;
        }

        struct UnresolvedPlacement {
            diagnostics::Failure cause;
            std::string sample_asset;
            std::size_t count = 0;
        };

        struct SceneMesh {
            std::vector<std::uint32_t> indices;
            std::optional<diagnostics::Failure> unavailable;
            bool source_space = false;
            bool part_reference = false;
            bool used_equipment_pose = false;
            bool used_character_bind = false;
            bool used_vehicle_bind = false;
            bool used_track_phase = false;
        };

        /** @brief 本模型包部件已准备的布料参考姿态，按原始字段标识缓存。 */
        struct ClothModelPart {
            std::size_t field = 0;
            ClothReference reference;
        };

        struct ModelGroupSource {
            const Document &document;
            std::size_t object;
        };

        /** @brief 第三人称模型包的原始资源和参考姿态选择。 */
        enum class BundleReference {
            equipment,
            vehicle,
            character
        };

        /** @brief 网格放置的原始材质作用域及经核验的变体选择值。 */
        struct PlacementMaterialSource {
            const asset::AssetRef &group;
            std::optional<std::uint32_t> selector;
            std::optional<diagnostics::Failure> selector_failure;
            std::string selector_asset;
        };

        bool placed_reference(std::string_view type, std::string_view signature) {
            return (type == "a9a6a6ad0d73a898e77c534f52b03d78" &&
                       (signature == "ec6b85c4" || signature == "27e8bc58")) ||
                (type == "117c746e0f2b24f790846b609eb8dd3e" && signature == "b4e93fde") ||
                (type == "87df0c21640a312e038024ee05978e3c" && signature == "dc300236");
        }

        /** @brief 展开源声明的有序对象、URI 图层、显式静态组和已核验的模型放置链。 */
        class SceneRead {
        public:
            SceneRead(ContentRead &content,
                const asset::SceneReadOptions &options,
                const asset::AssetRef &root_asset,
                asset::SceneGeometry &scene,
                asset::AppearanceData *appearance)
                : content(content), options(options), root_asset(root_asset), scene(scene), appearance(appearance),
                  bundle_materials(content, options.image_options, root_asset) {}

            bool root(diagnostics::Failure &failure) {
                const auto &ref = root_asset;
                if (options.read_progress) {
                    options.read_progress({asset::GeometryReadPhase::source, 0, 1, {}});
                }
                Document document;
                if (!content.root(ref, document.body, failure) || !parse(document, failure)) {
                    return false;
                }
                if (document.ebx.objects.empty()) {
                    return invalid_content(failure, "Frostbite scene has no declared root object");
                }
                scene.source_units_per_meter = source_units_per_meter;
                scene.source_up_axis = asset::SourceUpAxis::positive_y;
                scene.logical_key = ref.native_key.value_or(ref.asset_id);
                prefab_reference_geometry = ref.type_id == prefab_type || ref.type_id == character_asset_type ||
                    ref.type_id == equipment_asset_type || ref.type_id == vehicle_blueprint_type;
                if (options.vehicle_context && ref.type_id != vehicle_blueprint_type) {
                    failure = {"scene_vehicle_context_unavailable",
                        "An original Frostbite vehicle context requires its vehicle blueprint"};
                    return false;
                }
                if (options.vehicle_track_phases &&
                    (ref.type_id != vehicle_blueprint_type || !appearance ||
                        !std::ranges::all_of(*options.vehicle_track_phases, [](float phase) {
                    return std::isfinite(phase) && phase >= 0.0f && phase < 1.0f;
                }))) {
                    failure = {"scene_track_phase_unavailable",
                        "Track phases require an original Frostbite vehicle and a valid material preparation request"};
                    return false;
                }
                if (!options.vehicle_track_motion.empty() &&
                    (ref.type_id != vehicle_blueprint_type || !appearance || options.vehicle_track_phases)) {
                    failure = {"scene_track_motion_unavailable",
                        "Track motion requires an original Frostbite vehicle with material preparation and no explicit phases"};
                    return false;
                }
                if (ref.type_id == world_type || ref.type_id == layer_type) {
                    mode_ordinal = options.mode_ordinal;
                }
                scene.partitions.push_back({document.body.name, ref.payload});
                world_document = ref.type_id == world_type ? &document : nullptr;
                if (options.environment_member) {
                    if (!world_document || !options.images) {
                        failure = {"scene_environment_unavailable",
                            "An explicit Frostbite environment requires a world with image preparation enabled"};
                        return false;
                    }
                    if (!world_sky(document, failure)) {
                        return false;
                    }
                }
                if (!options.character_patch_bundles.empty()) {
                    if (ref.type_id != character_asset_type || !appearance || !options.images) {
                        failure = {"scene_variant_unavailable",
                            "Frostbite patch bundles require a character scene with image preparation enabled"};
                        return false;
                    }
                    if (!bundle_materials.character_patches(options.character_patch_bundles, failure)) {
                        return false;
                    }
                    for (const auto &uri : options.character_patch_bundles) {
                        scene.diagnostics.push_back({"character_selected_patch_bundle",
                            std::format("Original patch bundle {} is selected.", uri)});
                    }
                }
                if (options.read_progress) {
                    options.read_progress({asset::GeometryReadPhase::placements, 0, {}, document.body.name});
                }
                if (!visit(document, document.ebx.object(0), identity, failure)) {
                    return false;
                }
                if (mode_ordinal && !selected_mode) {
                    failure = {"scene_mode_unavailable", "Frostbite scene has no verified GameMode declaration"};
                    return false;
                }
                if (world_document && !options.environment_member) {
                    diagnostics::Failure environment_failure;
                    if (!world_sky(document, environment_failure)) {
                        if (content.stop().stop_requested()) {
                            failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        scene.sky_issue = asset::DataDiagnostic{environment_failure.code, environment_failure.message};
                    }
                }
                if (world_document && appearance) {
                    bind_sky_fade();
                }
                std::size_t prepared_terrain = 0;
                for (const auto &entry : deferred_terrain) {
                    if (options.read_progress) {
                        options.read_progress({asset::GeometryReadPhase::surfaces,
                            prepared_terrain,
                            deferred_terrain.size(),
                            entry.document->body.name});
                    }
                    partition = entry.partition;
                    if (!terrain(*entry.document, entry.object, entry.placement, failure)) {
                        return false;
                    }
                    ++prepared_terrain;
                }
                if (scene.meshes.empty()) {
                    return unavailable_content(failure, "No supported static mesh placement in this Frostbite scene");
                }
                scene.diagnostics.push_back({"partial_scene",
                    std::format(
                        "Frostbite source-static view: {} placements, {} unhandled source objects, {} unavailable mesh placements, {} mode-filtered layers",
                        scene.instances.size(),
                        unhandled,
                        unavailable,
                        filtered_layers)});
                if (selected_mode) {
                    scene.diagnostics.push_back({"source_game_mode", *selected_mode});
                }
                if (scene.local_lighting && !scene.local_lighting->point_lights.empty()) {
                    const auto &lights = scene.local_lighting->point_lights;
                    const auto spots = std::ranges::count_if(lights, [](const auto &light) {
                        return light.cone.has_value();
                    });
                    scene.diagnostics.push_back({"frostbite_local_point_light_partial",
                        std::format(
                            "{} original point lights and {} punctual spot lights provide static direct illumination "
                            "with the source distance and cone falloff. {} lights use a verified original IES profile. "
                            "Other profile modes, native shadows, camera fade and runtime overrides remain unresolved.",
                            lights.size() - spots,
                            spots,
                            std::ranges::count_if(lights, [](const auto &light) {
                        return light.profile.has_value();
                    }))});
                }
                if (disabled_reference_defaults) {
                    scene.diagnostics.push_back({"source_reference_defaults",
                        std::format(
                            "{} references are disabled by their original file property. Runtime property overrides are unresolved.",
                            disabled_reference_defaults)});
                }
                if (empty_reference_factories) {
                    scene.diagnostics.push_back({"source_reference_empty_factory",
                        std::format(
                            "{} references return no object with their original creation mode 2 and filter 255.",
                            empty_reference_factories)});
                }
                if (deferred_reference_factories) {
                    scene.diagnostics.push_back({"source_reference_deferred_factory",
                        std::format("{} original mode 1 reference wrappers have no child at initialization. "
                                    "Event-driven creation remains unresolved.",
                            deferred_reference_factories)});
                }
                for (const auto &[mode, result] : reflection_sources) {
                    scene.diagnostics.push_back({"frostbite_reflection_volume_sources",
                        std::format(
                            "Original reflection mode {}: {} placed components; {} of {} cubemap inputs and {} of {} rveg inputs resolved. "
                            "Native candidate selection, cube filtering and reflection lighting remain unresolved.",
                            mode,
                            result.placements,
                            result.cubes_resolved,
                            result.cubes_declared,
                            result.data_resolved,
                            result.data_declared)});
                }
                for (const auto &[layout, count] : unhandled_layouts) {
                    scene.diagnostics.push_back(
                        {"unhandled_scene_layout", std::format("{} placements of {}", count, layout)});
                }
                for (const auto &record : unavailable_causes) {
                    scene.diagnostics.push_back({record.cause.code,
                        localization::Text(
                            std::format("{} mesh placements, source asset {}. ", record.count, record.sample_asset)) +
                            record.cause.message});
                }
                for (const auto &[code, unresolved] : unresolved_depth_sections) {
                    scene.diagnostics.push_back({"frostbite_camera_depth_unresolved",
                        localization::Text(
                            std::format("{} candidate depth sections were omitted ({}). Source asset {}. ",
                                unresolved.count,
                                code,
                                unresolved.sample_asset)) +
                            unresolved.cause.message});
                }
                if (source_space_placements) {
                    scene.diagnostics.push_back({"skin_palette_unresolved",
                        std::format(
                            "{} model placements use authored reference geometry. The active skin palettes are unresolved.",
                            source_space_placements)});
                }
                if (reference_part_placements) {
                    scene.diagnostics.push_back({"part_selection_unresolved",
                        std::format("{} placements use authored part geometry. Active part selection is unresolved.",
                            reference_part_placements)});
                }
                if (character_bind_placements) {
                    scene.diagnostics.push_back({"character_reference_pose",
                        std::format("{} placements use their complete original primary bind palette.",
                            character_bind_placements)});
                }
                if (vehicle_bind_placements) {
                    scene.diagnostics.push_back({"vehicle_reference_pose",
                        std::format("{} vehicle part placements use their complete original primary bind palette.",
                            vehicle_bind_placements)});
                }
                if (character_bind_override_parts) {
                    scene.diagnostics.push_back({"character_bind_overrides",
                        std::format("{} model parts have matching original local and inverse bind overrides.",
                            character_bind_override_parts)});
                }
                if (options.read_progress) {
                    options.read_progress({asset::GeometryReadPhase::verification, 0, {}, document.body.name});
                }
                return scene.validate(failure);
            }

        private:
            /** @brief 地形和经所选模式过滤的原始地形贴花放置在同一个场景读取期内准备。 */
            struct DeferredTerrain {
                const Document *document;
                std::size_t object;
                asset::SceneTransform placement;
                std::uint32_t partition;
            };

            /** @brief 只统计当前地图经过原始创建条件的实际反射组件及其来源。 */
            struct ReflectionVolumeSources {
                std::size_t placements = 0, cubes_declared = 0, cubes_resolved = 0, data_declared = 0,
                            data_resolved = 0;
            };

            void unhandled_object(const Document &document, std::size_t object) {
                ++unhandled;
                ++unhandled_layouts[document.ebx.type(object) + "/" + document.ebx.signature(object)];
            }

            bool parse(Document &document, diagnostics::Failure &failure) {
                if (!document.ebx.parse(document.body.bytes, failure)) {
                    return false;
                }
                return document.body.ref.native_key == hex_bytes(document.ebx.file_guid) ||
                    invalid_content(failure, "Frostbite scene dependency has a different file GUID");
            }

            bool follow(const Document &owner,
                std::size_t field,
                const Document *&output,
                std::size_t &object,
                diagnostics::Failure &failure) {
                if (owner.ebx.registered(owner.ebx.pointers, field) &&
                    !owner.ebx.registered(owner.ebx.import_offsets, field)) {
                    output = &owner;
                    return owner.ebx.internal(field, object, failure);
                }
                View ids;
                if (!owner.ebx.external(field, ids, failure)) {
                    return false;
                }
                const auto key = hex_bytes(ids.first(16));
                const auto cache_key = std::tuple{owner.body.ref.source_path, owner.body.ref.object_key, key};
                auto found = documents.find(cache_key);
                if (found == documents.end()) {
                    Document document;
                    if (!content.body(owner.body.ref, {}, key, document.body, failure) || !parse(document, failure)) {
                        return false;
                    }
                    found = documents.emplace(cache_key, std::move(document)).first;
                }
                output = &found->second;
                return output->ebx.export_object(ids.last(16), object, failure);
            }

            /** @brief 核验本次场景放置的两处原始反射引用。 */
            bool reflection_volume_sources(
                const Document &document, std::size_t object, diagnostics::Failure &failure) {
                using Component = ReflectionVolumeComponent;
                const auto bytes = document.ebx.bytes.first(document.ebx.data_end);
                if (!contains(bytes, object, Component::mode_offset + 4)) {
                    unhandled_object(document, object);
                    return true;
                }
                auto &row = reflection_sources[little<std::uint32_t>(bytes, object + Component::mode_offset)];
                ++row.placements;
                for (const auto &[offset, expected, declared, resolved] :
                    {std::tuple{Component::texture_offset,
                         reflection_volume_texture_asset_type,
                         &ReflectionVolumeSources::cubes_declared,
                         &ReflectionVolumeSources::cubes_resolved},
                        std::tuple{Component::data_offset,
                            reflection_volume_data_asset_type,
                            &ReflectionVolumeSources::data_declared,
                            &ReflectionVolumeSources::data_resolved}}) {
                    const auto field = object + offset;
                    if (!little<std::uint32_t>(bytes, field)) {
                        continue;
                    }
                    ++(row.*declared);
                    if (!document.ebx.registered(document.ebx.import_offsets, field)) {
                        continue;
                    }
                    diagnostics::Failure issue;
                    const Document *target;
                    std::size_t linked;
                    if (!follow(document, field, target, linked, issue)) {
                        if (content.stop().stop_requested() || issue.code == "source_changed") {
                            failure = std::move(issue);
                            return false;
                        }
                        continue;
                    }
                    if (target->body.ref.type_id == expected && linked == target->ebx.object(0)) {
                        ++(row.*resolved);
                    }
                }
                return true;
            }

            bool visit(const Document &document,
                std::size_t object,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure,
                std::optional<PlacementMaterialSource> material = {}) {
                if (content.stop().stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (ancestry.size() == 128 ||
                    std::ranges::find(ancestry, std::pair{document.body.ref.asset_id, object}) != ancestry.end()) {
                    return invalid_content(failure, "Frostbite scene has a cyclic or unbounded source placement path");
                }
                ancestry.emplace_back(document.body.ref.asset_id, object);
                const auto ok = node(document, object, placement, failure, material);
                ancestry.pop_back();
                if (ok && options.read_progress && scene.instances.size() >= reported_placements + 128) {
                    reported_placements = scene.instances.size();
                    options.read_progress(
                        {asset::GeometryReadPhase::placements, reported_placements, {}, document.body.name});
                }
                return ok;
            }

            /** @brief 沿 LevelData 读取原预设的太阳输入，并按请求解码参考天空图像。 */
            bool world_sky(const Document &level, diagnostics::Failure &failure) {
                View members;
                if (!level.ebx.array(level.ebx.object(0) + 80, 8, members, failure)) {
                    return false;
                }
                std::vector<std::pair<const Document *, std::size_t>> sky_components;
                std::vector<std::pair<const Document *, std::size_t>> light_components;
                std::vector<std::pair<const Document *, std::size_t>> fog_components;
                std::vector<std::size_t> candidate_members;
                for (std::size_t n = 0; n < members.size(); n += 8) {
                    if ((options.environment_member && *options.environment_member != n / 8) ||
                        !little<std::uint64_t>(members, n)) {
                        continue;
                    }
                    const auto field = members.data() - level.ebx.bytes.data() + n;
                    if (level.ebx.registered(level.ebx.import_offsets, field)) {
                        continue;
                    }
                    std::size_t actor;
                    if (!level.ebx.internal(field, actor, failure)) {
                        return false;
                    }
                    if (level.ebx.type(actor) != "391c799cc48f87b7d7a13982f139c621" ||
                        level.ebx.signature(actor) != "57ffe3b7") {
                        continue;
                    }
                    const Document *profile;
                    std::size_t preset;
                    if (!follow(level, actor + 112, profile, preset, failure)) {
                        return false;
                    }
                    if (profile->ebx.type(preset) != "aee1eea628afc38fe224e3fdd35d126a" ||
                        profile->ebx.signature(preset) != "07c8a00d") {
                        return unavailable_content(failure, "Frostbite sky preset has an unverified layout");
                    }
                    std::size_t parameters;
                    View components;
                    if (!profile->ebx.internal(preset + 104, parameters, failure)) {
                        return false;
                    }
                    if (profile->ebx.type(parameters) != "082d095d79d163e840e20941339db9c4" ||
                        profile->ebx.signature(parameters) != "91e8b903") {
                        return unavailable_content(
                            failure, "Frostbite sky preset parameters have an unverified layout");
                    }
                    if (!profile->ebx.array(parameters + 96, 8, components, failure)) {
                        return false;
                    }
                    for (std::size_t i = 0; i < components.size(); i += 8) {
                        if (!little<std::uint64_t>(components, i)) {
                            continue;
                        }
                        std::size_t component;
                        if (!profile->ebx.internal(
                                components.data() - profile->ebx.bytes.data() + i, component, failure)) {
                            return false;
                        }
                        const auto type = profile->ebx.type(component);
                        const auto signature = profile->ebx.signature(component);
                        if (type == "f82fb55f7e6ad3013bce84056a2882a8" && signature == "a7b12ab1") {
                            sky_components.emplace_back(profile, component);
                            candidate_members.push_back(n / 8);
                        } else if (type == "1af6b3f8ef7364f2482b6552a2b0d81f" && signature == "a1a0085a") {
                            light_components.emplace_back(profile, component);
                        } else if (type == "f8bab98aa155f7c01f6aa168c4566155") {
                            fog_components.emplace_back(profile, component);
                        }
                    }
                }
                sky_fade_transmission = constant_sky_fade(sky_components, fog_components);
                diagnostics::Failure light_failure;
                if (!sky_components.empty() && !world_sun(sky_components, light_components, light_failure)) {
                    scene.diagnostics.push_back({light_failure.code, light_failure.message});
                }
                if (!options.images) {
                    return true;
                }
                if (sky_components.size() != 1) {
                    if (!candidate_members.empty()) {
                        std::string candidates;
                        for (const auto index : candidate_members) {
                            if (!candidates.empty()) {
                                candidates += ", ";
                            }
                            candidates += std::to_string(index);
                        }
                        scene.diagnostics.push_back({"frostbite_environment_members",
                            std::format("Original world members with a procedural sky: {}.", candidates)});
                    }
                    failure = {options.environment_member ? "scene_environment_unavailable" : "unsupported_content",
                        std::format(
                            "The Frostbite environment selection resolves {} procedural sky components; it requires one.",
                            sky_components.size())};
                    return false;
                }
                const auto [profile, component] = sky_components.front();
                if (!panorama_sky(*profile, component, failure)) {
                    return false;
                }
                scene.diagnostics.push_back({"frostbite_selected_environment_member",
                    std::format(
                        "Original world member {} supplies the panorama reference.", candidate_members.front())});
                return true;
            }

            /** @brief 从各原始 Fog 资料读取零上界 SkyFade 曲线的共同透射值。 */
            static std::optional<float> constant_sky_fade(
                std::span<const std::pair<const Document *, std::size_t>> skies,
                std::span<const std::pair<const Document *, std::size_t>> fogs) {
                std::optional<float> reference;
                for (const auto &sky : skies) {
                    const auto matches = [&](const auto &fog) {
                        return fog.first == sky.first;
                    };
                    const auto source = std::ranges::find_if(fogs, matches);
                    if (source == fogs.end() ||
                        std::ranges::find_if(std::next(source), fogs.end(), matches) != fogs.end()) {
                        return {};
                    }
                    const auto &[profile, component] = *source;
                    const auto bytes = profile->ebx.bytes.first(profile->ebx.data_end);
                    if (profile->ebx.signature(component) != "fd7657b3" || !contains(bytes, component, 616)) {
                        return {};
                    }
                    const auto fog_float = [&](std::size_t offset) {
                        return std::bit_cast<float>(little<std::uint32_t>(bytes, component + offset));
                    };
                    const auto end = fog_float(540);
                    const auto start = fog_float(564);
                    const auto clamp = fog_float(612);
                    if (!std::isfinite(start) || !std::isfinite(end) || !std::isfinite(end - start) || end <= start ||
                        clamp != 0.0f) {
                        return {};
                    }
                    for (std::size_t i = 0; i < 4; ++i) {
                        if (!std::isfinite(fog_float(352 + i * 4))) {
                            return {};
                        }
                    }
                    const auto transmission = 1.0f - std::clamp(fog_float(364), 0.0f, 1.0f);
                    if (reference && *reference != transmission) {
                        return {};
                    }
                    reference = transmission;
                }
                return reference;
            }

            /** @brief 将地图 Fog 的已核验常量透射交给使用 SkyFadeSampler 的原生前向材质。 */
            void bind_sky_fade() {
                std::size_t contrails = 0;
                std::size_t hair_cards = 0;
                for (auto &material : appearance->materials) {
                    if (!material.adaptation) {
                        continue;
                    }
                    auto &candidate = material.adaptation->candidates[material.adaptation->selected];
                    if (!candidate.instance) {
                        continue;
                    }
                    const auto &algorithm = candidate.instance->algorithm;
                    if (algorithm == contrail_algorithm) {
                        ++contrails;
                    } else if (algorithm == hair_algorithm) {
                        ++hair_cards;
                    } else {
                        continue;
                    }
                    if (sky_fade_transmission) {
                        candidate.instance->params.insert_or_assign("sky_fade", std::vector{*sky_fade_transmission});
                    } else {
                        candidate.support.issues.push_back({material::IssueSeverity::warning,
                            "algorithm",
                            "unsupported_native_sky_fade",
                            "coverage",
                            "The material uses the initial sky fade reference. The selected world has no verified common constant Fog curve."});
                    }
                }
                if (contrails != 0 && sky_fade_transmission) {
                    scene.diagnostics.push_back({"frostbite_contrail_sky_fade",
                        std::format("{} contrail material(s) use the common original Fog transmission {}.",
                            contrails,
                            *sky_fade_transmission)});
                }
                if (hair_cards != 0 && sky_fade_transmission) {
                    scene.diagnostics.push_back({"frostbite_hair_sky_fade",
                        std::format("{} hair card material(s) use the common original Fog transmission {}.",
                            hair_cards,
                            *sky_fade_transmission)});
                }
            }

            /** @brief 原始天空候选的方向光均相同时可独立准备静态太阳，图片预设仍由天空选择。 */
            bool world_sun(std::span<const std::pair<const Document *, std::size_t>> skies,
                std::span<const std::pair<const Document *, std::size_t>> lights,
                diagnostics::Failure &failure) {
                std::optional<asset::SceneDirectionalLight> reference;
                for (const auto &sky : skies) {
                    const auto matches = [&](const auto &light) {
                        return light.first == sky.first;
                    };
                    const auto source = std::ranges::find_if(lights, matches);
                    if (source == lights.end() ||
                        std::ranges::find_if(std::next(source), lights.end(), matches) != lights.end()) {
                        return unavailable_content(
                            failure, "The original panorama profile has no unique OutdoorLight component.");
                    }
                    asset::SceneDirectionalLight light;
                    if (!directional_reference(*source->first, source->second, light, failure)) {
                        return false;
                    }
                    if (!reference) {
                        reference = std::move(light);
                    } else {
                        if (reference->direction != light.direction || reference->linear_rgb != light.linear_rgb ||
                            reference->intensity != light.intensity) {
                            return unavailable_content(
                                failure, "Original panorama profiles disagree on their authored sun settings.");
                        }
                        if (reference->disk != light.disk) {
                            reference->disk.reset();
                        }
                    }
                }
                if (reference && !reference->disk) {
                    scene.diagnostics.push_back({"frostbite_outdoor_light_disk_unavailable",
                        "Original panorama profiles have no common verified SunAngularRadius and SunSpecularScale."});
                }
                scene.directional_light = std::move(reference);
                scene.diagnostics.push_back({"frostbite_outdoor_light_partial",
                    skies.size() == 1
                        ? "Original sun direction, color and intensity are prepared as a static reference. Native exposure, cloud shadows and layered light overrides remain unresolved."
                        : "The original panorama profiles share identical sun direction, color and intensity. The common static sun is prepared. Panorama selection, native exposure, cloud shadows and layered light overrides remain unresolved."});
                return true;
            }

            /** @brief 读取原始 OutdoorLight 授权的静态太阳方位、照度和圆盘参数。 */
            bool directional_reference(const Document &profile,
                std::size_t component,
                asset::SceneDirectionalLight &output,
                diagnostics::Failure &failure) {
                const auto bytes = profile.ebx.bytes.first(profile.ebx.data_end);
                if (!contains(bytes, component, 464)) {
                    return invalid_content(failure, "Frostbite OutdoorLight component exceeds its source");
                }
                // 14832ff50 的 Enable 和 145fb8750 的原始双角度分支。
                if (bytes[component + 0x1b4] != 1 || bytes[component + 0x1bd] != 0) {
                    return unavailable_content(failure, "Frostbite OutdoorLight uses an inactive or unverified mode");
                }
                const auto real = [&](std::size_t field) {
                    return std::bit_cast<float>(little<std::uint32_t>(bytes, component + field));
                };
                constexpr auto radians_per_degree = std::numbers::pi_v<float> / 180;
                const float azimuth = real(0x188) * radians_per_degree;
                const float elevation = real(0x120) * radians_per_degree;
                asset::SceneDirectionalLight light;
                light.source = profile.body.ref;
                light.linear_rgb = {real(0xb0), real(0xb4), real(0xb8)};
                light.intensity = real(0x16c);
                // 14832ff50 映射 SunAngularRadius 和 SunSpecularScale；145fe9560 求角半径的正余弦。
                const asset::SceneDirectionalDisk disk{real(0x194) * radians_per_degree, real(0x1a8)};
                if (disk.valid()) {
                    light.disk = disk;
                }
                if (!std::isfinite(azimuth) || !std::isfinite(elevation) || !std::isfinite(light.intensity) ||
                    light.intensity <= 0 || std::ranges::any_of(light.linear_rgb, [](float value) {
                    return !std::isfinite(value) || value < 0;
                })) {
                    return invalid_content(failure, "Frostbite OutdoorLight has invalid original sun settings");
                }
                const auto horizontal = std::cos(elevation);
                light.direction = {std::sin(azimuth) * horizontal, std::sin(elevation), std::cos(azimuth) * horizontal};
                // 工作台相对光强以 100000 lx 为单位，归档中的 SunIntensity 仍是原始值。
                light.preview_radiance_scale = preview_radiance_scale;
                for (std::size_t ordinal = 0; ordinal < profile.ebx.objects.size() / 4; ++ordinal) {
                    if (profile.ebx.object(ordinal) == component && ordinal <= UINT16_MAX) {
                        light.record_ids.push_back(static_cast<std::uint16_t>(ordinal));
                        break;
                    }
                }
                if (light.record_ids.empty()) {
                    return invalid_content(failure, "Frostbite OutdoorLight has no original object record");
                }
                output = std::move(light);
                return true;
            }

            /** @brief 准备 ProceduralSky 原始 t1/t4/t5 与不含动态位移的球面 UV。 */
            bool panorama_sky(const Document &profile, std::size_t component, diagnostics::Failure &failure) {
                const auto bytes = profile.ebx.bytes.first(profile.ebx.data_end);
                if (!contains(bytes, component, 736)) {
                    return invalid_content(failure, "Frostbite procedural sky component exceeds its source");
                }
                // 26763170: 14833a534 的源枚举为 0；145d99dd2 的全域渐变投影取 2d2=1。
                if (little<std::uint32_t>(bytes, component + 0x24c) != 0 || bytes[component + 0x2cf] != 1 ||
                    bytes[component + 0x2d2] != 1) {
                    return unavailable_content(
                        failure, "Frostbite sky uses an unverified program or gradient projection");
                }
                const auto value = [&](std::size_t offset) {
                    return std::bit_cast<float>(little<std::uint32_t>(bytes, component + offset));
                };
                const auto u_min = value(0x1b0);
                const auto u_extent = value(0x264) - u_min;
                const auto v_min = value(0x1d4);
                const auto v_extent = v_min - value(0x1a8);
                if (!(u_extent > 0) || !(v_extent < 0)) {
                    return invalid_content(failure, "Frostbite sky has invalid original panoramic bounds");
                }
                asset::ScenePanoramaSky prepared;
                prepared.profile = profile.body.ref;
                prepared.panorama_uv = {1 / u_extent, -2 / v_extent, -u_min / u_extent, 1 - (v_min - 1) / v_extent};
                prepared.rotation_blend = {value(0x240), value(0x204), value(0x1cc), value(0x258)};
                constexpr std::array<std::size_t, 3> texture_fields{0x190, 0x198, 0x188};
                asset::ImageReadOptions image_options;
                image_options.mip = 0;
                image_options.native_mips = false;
                for (std::size_t n = 0; n < texture_fields.size(); ++n) {
                    View imports;
                    if (!profile.ebx.external(component + texture_fields[n], imports, failure)) {
                        return false;
                    }
                    std::array<std::uint8_t, 32> ids;
                    std::ranges::copy(imports.last(16), ids.begin());
                    std::ranges::copy(imports.first(16), ids.begin() + 16);
                    Body source;
                    if (!texture_source(content, profile.body.ref, ids, source, failure) ||
                        !texture_image(content, source, image_options, prepared.textures[n], failure)) {
                        return false;
                    }
                    const auto &image = prepared.textures[n];
                    if (image.dimension != asset::ImageDimension::d2 || image.srgb || image.native_payload().empty()) {
                        return unavailable_content(failure, "Frostbite sky has an unverified authored texture view");
                    }
                    prepared.images[n] = std::move(source.ref);
                }
                scene.panorama_sky = std::move(prepared);
                scene.diagnostics.push_back({"frostbite_sky_partial",
                    "The original gradient, panorama and mask are prepared. Native atmospheric scattering, dynamic sky displacement and layered environment changes remain unresolved."});
                return true;
            }

            /** @brief 读取共享原始 LTC 表。来源尚不支持时保留布局诊断和缺少面积数据的状态。 */
            bool prepare_area_lighting(const Document &document, std::size_t object, diagnostics::Failure &failure) {
                if (scene.local_lighting && scene.local_lighting->area) {
                    return true;
                }
                asset::SceneAreaLighting area;
                diagnostics::Failure issue;
                if (area_lighting_issue) {
                    issue = *area_lighting_issue;
                } else if (!read_area_light_tables(content, area, issue) && issue.code != "unsupported_content") {
                    failure = std::move(issue);
                    return false;
                }
                if (issue.code == "unsupported_content") {
                    area_lighting_issue = issue;
                    scene.diagnostics.push_back({"frostbite_area_light_tables_unavailable", issue.message});
                    unhandled_object(document, object);
                    return true;
                }
                if (!scene.local_lighting) {
                    scene.local_lighting.emplace().source = root_asset;
                }
                scene.local_lighting->area.emplace(std::move(area));
                return true;
            }

            /** @brief 准备具有原始正宽度的聚光灯及独立积分输入。 */
            bool area_spot(const Document &document,
                std::size_t object,
                const asset::SceneTransform &world,
                const asset::ScenePointLight &point,
                float width,
                float lumens,
                float outer_half_angle,
                diagnostics::Failure &failure) {
                // 1482a179c、1482a1831 → 145f056c7、145f056d5 → 146044a07、1460449fc。
                const auto bytes = document.ebx.bytes;
                const bool diffuse = bytes[object + 328] != 0;
                const bool specular = bytes[object + 334] != 0;
                if (!diffuse && !specular) {
                    return true;
                }
                asset::SceneAreaSpotLight light;
                light.diffuse = diffuse;
                light.specular = specular;
                light.source = point.source;
                light.source_offset = point.source_offset;
                light.position = point.position;
                light.cone = *point.cone;
                light.linear_rgb = point.linear_rgb;
                light.radius = point.radius;
                light.preview_radiance_scale = point.preview_radiance_scale;
                // 146043f20 的二级起点落在发光面背后。PS 71702999 以 -Y、+X 为椭圆的正面半轴。
                const auto x = std::hypot(world[0], world[1], world[2]);
                const auto y = std::hypot(world[4], world[5], world[6]);
                if (x <= 0 || y <= 0) {
                    return invalid_content(failure, "Frostbite area spotlight has an invalid original emitter basis");
                }
                const auto radius_offset = width / std::tan(outer_half_angle);
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    light.half_tangent[axis] = -world[4 + axis] * (width / y);
                    light.half_bitangent[axis] = world[axis] * (width / x);
                    light.cone_origin[axis] = light.position[axis] + radius_offset * light.cone.direction[axis];
                }
                // 146051a70 的 b331=0 分支按发光面和物理常量换算。
                light.radiance = lumens / (width * (width * 9.86960506439209f));
                if (!light.valid()) {
                    return invalid_content(failure, "Frostbite area spotlight has invalid original static photometry");
                }
                if (!prepare_area_lighting(document, object, failure)) {
                    return false;
                }
                if (scene.local_lighting && scene.local_lighting->area) {
                    scene.local_lighting->area->spot_lights.push_back(std::move(light));
                }
                return true;
            }

            /** @brief 读取原始形状 3 的无投影矩形分支，保留灯源、朝向和作者启用的两条路径。 */
            bool rectangular_light(const Document &document,
                std::size_t object,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure) {
                const auto bytes = document.ebx.bytes.first(document.ebx.data_end);
                if (!contains(bytes, object, 352)) {
                    return invalid_content(failure, "Frostbite rectangular light exceeds its original layout");
                }
                const auto real = [&](std::size_t field) {
                    return std::bit_cast<float>(little<std::uint32_t>(bytes, object + field));
                };
                // 1482a63d0、145f05c00 和 145d6a605：有限矩形、原始流明及无运行时光度覆盖。
                if (little<std::uint32_t>(bytes, object + 268) || little<std::uint32_t>(bytes, object + 320) ||
                    little<std::uint64_t>(bytes, object + 160) || real(204) != 1.0f) {
                    unhandled_object(document, object);
                    return true;
                }
                const bool diffuse = bytes[object + 332] != 0;
                const bool specular = bytes[object + 328] != 0;
                if (!bytes[object + 96] || (!diffuse && !specular)) {
                    return true;
                }
                asset::SceneRectangularLight light;
                light.source = document.body.ref;
                light.source_offset = object;
                light.diffuse = diffuse;
                light.specular = specular;
                light.linear_rgb = {real(128), real(132), real(136)};
                light.radius = real(300);
                light.preview_radiance_scale = preview_radiance_scale;
                const auto lumens = real(296);
                const auto color_sum = light.linear_rgb[0] + light.linear_rgb[1] + light.linear_rgb[2];
                constexpr float collector_minimum = 0.00001f;
                if (light.radius < collector_minimum || color_sum * lumens < collector_minimum) {
                    return true;
                }
                asset::SceneTransform world;
                if (!creation_transform(bytes, object + 32, placement, world, failure)) {
                    return false;
                }
                const auto x_length = std::hypot(world[0], world[1], world[2]);
                const auto y_length = std::hypot(world[4], world[5], world[6]);
                const auto determinant = (world[1] * world[6] - world[2] * world[5]) * world[8] +
                    (world[2] * world[4] - world[0] * world[6]) * world[9] +
                    (world[0] * world[5] - world[1] * world[4]) * world[10];
                if (!std::isfinite(x_length) || !std::isfinite(y_length) || !std::isfinite(determinant) ||
                    x_length <= 0 || y_length <= 0 || determinant == 0) {
                    return invalid_content(failure, "Frostbite rectangular light has an invalid original basis");
                }
                // 145d6aa0f 钳位全宽和全高，145d6aa61 用 1/(π × 全面积) 换算作者流明。
                constexpr float minimum_extent = 0.01f;
                const auto source_width = real(252);
                const auto source_height = real(192);
                if (!std::isfinite(source_width) || !std::isfinite(source_height)) {
                    return invalid_content(failure, "Frostbite rectangular light has nonfinite sides");
                }
                const auto width = std::max(minimum_extent, source_width);
                const auto height = std::max(minimum_extent, source_height);
                light.radiance = lumens * (0.31830987334251404f / (width * height));
                light.position = {world[12], world[13], world[14]};
                const auto signed_x = std::copysign(x_length, determinant);
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    light.half_tangent[axis] = world[axis] * (0.5f * width / signed_x);
                    light.half_bitangent[axis] = world[4 + axis] * (0.5f * height / y_length);
                }
                if (!light.valid()) {
                    return invalid_content(failure, "Frostbite rectangular light has invalid original photometry");
                }
                if (!prepare_area_lighting(document, object, failure)) {
                    return false;
                }
                if (scene.local_lighting && scene.local_lighting->area) {
                    scene.local_lighting->area->rectangular_lights.push_back(std::move(light));
                }
                return true;
            }

            /** @brief 解析聚光灯记录的完整原始 IES 导出及光型表，保留物理来源。 */
            bool spotlight_profile(const Document &document,
                std::size_t object,
                const asset::SceneTransform &world,
                float lumens,
                float gain,
                asset::ScenePointLight &light,
                diagnostics::Failure &failure) {
                View imported;
                if (!document.ebx.external(object + 160, imported, failure)) {
                    return false;
                }
                Body profile, resource;
                if (!content.body(document.body.ref, ies_asset_type, hex_bytes(imported.first(16)), profile, failure)) {
                    return false;
                }
                Ebx ebx;
                std::size_t instance;
                if (!ebx.parse(profile.bytes, failure) || !ebx.export_object(imported.last(16), instance, failure)) {
                    return false;
                }
                if (ebx.objects.empty() || instance != ebx.object(0) ||
                    !std::ranges::equal(ebx.file_guid, imported.first(16))) {
                    return invalid_content(
                        failure, "Frostbite spotlight IES export does not match its original reference");
                }
                if (!payload_resource(content, profile, ies_resource_type, resource, failure)) {
                    return false;
                }
                asset::SceneLightProfile source;
                source.source = resource.ref;
                if (!ies_image(content, resource, {}, source.image, failure)) {
                    return false;
                }
                if (!source.valid()) {
                    return invalid_content(failure, "Frostbite spotlight IES image does not match its original shape");
                }

                // 145d6b279–145d6b295: authored normalized lumen mode uses the two original resource scales.
                const View bytes(resource.bytes);
                const auto peak = std::bit_cast<float>(little<std::uint32_t>(bytes, 4));
                const auto flux = std::bit_cast<float>(little<std::uint32_t>(bytes, 8));
                if (!std::isfinite(peak) || !std::isfinite(flux) || peak <= 0.0f || flux <= 0.0f) {
                    return invalid_content(failure, "Frostbite normalized IES source has invalid photometric scales");
                }
                light.intensity = ((lumens * peak) / flux) * gain;
                // 145d6a205–145d6a3d0 normalizes each original axis and flips X for a reflected basis.
                const auto x = std::hypot(world[0], world[1], world[2]);
                const auto y = std::hypot(world[4], world[5], world[6]);
                const auto determinant = (world[1] * world[6] - world[2] * world[5]) * world[8] +
                    (world[2] * world[4] - world[0] * world[6]) * world[9] +
                    (world[0] * world[5] - world[1] * world[4]) * world[10];
                if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(determinant) || x <= 0.0f || y <= 0.0f ||
                    determinant == 0.0f) {
                    return invalid_content(failure, "Frostbite spotlight has an invalid original IES angular basis");
                }
                auto &binding = light.profile.emplace();
                const auto signed_x = std::copysign(x, determinant);
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    binding.azimuth_reference[axis] = world[axis] / signed_x;
                    binding.azimuth_tangent[axis] = world[4 + axis] / y;
                }
                if (!scene.local_lighting) {
                    scene.local_lighting.emplace().source = root_asset;
                }
                auto &profiles = scene.local_lighting->profiles;
                const auto existing = std::ranges::find(profiles, source.source, &asset::SceneLightProfile::source);
                binding.layer = static_cast<std::uint32_t>(existing - profiles.begin());
                if (existing == profiles.end()) {
                    profiles.push_back(std::move(source));
                }
                return true;
            }

            /** @brief 读取已核验的静态点光源和聚光灯，保留实际实体来源。 */
            bool point_light(const Document &document,
                std::size_t object,
                const asset::SceneTransform &placement,
                bool spot,
                diagnostics::Failure &failure) {
                const auto bytes = document.ebx.bytes.first(document.ebx.data_end);
                if (!contains(bytes, object, spot ? 352 : 320)) {
                    return invalid_content(failure, "Frostbite punctual light exceeds its original object layout");
                }
                const auto real = [&](std::size_t field) {
                    return std::bit_cast<float>(little<std::uint32_t>(bytes, object + field));
                };
                // 14829e690 与 1482a10b0 分别读取两种作者布局。
                const auto unit = little<std::uint32_t>(bytes, object + (spot ? 220 : 280));
                const auto width = spot ? real(280) : 0.0f;
                const bool profile = spot && little<std::uint64_t>(bytes, object + 160);
                const auto normalization = spot ? bytes[object + 331] : 0;
                const bool unverified_profile = profile && (width != 0 || bytes[object + 332] != 1);
                if (unit || !std::isfinite(width) || width < 0 || unverified_profile || normalization > 1 ||
                    (width > 0 && normalization)) {
                    scene.diagnostics.push_back({"frostbite_local_light_source_unavailable",
                        std::format("Frostbite local light {} at {} has unprepared source controls "
                                    "(photometric unit {}, emitter width {}, profile {}, normalization {}).",
                            document.body.ref.asset_id,
                            object,
                            unit,
                            width,
                            profile,
                            normalization)});
                    unhandled_object(document, object);
                    return true;
                }
                asset::SceneTransform world;
                if (!creation_transform(bytes, object + 32, placement, world, failure)) {
                    return false;
                }
                const auto lumens = real(spot ? 296 : 236);
                const auto gain = real(spot ? 208 : 180);
                auto candela_per_lumen = 0.07957746833562851f;
                float outer_half_angle = 0;
                asset::ScenePointLight light;
                light.source = document.body.ref;
                light.source_offset = object;
                light.position = {world[12], world[13], world[14]};
                light.linear_rgb = {real(112), real(116), real(120)};
                light.radius = real(spot ? 272 : 260);
                light.preview_radiance_scale = preview_radiance_scale;
                if (spot) {
                    const auto outer = real(276);
                    const auto inner = real(224);
                    const auto axis_length = std::hypot(world[8], world[9], world[10]);
                    if (!std::isfinite(outer) || !std::isfinite(inner) || !std::isfinite(axis_length) ||
                        axis_length <= 0) {
                        return invalid_content(failure, "Frostbite punctual spotlight has invalid original cone data");
                    }
                    // 145d6ae75/146043f20：使用原始第三列和大小锥半角。b331 选择按锥体或球面换算流明。
                    constexpr auto half_degrees = std::numbers::pi_v<float> / 360.0f;
                    outer_half_angle = std::clamp(outer, 1.0f, 179.0f) * half_degrees;
                    const auto outer_cosine = std::cos(outer_half_angle);
                    const auto inner_cosine = std::cos(std::min(inner, outer - 0.001f) * half_degrees);
                    const auto cone_scale = 1.0f / std::max(inner_cosine - outer_cosine, 0.001f);
                    auto &cone = light.cone.emplace();
                    cone.direction = {world[8] / axis_length, world[9] / axis_length, world[10] / axis_length};
                    cone.scale = cone_scale;
                    cone.bias = -outer_cosine * cone_scale;
                    if (normalization) {
                        candela_per_lumen = 0.15915493667125702f / (1.0f - outer_cosine);
                    }
                }
                light.intensity = (lumens * candela_per_lumen) * gain;
                // 145f05080 的原始收集器跳过低于此阈值的半径和颜色总量。
                constexpr float minimum = 0.00001f;
                const auto color_sum = light.linear_rgb[0] + light.linear_rgb[1] + light.linear_rgb[2];
                if (light.radius < minimum || (color_sum * lumens) * gain < minimum) {
                    return true;
                }
                if (width > 0) {
                    return area_spot(document, object, world, light, width, lumens * gain, outer_half_angle, failure);
                }
                if (profile) {
                    diagnostics::Failure issue;
                    if (!spotlight_profile(document, object, world, lumens, gain, light, issue)) {
                        if (issue.code != "unsupported_content" && issue.code != "missing_dependency") {
                            failure = std::move(issue);
                            return false;
                        }
                        scene.diagnostics.push_back({"frostbite_local_light_source_unavailable", issue.message});
                        unhandled_object(document, object);
                        return true;
                    }
                }
                if (!light.valid()) {
                    return invalid_content(failure, "Frostbite point light has invalid original static photometry");
                }
                if (!scene.local_lighting) {
                    scene.local_lighting.emplace().source = root_asset;
                }
                scene.local_lighting->point_lights.push_back(std::move(light));
                return true;
            }

            bool node(const Document &document,
                std::size_t object,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure,
                std::optional<PlacementMaterialSource> material) {
                const auto type = document.ebx.type(object);
                const auto signature = document.ebx.signature(object);
                if (type == "ec805a46deac2af46bef54304db880fd" && signature == "02120b12") {
                    return character(document, object, placement, failure);
                }
                if (type == "1ca878a81442c94976044edd06b9ed86" && signature == "e1682d9a") {
                    return equipment(document, object, placement, failure);
                }
                if (root_asset.type_id == vehicle_blueprint_type && type == "88a0c7301d85d88a8e017d438f60302e" &&
                    signature == "5e3bad4b") {
                    return vehicle(document, object, placement, failure);
                }
                if ((type == "f41c06cbfa33d81c914158775a0185ef" && signature == "0d03ab37") ||
                    (type == "134919fc829d1166507c3345a01b1a05" && signature == "7d804702") ||
                    (type == "a10ebe0fa1e907ab9b8084e6e894a792" && signature == "3c6cd1d3") ||
                    (type == "ad30f93dd314013eddab1a00db057512" && signature == "0fb16aa9") ||
                    (type == "389e439fe730b0ec36bfcfd8662efc86" && signature == "52648ca1")) {
                    return members(document, object + 80, placement, failure);
                }
                if (type == "ed23572efeef86ff2c6826573e1011a6" && signature == "8d440585") {
                    return group(document, object, placement, failure);
                }
                if (type == "b003a35396666555b2743a25591f19b5" && signature == "8ada28b1") {
                    return layer(document, object, placement, failure);
                }
                if (type == "75117daba2cf374e753d99e8ba3e9402" && signature == "80bd7f8e") {
                    if (appearance && root_asset.type_id == world_type) {
                        deferred_terrain.push_back({&document, object, placement, partition});
                        return true;
                    }
                    return terrain(document, object, placement, failure);
                }
                if (type == "9da33aa890c8a92d18493ef2d0193868" && signature == "6ae4dded") {
                    return terrain_data(document, object, placement, failure);
                }
                if (root_asset.type_id == world_type || root_asset.type_id == layer_type ||
                    root_asset.type_id == level_layer_type || root_asset.type_id == prefab_type) {
                    if (type == ReflectionVolumeComponent::type && signature == ReflectionVolumeComponent::signature) {
                        return reflection_volume_sources(document, object, failure);
                    }
                    if (type == "288252d06be5ab10434c834bb3d8a821" && signature == "81ba3193") {
                        return point_light(document, object, placement, false, failure);
                    }
                    if (type == "535d2100aa9ac48db3decdc707ebb39f" && signature == "cbe829d8") {
                        return point_light(document, object, placement, true, failure);
                    }
                    if (type == "350131f910b6d8006a82067a0e8e36f2" && signature == "89697545") {
                        return rectangular_light(document, object, placement, failure);
                    }
                }
                if (type == "82785d6de8ea76e38c51b80ca952f61d" && signature == "44c9071c") {
                    return ordered_blueprint_reference(document, object, placement, failure);
                }
                if (type == "173ed7bc86e903651977705246a347c3" && signature == "d4ad86db") {
                    return aftermath_reference(document, object, failure);
                }
                if (placed_reference(type, signature)) {
                    return blueprint_placement(document, object, placement, failure);
                }
                if (type == "c7bfe90d3da8728da684c3ec2650aa83" && signature == "42cf38dc") {
                    return nested_reference(document, object, placement, failure);
                }
                if (type == "105645bf1fdd27373f1752f05b965a84" &&
                    (signature == "c16469d2" || signature == "39dfe98c")) {
                    return descend(document, object + 104, placement, failure, material);
                }
                if ((type == "a3c876cf7e91afd0d672c107f29e9340" &&
                        (signature == "8d93367f" || signature == "673250a3")) ||
                    (type == "23e792ac88cbc6d8945803251fefd759" && signature == "70a45753")) {
                    return model_group(document, object, placement, failure, material);
                }
                if (model_type("native:frostbite:ebx:" + type)) {
                    return mesh(document, object, placement, failure);
                }
                unhandled_object(document, object);
                return true;
            }

            bool descend(const Document &document,
                std::size_t field,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure,
                std::optional<PlacementMaterialSource> material = {}) {
                const Document *target;
                std::size_t object;
                return follow(document, field, target, object, failure) &&
                    visit(*target, object, placement, failure, material);
            }

            /** @brief 展开直接模板引用；原生客户端工厂的空模板分支不创建对象。 */
            bool blueprint_placement(const Document &document,
                std::size_t object,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure) {
                const auto &ebx = document.ebx;
                const auto bytes = ebx.bytes.first(ebx.data_end);
                if (!contains(bytes, object, 196)) {
                    return invalid_content(failure, "Frostbite blueprint placement is truncated");
                }
                const auto creation_mode = little<std::uint32_t>(bytes, object + 180);
                const auto creation_filter = little<std::uint32_t>(bytes, object + 192);
                if (ebx.type(object) == "87df0c21640a312e038024ee05978e3c") {
                    // 26763170 的 ClassInfo 14b286bd0 无额外存储字段，继承 a9a6a6ad。
                    // 原始灯具出现项使用该基类的静态默认入口。
                    View properties;
                    if (!ebx.array(object + 104, 8, properties, failure)) {
                        return false;
                    }
                    if (!properties.empty() || little<std::uint64_t>(bytes, object + 96) || creation_mode ||
                        bytes[object + 189] || creation_filter != 255) {
                        unhandled_object(document, object);
                        return true;
                    }
                }
                // Build 26325108，1439AE330：属性 2d0b4d27 回退到 4cd269a8，非零时跳过 Reference 创建。
                if (!prefab_reference_geometry && bytes[object + 189] == 1 &&
                    !little<std::uint64_t>(bytes, object + 96) && !creation_mode && creation_filter == 255) {
                    View attachments;
                    if (!ebx.array(object + 104, 8, attachments, failure)) {
                        return false;
                    }
                    if (attachments.empty()) {
                        ++disabled_reference_defaults;
                        return true;
                    }
                }
                // Build 26763170，143BD0F60：过滤值 0xFF 且模式 2 的客户端工厂不展开模板。
                if (root_asset.type_id == world_type && creation_mode == 2 && creation_filter == 255) {
                    ++empty_reference_factories;
                    return true;
                }
                const auto reference_flags = little<std::uint32_t>(bytes, object + 24);
                if (root_asset.type_id == world_type && !prefab_reference_geometry && creation_mode == 1 &&
                    creation_filter == 255 && ebx.type(object) == "a9a6a6ad0d73a898e77c534f52b03d78" &&
                    ebx.signature(object) == "ec6b85c4" && ((reference_flags >> 25) & 15u) == 1u &&
                    !little<std::uint64_t>(bytes, object + 96) && !bytes[object + 189]) {
                    View attachments;
                    if (!ebx.array(object + 104, 8, attachments, failure)) {
                        return false;
                    }
                    if (attachments.empty()) {
                        // 26763170：143BD0F60 先创建空引用容器。143BD2530 走清空路径，
                        // 其后注册原始属性连接，容器的虚槽 +0x20 返回空，初始状态没有子模型。
                        ++deferred_reference_factories;
                        return true;
                    }
                }
                const auto blueprint_field = object + 112;
                if (!little<std::uint64_t>(bytes, blueprint_field) && !ebx.registered(ebx.pointers, blueprint_field) &&
                    !ebx.registered(ebx.import_offsets, blueprint_field)) {
                    // Build 26325108，143BD0860：模式 0、虚槽 +0x58 为 0xFF 时，空 6b831b88 返回空对象。
                    if (creation_mode || creation_filter != 255) {
                        unhandled_object(document, object);
                    }
                    return true;
                }
                asset::SceneTransform world;
                const Document *target;
                std::size_t blueprint;
                if (!creation_transform(bytes, object + 32, placement, world, failure) ||
                    !follow(document, blueprint_field, target, blueprint, failure)) {
                    return false;
                }
                if (appearance && root_asset.type_id == world_type &&
                    !terrain_decal_placement(*target, blueprint, world, failure)) {
                    return false;
                }
                if (!appearance || prefab_reference_geometry ||
                    target->ebx.type(blueprint) != "105645bf1fdd27373f1752f05b965a84" ||
                    (target->ebx.signature(blueprint) != "c16469d2" &&
                        target->ebx.signature(blueprint) != "39dfe98c")) {
                    return visit(*target, blueprint, world, failure);
                }
                // 第 738 阶段：6b831b88 → 9e113e77 → 68e09280 的直接路径使用此 Reference 的 4b8b8e51。
                PlacementMaterialSource material{document.body.ref, {}, {}};
                View attachments;
                if (!ebx.array(object + 104, 8, attachments, failure)) {
                    return false;
                }
                const bool direct_defaults = !little<std::uint64_t>(bytes, object + 96) && !creation_mode &&
                    !bytes[object + 189] && creation_filter == 255;
                bool direct_material = attachments.empty();
                if (direct_defaults && attachments.size() == 8) {
                    const auto field = static_cast<std::size_t>(attachments.data() - bytes.data());
                    if (ebx.registered(ebx.pointers, field) && !ebx.registered(ebx.import_offsets, field)) {
                        std::size_t member;
                        if (!ebx.internal(field, member, failure)) {
                            return false;
                        }
                        // Build 26763170，143BD4D60 从 Reference +0x78 解析材质选择。
                        // 140D4E610 对这个附加成员按枚举 2 单独处理，枚举 1 进入普通分支。
                        // 附加行为保留为未处理对象，材质仍读取同一 Reference 的原始选择。
                        if (ebx.type(member) == "d411dc0751557417fa60fa7399e3ab23" &&
                            ebx.signature(member) == "0607d2f5" && contains(bytes, member, 40)) {
                            const auto attachment_mode = little<std::uint32_t>(bytes, member + 32);
                            if (attachment_mode == 1 || attachment_mode == 2) {
                                unhandled_object(document, member);
                                direct_material = true;
                            }
                        }
                    }
                }
                if (direct_defaults && direct_material) {
                    if (!placement_selector(document, object + 120, material, failure)) {
                        return false;
                    }
                } else {
                    material.selector_failure = diagnostics::Failure{"unsupported_content",
                        std::format("Frostbite reference material selection has unverified controls "
                                    "(attachments {}, +96 {:016x}, +180 {:08x}, +189 {:02x}, +192 {:08x})",
                            attachments.size() / 8,
                            little<std::uint64_t>(bytes, object + 96),
                            creation_mode,
                            bytes[object + 189],
                            creation_filter)};
                }
                return visit(*target, blueprint, world, failure, material);
            }

            /** @brief 从原始蓝图有序成员及入边读取贴花接收器，保留地图中实际放置的首材质字。 */
            bool terrain_decal_placement(const Document &document,
                std::size_t blueprint,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure) {
                const auto &ebx = document.ebx;
                if (ebx.type(blueprint) != "134919fc829d1166507c3345a01b1a05" ||
                    ebx.signature(blueprint) != "7d804702") {
                    return true;
                }
                View members;
                if (!ebx.array(blueprint + 80, 8, members, failure)) {
                    return false;
                }
                for (std::size_t i = 0; i < members.size(); i += 8) {
                    const auto pointer = static_cast<std::size_t>(members.data() - ebx.bytes.data()) + i;
                    if (!little<std::uint64_t>(members, i) || ebx.registered(ebx.import_offsets, pointer)) {
                        continue;
                    }
                    std::size_t member;
                    if (!ebx.internal(pointer, member, failure)) {
                        return false;
                    }
                    if (ebx.type(member) != "5e7e2eb03a7415ffc60242d108275423" || ebx.signature(member) != "6d3fcc8a") {
                        continue;
                    }
                    if (!terrain_decal_receiver(ebx, blueprint, member, placement, failure)) {
                        return false;
                    }
                }
                return true;
            }

            /** @brief 核对创建事件的接收对象与原始控制；此处只记录文件来源的放置。 */
            bool terrain_decal_receiver(const Ebx &ebx,
                std::size_t blueprint,
                std::size_t member,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure) {
                const auto bytes = ebx.bytes.first(ebx.data_end);
                if (!contains(bytes, member, 108)) {
                    return invalid_content(failure, "Frostbite terrain decal receiver is truncated");
                }
                View events;
                asset::SceneTransform local;
                if (!ebx.array(blueprint + 64, 32, events, failure) || !transform(bytes, member + 32, local, failure)) {
                    return false;
                }
                // Build 26763170，1410E40B0：接收键 0c487271 沿本对象位置和 +0x60 材质字段准备请求。
                const auto material = little<std::uint32_t>(bytes, member + 96);
                if (!(material & 128) || little<std::uint32_t>(bytes, member + 104) != 1 || local != identity ||
                    little<std::uint32_t>(bytes, member + 44) || little<std::uint32_t>(bytes, member + 60) ||
                    little<std::uint32_t>(bytes, member + 76) || little<std::uint32_t>(bytes, member + 92)) {
                    ++unresolved_decal_placements;
                    return true;
                }
                for (std::size_t i = 0; i < events.size(); i += 32) {
                    if (little<std::uint32_t>(events, i + 16) != 0x0c487271 ||
                        little<std::uint32_t>(events, i + 20) != 3) {
                        continue;
                    }
                    const auto pointer = static_cast<std::size_t>(events.data() - bytes.data()) + i + 8;
                    if (ebx.registered(ebx.import_offsets, pointer) || !little<std::uint64_t>(bytes, pointer)) {
                        continue;
                    }
                    std::size_t receiver;
                    if (!ebx.internal(pointer, receiver, failure)) {
                        return false;
                    }
                    if (receiver == member) {
                        terrain_decal_placements.push_back({{placement[12], placement[14]}, material});
                        return true;
                    }
                }
                ++unresolved_decal_placements;
                return true;
            }

            /** @brief 核对生成组中的 Aftermath 实体及部件表；原生部件 GUID 仍需解析到活动渲染输入。 */
            bool aftermath_reference(const Document &owner, std::size_t object, diagnostics::Failure &failure) {
                const auto unresolved = [&] {
                    unhandled_object(owner, object);
                    return true;
                };
                const auto field = object + 112;
                const auto bytes = owner.ebx.bytes.first(owner.ebx.data_end);
                if (!contains(bytes, field, 8)) {
                    return invalid_content(failure, "Frostbite generated reference is truncated");
                }
                if (!little<std::uint64_t>(bytes, field) ||
                    (!owner.ebx.registered(owner.ebx.pointers, field) &&
                        !owner.ebx.registered(owner.ebx.import_offsets, field))) {
                    return unresolved();
                }
                const Document *layer;
                std::size_t root;
                diagnostics::Failure issue;
                if (!follow(owner, field, layer, root, issue)) {
                    if (issue.code == "missing_dependency" || issue.code == "ambiguous_dependency") {
                        return unresolved();
                    }
                    failure = std::move(issue);
                    return false;
                }
                if (layer->ebx.type(root) != "a10ebe0fa1e907ab9b8084e6e894a792" ||
                    layer->ebx.signature(root) != "3c6cd1d3") {
                    return unresolved();
                }
                View members;
                if (!layer->ebx.array(root + 80, 8, members, failure)) {
                    return false;
                }
                if (members.empty()) {
                    return unresolved();
                }
                std::vector<std::size_t> entities;
                entities.reserve(members.size() / 8);
                for (std::size_t n = 0; n < members.size(); n += 8) {
                    const auto member = static_cast<std::size_t>(members.data() - layer->ebx.bytes.data()) + n;
                    if (!layer->ebx.registered(layer->ebx.pointers, member) ||
                        layer->ebx.registered(layer->ebx.import_offsets, member)) {
                        return unresolved();
                    }
                    std::size_t entity;
                    if (!layer->ebx.internal(member, entity, failure)) {
                        return false;
                    }
                    if (layer->ebx.type(entity) != "77e5852a793a4def8edf1e546bbbbdcb" ||
                        layer->ebx.signature(entity) != "b8fb422d") {
                        return unresolved();
                    }
                    entities.push_back(entity);
                }
                std::size_t nonempty = 0, rows = 0;
                std::set<std::string> part_guids;
                const auto data = layer->ebx.bytes.first(layer->ebx.data_end);
                for (const auto entity : entities) {
                    if (content.stop().stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (!contains(data, entity, 65)) {
                        return invalid_content(failure, "Frostbite Aftermath entity fields are truncated");
                    }
                    for (std::size_t axis = 0; axis < 3; ++axis) {
                        const auto component =
                            std::bit_cast<float>(little<std::uint32_t>(data, entity + 32 + axis * 4));
                        if (!std::isfinite(component)) {
                            return invalid_content(
                                failure, "Frostbite Aftermath entity has a nonfinite original position");
                        }
                    }
                    const Document *asset, *tag;
                    std::size_t asset_object, tag_object;
                    if (!follow(*layer, entity + 48, asset, asset_object, failure) ||
                        !follow(*layer, entity + 56, tag, tag_object, failure)) {
                        return false;
                    }
                    if (tag->ebx.type(tag_object) != "84231cf5acfab1b7cfb5431e35c383a3" ||
                        tag->ebx.signature(tag_object) != "1cd09b09") {
                        return unavailable_content(failure, "Frostbite Aftermath tag uses an unverified layout");
                    }
                    AftermathParts parts;
                    if (!aftermath_parts(asset->ebx, asset_object, parts, failure, content.stop())) {
                        return false;
                    }
                    nonempty += !parts.rows.empty();
                    rows += parts.indices.size() / 4;
                    for (std::size_t pos = 0; pos < parts.indices.size(); pos += 4) {
                        const auto index = little<std::uint32_t>(parts.indices, pos);
                        part_guids.insert(hex_bytes(parts.guids.subspan(std::size_t{index} * 16, 16)));
                    }
                }
                scene.diagnostics.push_back({"aftermath_sources",
                    std::format(
                        "Original Aftermath group: {} entity bindings, {} nonempty assets, {} part rows and {} indexed GUIDs; render part resolution is unavailable",
                        entities.size(),
                        nonempty,
                        rows,
                        part_guids.size())});
                return unresolved();
            }

            /** @brief 仅展开组件和属性均沿原有父上下文传入的已核验模板引用分支。 */
            bool ordered_blueprint_reference(const Document &document,
                std::size_t object,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure) {
                const auto &ebx = document.ebx;
                if (!contains(ebx.bytes.first(ebx.data_end), object, 196)) {
                    return invalid_content(failure, "Frostbite ordered blueprint reference is truncated");
                }
                View attachments;
                if (!ebx.array(object + 104, 8, attachments, failure)) {
                    return false;
                }
                if (!attachments.empty() || little<std::uint64_t>(ebx.bytes, object + 96) ||
                    little<std::uint64_t>(ebx.bytes, object + 120) || little<std::uint32_t>(ebx.bytes, object + 180) ||
                    ebx.bytes[object + 189] || little<std::uint32_t>(ebx.bytes, object + 192) != 2) {
                    unhandled_object(document, object);
                    return true;
                }
                const Document *target;
                std::size_t blueprint;
                if (!follow(document, object + 112, target, blueprint, failure)) {
                    return false;
                }
                if (target->ebx.type(blueprint) != "a10ebe0fa1e907ab9b8084e6e894a792" ||
                    target->ebx.signature(blueprint) != "3c6cd1d3") {
                    unhandled_object(document, object);
                    return true;
                }
                asset::SceneTransform world;
                return creation_transform(ebx.bytes.first(ebx.data_end), object + 32, placement, world, failure) &&
                    visit(*target, blueprint, world, failure);
            }

            bool members(const Document &document,
                std::size_t field,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure) {
                View objects;
                if (!document.ebx.array(field, 8, objects, failure)) {
                    return false;
                }
                for (std::size_t index = 0; index < objects.size(); index += 8) {
                    if (little<std::uint64_t>(objects, index) &&
                        !descend(document, objects.data() - document.ebx.bytes.data() + index, placement, failure)) {
                        return false;
                    }
                }
                return true;
            }

            /** @brief 展开无额外属性成员的原始嵌套 Reference，沿其显式 Blueprint 指针放置。 */
            bool nested_reference(const Document &document,
                std::size_t object,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure) {
                const auto bytes = document.ebx.bytes.first(document.ebx.data_end);
                if (!contains(bytes, object, 200)) {
                    return invalid_content(failure, "Frostbite nested Reference has truncated source fields");
                }
                View overrides;
                if (!document.ebx.array(object + 104, 8, overrides, failure)) {
                    return false;
                }
                if (!overrides.empty() || little<std::uint64_t>(bytes, object + 96) ||
                    little<std::uint64_t>(bytes, object + 120) || little<std::uint32_t>(bytes, object + 180) ||
                    bytes[object + 189] || little<std::uint32_t>(bytes, object + 192) ||
                    little<std::uint32_t>(bytes, object + 196) != 255) {
                    unhandled_object(document, object);
                    return true;
                }
                asset::SceneTransform world;
                return creation_transform(bytes, object + 32, placement, world, failure) &&
                    descend(document, object + 112, world, failure);
            }

            /** @brief 沿原始组件绑定准备启用的静态灯体及其局部放置。 */
            bool fixture_light(const Document &document,
                std::size_t object,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure) {
                const auto &ebx = document.ebx;
                const auto bytes = ebx.bytes.first(ebx.data_end);
                if (!contains(bytes, object, 176)) {
                    return invalid_content(failure, "Frostbite light fixture component exceeds its original layout");
                }
                // 143fee364/143fee457：组件选择 +128 的原始数据及 +156 的形状。
                // 143feef12/143fefd27：+164 选择组件颜色覆盖，此处使用作者灯体默认值。
                const auto shape = little<std::uint32_t>(bytes, object + 156);
                if ((shape != 1 && shape != 3) || bytes[object + 164] || little<std::uint64_t>(bytes, object + 136) ||
                    little<std::uint32_t>(bytes, object + 144) != std::bit_cast<std::uint32_t>(1.0f) ||
                    !ebx.registered(ebx.pointers, object + 128) || ebx.registered(ebx.import_offsets, object + 128)) {
                    unhandled_object(document, object);
                    return true;
                }
                std::size_t emitter;
                if (!ebx.internal(object + 128, emitter, failure)) {
                    return false;
                }
                const auto emitter_type = ebx.type(emitter);
                const auto signature = ebx.signature(emitter);
                const auto matching_spot =
                    shape == 1 && emitter_type == "535d2100aa9ac48db3decdc707ebb39f" && signature == "cbe829d8";
                const auto matching_rectangle =
                    shape == 3 && emitter_type == "350131f910b6d8006a82067a0e8e36f2" && signature == "89697545";
                if ((!matching_spot && !matching_rectangle) || !contains(bytes, emitter, 352)) {
                    unhandled_object(document, object);
                    return true;
                }
                // 143fee3c1/143fee454 读取灯体 +96，143fefd14 用此值初始化灯的启用状态。
                if (!bytes[emitter + 96]) {
                    return true;
                }
                asset::SceneTransform local;
                if (!transform(bytes, emitter + 32, local, failure)) {
                    return false;
                }
                if (local != identity) {
                    unhandled_object(document, object);
                    return true;
                }
                asset::SceneTransform world;
                if (!creation_transform(bytes, object + 32, placement, world, failure)) {
                    return false;
                }
                if (matching_rectangle) {
                    return rectangular_light(document, emitter, world, failure);
                }
                return point_light(document, emitter, world, true, failure);
            }

            /** @brief 读取模型实体的原始变换和模型引用，再进入已核验的组件。 */
            bool model_group(const Document &document,
                std::size_t object,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure,
                std::optional<PlacementMaterialSource> material) {
                asset::SceneTransform world;
                if (!creation_transform(
                        document.ebx.bytes.first(document.ebx.data_end), object + 32, placement, world, failure)) {
                    return false;
                }
                const auto signature = document.ebx.signature(object);
                const bool light_fixture = signature == "70a45753";
                const bool verified_group = signature == "8d93367f" || light_fixture;
                if ((prefab_reference_geometry && verified_group) || material) {
                    const Document *target;
                    std::size_t mesh_object;
                    const auto frames =
                        prefab_reference_geometry ? std::optional{ModelGroupSource{document, object}} : std::nullopt;
                    if (!follow(document, object + 192, target, mesh_object, failure) ||
                        !mesh(*target, mesh_object, world, failure, frames, nullptr, material)) {
                        return false;
                    }
                } else if (!descend(document, object + 192, world, failure)) {
                    return false;
                }
                if (!verified_group) {
                    return true;
                }
                View objects;
                if (!document.ebx.array(object + 96, 8, objects, failure)) {
                    return false;
                }
                for (std::size_t index = 0; index < objects.size(); index += 8) {
                    const auto at = objects.data() - document.ebx.bytes.data() + index;
                    if (!little<std::uint64_t>(objects, index) ||
                        document.ebx.registered(document.ebx.import_offsets, at)) {
                        continue;
                    }
                    const Document *target;
                    std::size_t child;
                    if (!follow(document, at, target, child, failure)) {
                        return false;
                    }
                    if (target->ebx.type(child) == "c7bfe90d3da8728da684c3ec2650aa83" &&
                        !visit(*target, child, world, failure)) {
                        return false;
                    }
                    if (light_fixture && target->ebx.type(child) == "fc04acdc7a2a98e71382328a95b9484a" &&
                        target->ebx.signature(child) == "ada2b240" && !fixture_light(*target, child, world, failure)) {
                        return false;
                    }
                }
                return true;
            }

            /** @brief 按原模型组的有序索引与矩阵对读取参考坐标修正。 */
            bool model_group_frames(
                const ModelGroupSource &source, MeshReferenceTransforms &frames, diagnostics::Failure &failure) {
                const auto &ebx = source.document.ebx;
                View joints, matrices;
                if (!ebx.array(source.object + 144, 2, joints, failure) ||
                    !ebx.array(source.object + 152, 64, matrices, failure)) {
                    return false;
                }
                const auto count = joints.size() / 2;
                if (matrices.size() != count * 64) {
                    return invalid_content(failure, "Frostbite model group joint and matrix counts differ");
                }
                for (std::size_t index = 0; index < count; ++index) {
                    asset::SceneTransform matrix;
                    if (!transform(matrices, index * 64, matrix, failure)) {
                        return false;
                    }
                    if (!frames.emplace(little<std::uint16_t>(joints, index * 2), matrix).second) {
                        return invalid_content(failure, "Frostbite model group repeats a reference joint number");
                    }
                }
                return true;
            }

            std::optional<std::uint32_t> requested_variant(std::size_t slot) const {
                const auto &selections = options.variant_selections;
                const auto found = std::ranges::find(selections, slot, &asset::SceneVariantSelection::slot);
                return found == selections.end() ? std::nullopt : std::optional{found->variant};
            }

            /** @brief 按原始槽序和变体序号准备角色的服装与面部。 */
            bool character(const Document &owner,
                std::size_t object,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure) {
                const Document *definition;
                std::size_t root;
                if (!follow(owner, object + 88, definition, root, failure)) {
                    return false;
                }
                const auto &ebx = definition->ebx;
                if (ebx.type(root) != "eb8a8ed2b9016705dd720bed201f5a9a" || ebx.signature(root) != "a730e61f") {
                    return unavailable_content(
                        failure, "Frostbite character model definition has an unverified layout");
                }
                View slots;
                if (!ebx.array(root + 104, 8, slots, failure)) {
                    return false;
                }
                const auto &requested = options.variant_selections;
                if (std::ranges::any_of(requested, [&](const auto &selection) {
                    return selection.slot >= slots.size() / 8;
                })) {
                    failure = {"scene_variant_unavailable", "Frostbite character slot ordinal is outside the source"};
                    return false;
                }
                bool outfit = false, face = false;
                std::size_t applied = 0;
                for (std::size_t index = 0; index < slots.size() / 8; ++index) {
                    std::size_t slot;
                    if (!ebx.internal(slots.data() - ebx.bytes.data() + index * 8, slot, failure)) {
                        return false;
                    }
                    if (ebx.type(slot) != "254683b22805a2cacf746081516fe298" || ebx.signature(slot) != "005e120e") {
                        unhandled_object(*definition, slot);
                        continue;
                    }
                    const Document *category_document;
                    std::size_t category;
                    if (!follow(*definition, slot + 24, category_document, category, failure)) {
                        return false;
                    }
                    const auto &description = category_document->ebx;
                    if (description.type(category) != "bae6994ffb132ece40717bf784ce1f77" ||
                        description.signature(category) != "b8c32b17") {
                        unhandled_object(*category_document, category);
                        continue;
                    }
                    std::string_view name;
                    if (!description.string(category + 24, name, failure)) {
                        return false;
                    }
                    const auto clothing =
                        ascii_equal(name, "common/characters/_shared/definitionassets/characterslots/characterset");
                    const auto facial =
                        ascii_equal(name, "common/characters/_shared/definitionassets/characterslots/face");
                    if (!clothing && !facial) {
                        continue;
                    }
                    auto &loaded = clothing ? outfit : face;
                    if (loaded) {
                        return invalid_content(failure, "Frostbite character repeats a required reference slot");
                    }
                    View variants;
                    std::size_t variant;
                    if (!ebx.array(slot + 48, 8, variants, failure)) {
                        return false;
                    }
                    if (variants.empty()) {
                        return unavailable_content(failure, "Frostbite character reference slot declares no variant");
                    }
                    std::size_t ordinal = 0;
                    if (const auto chosen = requested_variant(index)) {
                        ordinal = *chosen;
                        if (ordinal >= variants.size() / 8) {
                            failure = {"scene_variant_unavailable",
                                "Frostbite character variant ordinal is outside the source slot"};
                            return false;
                        }
                        ++applied;
                    }
                    if (!ebx.internal(variants.data() - ebx.bytes.data() + ordinal * 8, variant, failure) ||
                        !bundle_variant(*definition, variant, placement, BundleReference::character, failure)) {
                        return false;
                    }
                    loaded = true;
                    scene.diagnostics.push_back({"character_selected_variant",
                        std::format("Original slot {} uses variant {} ({}).", index, ordinal, name)});
                }
                if (applied != requested.size()) {
                    failure = {"scene_variant_unavailable",
                        "Frostbite character slot does not declare a supported reference appearance"};
                    return false;
                }
                if (!outfit || !face) {
                    return unavailable_content(failure, "Frostbite character reference requires outfit and face slots");
                }
                return true;
            }

            /** @brief 经原生 GameplayBone 哈希查找唯一骨架标记；无匹配或歧义时关节为空。 */
            bool gameplay_bone(const Document &anchor,
                std::size_t object,
                const Document &rig,
                std::size_t rig_root,
                std::optional<std::uint32_t> &joint,
                diagnostics::Failure &failure) {
                if (anchor.ebx.type(object) != "efaa56c160294e117c6fdd8edd76dbca" ||
                    anchor.ebx.signature(object) != "553ea22b" ||
                    rig.ebx.type(rig_root) != "83ef3aa41f0c43ee708517f5768a1b34" ||
                    rig.ebx.signature(rig_root) != "92dd7fe3") {
                    return true;
                }
                if (!contains(anchor.ebx.bytes.first(anchor.ebx.data_end), object + 32, 4)) {
                    return invalid_content(failure, "Frostbite GameplayBone name hash exceeds its source object");
                }
                const auto bone = little<std::uint32_t>(anchor.ebx.bytes, object + 32);
                View markers;
                if (!rig.ebx.array(rig_root + 152, 8, markers, failure)) {
                    return false;
                }
                for (std::size_t at = 0; at < markers.size(); at += 8) {
                    if (little<std::uint32_t>(markers, at + 4) != bone) {
                        continue;
                    }
                    const auto index = little<std::uint32_t>(markers, at);
                    if (joint && *joint != index) {
                        joint.reset();
                        return true;
                    }
                    joint = index;
                }
                return true;
            }

            /** @brief 从车身或已选父部件的原生骨架解析挂点，返回子部件自身帧应用前的布置矩阵。 */
            bool vehicle_part_placement(const Document &definition,
                std::size_t body_variant,
                std::size_t part_variant,
                std::span<const std::size_t> selected_parts,
                const asset::SceneTransform &parent,
                asset::SceneTransform &placement,
                diagnostics::Failure &failure,
                std::span<const VehicleBonePose> poses,
                std::size_t depth = 0) {
                if (depth >= selected_parts.size()) {
                    return invalid_content(failure, "Frostbite selected vehicle part mounts form a cycle");
                }
                const auto &ebx = definition.ebx;
                View body_frames, part_frames;
                if (!ebx.array(body_variant + 40, 96, body_frames, failure) ||
                    !ebx.array(part_variant + 40, 96, part_frames, failure)) {
                    return false;
                }
                if (body_frames.size() != 96 || part_frames.empty()) {
                    return unavailable_content(
                        failure, "Frostbite vehicle part requires one original body frame and declared part frames");
                }
                asset::SceneTransform body_transform;
                if (!transform(body_frames, 0, body_transform, failure)) {
                    return false;
                }
                if (body_transform != identity || little<std::uint64_t>(body_frames, 88)) {
                    return unavailable_content(failure, "Frostbite vehicle body has an unverified reference frame");
                }
                const auto first_body = static_cast<std::size_t>(body_frames.data() - ebx.bytes.data());
                const auto first_part = static_cast<std::size_t>(part_frames.data() - ebx.bytes.data());
                View body_rig;
                if (!ebx.external(first_body + 80, body_rig, failure)) {
                    return false;
                }
                placement = parent;
                const bool mounted = little<std::uint64_t>(part_frames, 88) != 0;
                View attachment;
                if (mounted && !ebx.external(first_part + 88, attachment, failure)) {
                    return false;
                }
                for (std::size_t at = 0; at < part_frames.size(); at += 96) {
                    const bool part_mount = little<std::uint64_t>(part_frames, at + 88) != 0;
                    if (part_mount != mounted) {
                        return unavailable_content(failure, "Frostbite vehicle part has mixed mounting layouts");
                    }
                    View current;
                    if (!ebx.external(first_part + at + (mounted ? 88 : 80), current, failure)) {
                        return false;
                    }
                    if (!std::ranges::equal(mounted ? attachment : body_rig, current)) {
                        return unavailable_content(failure,
                            "Frostbite vehicle part has multiple original mounts or independent unmounted rigs");
                    }
                }
                if (!mounted) {
                    return true;
                }
                const Document *anchor, *rig;
                std::size_t anchor_object, rig_root;
                std::optional<std::uint32_t> joint;
                if (!follow(definition, first_part + 88, anchor, anchor_object, failure) ||
                    !follow(definition, first_body + 80, rig, rig_root, failure) ||
                    !gameplay_bone(*anchor, anchor_object, *rig, rig_root, joint, failure)) {
                    return false;
                }
                auto mount_placement = parent;
                auto mount_variant = body_variant;
                if (!joint) {
                    std::optional<std::size_t> parent_variant;
                    asset::SceneTransform parent_frame;
                    for (const auto candidate : selected_parts) {
                        if (candidate == part_variant) {
                            continue;
                        }
                        View frames;
                        if (!ebx.array(candidate + 40, 96, frames, failure)) {
                            return false;
                        }
                        if (frames.size() != 96 || !little<std::uint64_t>(frames, 80)) {
                            continue;
                        }
                        const auto first = static_cast<std::size_t>(frames.data() - ebx.bytes.data());
                        const Document *candidate_rig;
                        std::size_t candidate_root;
                        std::optional<std::uint32_t> candidate_joint;
                        if (!follow(definition, first + 80, candidate_rig, candidate_root, failure) ||
                            !gameplay_bone(
                                *anchor, anchor_object, *candidate_rig, candidate_root, candidate_joint, failure)) {
                            return false;
                        }
                        if (!candidate_joint) {
                            continue;
                        }
                        if (parent_variant) {
                            return unavailable_content(
                                failure, "Frostbite selected vehicle parts repeat the original mount joint");
                        }
                        if (!transform(frames, 0, parent_frame, failure)) {
                            return false;
                        }
                        joint = candidate_joint;
                        rig = candidate_rig;
                        rig_root = candidate_root;
                        parent_variant = candidate;
                    }
                    if (!parent_variant) {
                        return unavailable_content(
                            failure, "Frostbite vehicle mount requires a selected part with its original joint");
                    }
                    asset::SceneTransform parent_mount;
                    if (!vehicle_part_placement(definition,
                            body_variant,
                            *parent_variant,
                            selected_parts,
                            parent,
                            parent_mount,
                            failure,
                            poses,
                            depth + 1)) {
                        return false;
                    }
                    mount_variant = *parent_variant;
                    mount_placement = compose(parent_mount, parent_frame);
                    std::string_view uri;
                    if (!ebx.string(*parent_variant + 24, uri, failure)) {
                        return false;
                    }
                    scene.diagnostics.push_back({"vehicle_reference_attachment_chain",
                        std::format(
                            "The original mount uses selected part {} and its skeleton joint {}.", uri, *joint)});
                }
                CharacterBindPose bind;
                auto pose = std::ranges::find(poses, mount_variant, &VehicleBonePose::variant);
                if (pose == poses.end() && !poses.empty()) {
                    pose = poses.begin();
                }
                const auto *local_motion =
                    pose != poses.end() && pose->rig == rig && pose->root == rig_root && !pose->deltas.empty()
                    ? &pose->deltas
                    : nullptr;
                if (!skeleton_bind_pose(rig->ebx, rig_root, {}, bind, failure, content.stop(), local_motion)) {
                    return false;
                }
                if (*joint >= bind.worlds.size()) {
                    return invalid_content(failure, "Frostbite vehicle part mount is outside the original skeleton");
                }
                const auto &worlds = bind.posed_worlds.empty() ? bind.worlds : bind.posed_worlds;
                placement = compose(mount_placement, worlds[*joint]);
                if (depth == 0) {
                    scene.diagnostics.push_back({"vehicle_reference_mount",
                        std::format("The selected original part uses skeleton joint {}.", *joint)});
                }
                return true;
            }

            /** @brief 核对所选载具变体的原始布置条件和第三人称资源，并报告实际选择。 */
            bool vehicle_variant(const Ebx &ebx,
                std::size_t variant,
                std::size_t slot,
                std::size_t ordinal,
                bool body,
                diagnostics::Failure &failure) {
                View conditions;
                std::string_view uri;
                if (!ebx.array(variant + 32, 16, conditions, failure) || !ebx.string(variant + 24, uri, failure)) {
                    return false;
                }
                if (!conditions.empty() || uri.empty()) {
                    return unavailable_content(
                        failure, "Frostbite vehicle variant has unresolved conditions or no third-person bundle");
                }
                scene.diagnostics.push_back({"vehicle_selected_variant",
                    std::format("Original {}slot {} uses variant {} ({}).", body ? "body " : "", slot, ordinal, uri)});
                return true;
            }

            /** @brief 沿载具蓝图的模型组件组装原始车身与所选部件参考外观。 */
            using VehicleAbilityChoices = std::vector<std::array<std::uint8_t, 32>>;

            /** @brief 读取显式原始配置中指向当前 Blueprint 的部件选择，保留同一能力下的部件组合。 */
            bool vehicle_context_choices(const Document &owner,
                std::size_t object,
                std::vector<VehicleAbilityChoices> &choices,
                diagnostics::Failure &failure) {
                Document context;
                if (!content.root(*options.vehicle_context, context.body, failure) || !parse(context, failure)) {
                    return false;
                }
                const auto &ebx = context.ebx;
                if (ebx.objects.empty()) {
                    return invalid_content(failure, "Frostbite vehicle context has no root object");
                }
                const auto root = ebx.object(0);
                if (ebx.type(root) != "0140ec679c7f3f0350d6eec69df6096e" || ebx.signature(root) != "8e7cf71c") {
                    return unavailable_content(failure, "Frostbite vehicle context has an unverified layout");
                }
                View blueprint_ids;
                if (!ebx.external(root + 72, blueprint_ids, failure)) {
                    return false;
                }
                std::size_t blueprint;
                if (!std::ranges::equal(blueprint_ids.first(16), owner.ebx.file_guid) ||
                    !owner.ebx.export_object(blueprint_ids.last(16), blueprint, failure) || blueprint != object) {
                    failure = {"scene_vehicle_context_unavailable",
                        "The original Frostbite vehicle context references a different vehicle blueprint"};
                    return false;
                }
                std::size_t assignments;
                if (!ebx.internal(root + 40, assignments, failure)) {
                    return false;
                }
                if (ebx.type(assignments) != "0079384be20a9972ab687756bee18e48" ||
                    ebx.signature(assignments) != "28f7bea7") {
                    return unavailable_content(failure, "Frostbite vehicle context has an unverified ability list");
                }
                View abilities;
                if (!ebx.array(assignments + 24, 8, abilities, failure)) {
                    return false;
                }
                for (std::size_t index = 0; index < abilities.size(); index += 8) {
                    if (!little<std::uint64_t>(abilities, index)) {
                        continue;
                    }
                    const Document *source;
                    std::size_t ability;
                    if (!follow(context, abilities.data() - ebx.bytes.data() + index, source, ability, failure)) {
                        return false;
                    }
                    const auto &native = source->ebx;
                    if (native.type(ability) != "88e3bf0ee94d216fe7d83ec8da70e08a") {
                        continue;
                    }
                    std::size_t selection;
                    if (native.signature(ability) != "9b48093e") {
                        return unavailable_content(
                            failure, "Frostbite vehicle weapon ability has an unverified layout");
                    }
                    if (!native.internal(ability + 136, selection, failure)) {
                        return false;
                    }
                    if (native.type(selection) != "af172061cee574c8568a6671255607c5" ||
                        native.signature(selection) != "bcb11e65") {
                        return unavailable_content(
                            failure, "Frostbite vehicle ability selection has an unverified layout");
                    }
                    VehicleAbilityChoices group;
                    for (const auto offset : {88u, 96u}) {
                        if (!native.registered(native.import_offsets, selection + offset)) {
                            continue;
                        }
                        View ids;
                        if (!native.external(selection + offset, ids, failure)) {
                            return false;
                        }
                        std::array<std::uint8_t, 32> choice;
                        std::ranges::copy(ids, choice.begin());
                        group.push_back(choice);
                    }
                    if (!group.empty()) {
                        choices.push_back(std::move(group));
                    }
                }
                scene.diagnostics.push_back({"vehicle_authored_context",
                    std::format("Original vehicle context {} provides {} groups of weapon ability choices.",
                        context.body.name,
                        choices.size())});
                return true;
            }

            /** @brief 显式替换某能力的原部件时，取消同一能力的自动部件选择。 */
            bool apply_vehicle_context_overrides(const Ebx &definition,
                View slots,
                std::vector<VehicleAbilityChoices> &choices,
                diagnostics::Failure &failure) {
                for (const auto &requested : options.variant_selections) {
                    if (choices.empty() || requested.slot >= slots.size() / 8) {
                        continue;
                    }
                    std::size_t slot;
                    if (!definition.internal(
                            slots.data() - definition.bytes.data() + requested.slot * 8, slot, failure)) {
                        return false;
                    }
                    if (definition.type(slot) != "254683b22805a2cacf746081516fe298" ||
                        definition.signature(slot) != "005e120e") {
                        continue;
                    }
                    View variants;
                    if (!definition.array(slot + 48, 8, variants, failure)) {
                        return false;
                    }
                    if (requested.variant >= variants.size() / 8) {
                        continue;
                    }
                    const auto start = variants.data() - definition.bytes.data();
                    std::size_t selected;
                    if (!definition.internal(start + requested.variant * 8, selected, failure)) {
                        return false;
                    }
                    View selected_ids;
                    if (definition.registered(definition.import_offsets, selected + 56) &&
                        !definition.external(selected + 56, selected_ids, failure)) {
                        return false;
                    }
                    for (std::size_t ordinal = 0; ordinal < variants.size() / 8; ++ordinal) {
                        if (ordinal == requested.variant) {
                            continue;
                        }
                        std::size_t variant;
                        if (!definition.internal(start + ordinal * 8, variant, failure)) {
                            return false;
                        }
                        if (definition.type(variant) != "7d2e4292526e581b2a516899eb9e8a52" ||
                            definition.signature(variant) != "953cde99" ||
                            !definition.registered(definition.import_offsets, variant + 56)) {
                            continue;
                        }
                        View ids;
                        if (!definition.external(variant + 56, ids, failure)) {
                            return false;
                        }
                        if (std::ranges::equal(selected_ids, ids)) {
                            continue;
                        }
                        std::erase_if(choices, [&](const auto &group) {
                            return std::ranges::any_of(group, [&](const auto &choice) {
                                return std::ranges::equal(choice, ids);
                            });
                        });
                    }
                }
                return true;
            }

            /** @brief 在原模型组件中解析两侧相位参数引用及其完整原始模型槽作用域。 */
            bool vehicle_track_phase_slots(const Document &entity,
                std::size_t component,
                std::array<View, 2> &slots,
                diagnostics::Failure &failure) {
                constexpr std::array<std::string_view, 2> side_slots{
                    "a1db2b329cb365988805f7f0b108abb5", "569dd659376e9cbfdc6e091a36ed766a"};
                View members;
                if (!entity.ebx.array(
                        component + VehicleModelComponent::shader_parameters_offset, 8, members, failure)) {
                    return false;
                }
                for (std::size_t i = 0; i < members.size(); i += 8) {
                    const auto at = static_cast<std::size_t>(members.data() - entity.ebx.bytes.data()) + i;
                    if (!little<std::uint64_t>(members, i) || !entity.ebx.registered(entity.ebx.import_offsets, at)) {
                        continue;
                    }
                    const Document *collection;
                    std::size_t member;
                    if (!follow(entity, at, collection, member, failure)) {
                        return false;
                    }
                    using Layout = ShaderParameterMember;
                    const auto &ebx = collection->ebx;
                    const auto bytes = ebx.bytes.first(ebx.data_end);
                    if (collection->body.ref.type_id != shader_parameter_collection_type ||
                        ebx.signature(ebx.object(0)) != "4848df8f" || ebx.type(member) != Layout::type ||
                        ebx.signature(member) != Layout::signature ||
                        !contains(bytes, member, Layout::parameter_offset + 16) ||
                        hex_bytes(bytes.subspan(member + Layout::parameter_offset, 16)) !=
                            "59567081a1a92fc7c1b1a01401800e57" ||
                        !ebx.registered(ebx.import_offsets, member + Layout::slot_offset)) {
                        continue;
                    }
                    View scope;
                    if (!ebx.external(member + Layout::slot_offset, scope, failure)) {
                        return false;
                    }
                    const auto file = hex_bytes(scope.first(16));
                    const auto side = std::ranges::find(side_slots, file);
                    if (side == side_slots.end() || !std::ranges::equal(scope.first(16), scope.last(16))) {
                        continue;
                    }
                    const auto ordinal = static_cast<std::size_t>(side - side_slots.begin());
                    if (!slots[ordinal].empty()) {
                        return unavailable_content(
                            failure, "Frostbite vehicle repeats an original track phase binding");
                    }
                    slots[ordinal] = scope;
                }
                if (std::ranges::any_of(slots, &View::empty)) {
                    return unavailable_content(
                        failure, "Frostbite vehicle lacks the verified left and right track parameters");
                }
                return true;
            }

            /** @brief 按编译输入位置查找原始 boxed 骨骼声明及其可选骨架选择器。 */
            bool track_bone_sources(const TrackMotionSources &sources,
                std::span<const std::uint32_t> inputs,
                std::span<TrackBoneSource> bindings,
                diagnostics::Failure &failure) {
                const auto &ebx = sources.graph->ebx;
                const auto data = ebx.bytes.first(ebx.data_end);
                constexpr std::size_t stride = 24;
                View parameters;
                if (!ebx.array(sources.resource_field - 16, stride, parameters, failure)) {
                    return false;
                }
                if (parameters.empty()) {
                    return unavailable_content(failure, "The track expression graph has no authored wheel parameters");
                }
                const auto declared = [&](View table,
                                          std::size_t position,
                                          std::size_t count,
                                          std::uint32_t hash,
                                          std::uint16_t flags,
                                          std::string_view type,
                                          std::string_view signature) {
                    for (std::size_t at = 0; at < table.size(); at += 16) {
                        const auto index = std::size_t{little<std::uint16_t>(table, at + 14)};
                        if (32ull + little<std::uint32_t>(table, at) == position &&
                            little<std::uint32_t>(table, at + 4) == count &&
                            little<std::uint32_t>(table, at + 8) == hash &&
                            little<std::uint16_t>(table, at + 12) == flags && contains(ebx.types, index * 16, 16) &&
                            contains(ebx.signatures, index * 4, 4) &&
                            hex_bytes(ebx.types.subspan(index * 16, 16)) == type &&
                            hex_bytes(ebx.signatures.subspan(index * 4, 4)) == signature) {
                            return true;
                        }
                    }
                    return false;
                };
                const auto start = static_cast<std::size_t>(parameters.data() - data.data());
                if (!declared(ebx.arrays,
                        start,
                        parameters.size() / stride,
                        0x7d30537e,
                        72,
                        "b5a954df59d64c846f34e08c7668c965",
                        "72eedd2f")) {
                    return unavailable_content(failure, "The track expression parameters have an unverified layout");
                }
                for (std::size_t at = 0; at < parameters.size(); at += stride) {
                    const auto value = little<std::uint32_t>(parameters, at + 16);
                    const auto input = std::ranges::find(inputs, value);
                    if (input == inputs.end() || little<std::uint32_t>(parameters, at + 20)) {
                        continue;
                    }
                    auto &binding = bindings[input - inputs.begin()];
                    const auto from = start + at + 8;
                    const auto relative = std::bit_cast<std::int64_t>(little<std::uint64_t>(parameters, at + 8));
                    if (binding.bone_field || relative < -static_cast<std::int64_t>(from) ||
                        relative > static_cast<std::int64_t>(data.size() - from)) {
                        return invalid_content(
                            failure, "The track expression repeats a bone input or has an invalid box");
                    }
                    const auto target = static_cast<std::size_t>(static_cast<std::int64_t>(from) + relative);
                    if (!contains(data, target, 16) ||
                        !declared(
                            ebx.boxes, target, 1, 0x5bdd8e96, 64, "cb43c562da6833423ae20fd60bee199c", "de23789b") ||
                        !ebx.registered(ebx.import_offsets, target + 8) ||
                        (little<std::uint64_t>(data, target) && !ebx.registered(ebx.import_offsets, target))) {
                        return unavailable_content(failure, "An original track input has an unverified bone reference");
                    }
                    binding = {little<std::uint64_t>(data, target) ? target : 0, target + 8};
                }
                if (std::ranges::find(bindings, 0, &TrackBoneSource::bone_field) != bindings.end()) {
                    return unavailable_content(failure, "The track expression lacks a requested original bone binding");
                }
                return true;
            }

            /** @brief 沿当前载具的表现代理回读已核验的履带程序，保持实际原始资源发生项。 */
            bool vehicle_track_motion_program(const Document &entity,
                View components,
                const TrackMotionProgram *&program,
                Body &body,
                TrackMotionSources &sources,
                diagnostics::Failure &failure) {
                using Presentation = VehiclePresentationComponent;
                const auto &ebx = entity.ebx;
                for (std::size_t i = 0; i < components.size(); i += 8) {
                    if (!little<std::uint64_t>(components, i)) {
                        continue;
                    }
                    std::size_t group;
                    if (!ebx.internal(components.data() - ebx.bytes.data() + i, group, failure)) {
                        return false;
                    }
                    if (ebx.type(group) != Presentation::group_type ||
                        ebx.signature(group) != Presentation::group_signature) {
                        continue;
                    }
                    View members;
                    if (!ebx.array(group + Presentation::members, 8, members, failure)) {
                        return false;
                    }
                    for (std::size_t j = 0; j < members.size(); j += 8) {
                        if (content.stop().stop_requested()) {
                            failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        const auto at = static_cast<std::size_t>(members.data() - ebx.bytes.data()) + j;
                        if (!little<std::uint64_t>(members, j) || ebx.registered(ebx.import_offsets, at)) {
                            continue;
                        }
                        std::size_t component;
                        if (!ebx.internal(at, component, failure)) {
                            return false;
                        }
                        const auto proxy_field = component + Presentation::proxy;
                        if (ebx.type(component) != Presentation::type ||
                            ebx.signature(component) != Presentation::signature ||
                            !ebx.registered(ebx.import_offsets, proxy_field)) {
                            continue;
                        }
                        const Document *proxy;
                        std::size_t proxy_root;
                        if (!follow(entity, proxy_field, proxy, proxy_root, failure)) {
                            return false;
                        }
                        const auto graph_field = proxy_root + Presentation::graph;
                        if (proxy->body.ref.type_id != vehicle_presentation_proxy_type ||
                            proxy->ebx.signature(proxy_root) != Presentation::proxy_signature ||
                            !proxy->ebx.registered(proxy->ebx.import_offsets, graph_field)) {
                            continue;
                        }
                        View graph_ids;
                        if (!proxy->ebx.external(graph_field, graph_ids, failure)) {
                            return false;
                        }
                        const auto native_file = hex_bytes(graph_ids.first(16));
                        const auto matched =
                            std::ranges::find(track_motion_programs, native_file, &TrackMotionProgram::file);
                        if (matched == track_motion_programs.end()) {
                            continue;
                        }
                        if (program) {
                            return unavailable_content(
                                failure, "The original vehicle declares more than one track motion graph");
                        }
                        const Document *graph;
                        std::size_t graph_root;
                        if (!follow(*proxy, graph_field, graph, graph_root, failure)) {
                            return false;
                        }
                        if (graph->body.ref.type_id != presentation_expression_type ||
                            graph->ebx.signature(graph_root) != Presentation::graph_signature) {
                            return unavailable_content(
                                failure, "The Frostbite track motion graph has an unverified layout");
                        }
                        std::optional<std::size_t> field;
                        if (!expression_program_field(graph->ebx, graph_root, field, failure)) {
                            return false;
                        }
                        if (!field) {
                            return unavailable_content(
                                failure, "The Frostbite track motion graph lacks a compiled resource");
                        }
                        std::string key, digest;
                        if (!graph->ebx.resource(*field, key, failure) ||
                            !content.body(graph->body.ref, expression_program_type, key, body, failure) ||
                            !crypto::sha256(std::as_bytes(View(body.bytes)), digest, failure, content.stop())) {
                            return false;
                        }
                        if (digest != matched->sha256) {
                            return unavailable_content(
                                failure, "The Frostbite track motion resource has an unverified program");
                        }
                        sources = {graph, *field};
                        program = &*matched;
                    }
                }
                if (!program) {
                    return unavailable_content(failure, "The original vehicle has no verified track motion graph");
                }
                return true;
            }

            /** @brief 用原 GameplayBone 映射将轮组旋转绑定到选定车身的局部骨骼。 */
            bool track_wheel_pose(const Document &definition,
                std::size_t variant,
                const TrackMotionProgram &program,
                const TrackMotionSources &sources,
                const std::array<TrackWheelRotation, 4> &rotations,
                VehicleBonePose &output,
                diagnostics::Failure &failure) {
                View frames;
                if (!definition.ebx.array(variant + 40, 96, frames, failure)) {
                    return false;
                }
                if (frames.size() != 96 || little<std::uint64_t>(frames, 88)) {
                    return unavailable_content(failure, "Track wheel playback requires the original vehicle body rig");
                }
                VehicleBonePose result;
                result.variant = variant;
                const auto rig_field = static_cast<std::size_t>(frames.data() - definition.ebx.bytes.data()) + 80;
                std::array<TrackBoneSource, 4> bindings;
                if (!follow(definition, rig_field, result.rig, result.root, failure) ||
                    !track_bone_sources(sources, program.wheel_inputs, bindings, failure)) {
                    return false;
                }
                std::map<std::uint16_t, std::size_t> written;
                for (std::size_t i = 0; i < bindings.size(); ++i) {
                    if (bindings[i].selector_field) {
                        return unavailable_content(
                            failure, "An original guide or drive input selects an unverified rig");
                    }
                    const Document *bone;
                    std::size_t bone_object;
                    std::optional<std::uint32_t> joint;
                    if (!follow(*sources.graph, bindings[i].bone_field, bone, bone_object, failure) ||
                        !gameplay_bone(*bone, bone_object, *result.rig, result.root, joint, failure)) {
                        return false;
                    }
                    if (!joint || *joint >= 0x8000) {
                        return unavailable_content(
                            failure, "An original track wheel has no unique body skeleton joint");
                    }
                    const auto &rotation = rotations[i];
                    std::string_view name;
                    if (!bone->ebx.string(bone_object + 24, name, failure)) {
                        return false;
                    }
                    scene.diagnostics.push_back({"vehicle_track_wheel_resolved",
                        std::format("Original {} uses body joint {} with angle {} at step {}.",
                            name,
                            *joint,
                            rotation.angle,
                            rotation.step)});
                    if (!rotation.step) {
                        continue;
                    }
                    const auto ordinal = static_cast<std::uint16_t>(*joint);
                    // 两个作者引用可落在同一主骨。保留过程中的最后一次实际覆盖。
                    auto &last_step = written[ordinal];
                    if (last_step > rotation.step) {
                        continue;
                    }
                    last_step = rotation.step;
                    result.deltas.insert_or_assign(ordinal, track_rotation_x(rotation.angle));
                }
                result.cache_id = ++last_vehicle_pose_id;
                output = std::move(result);
                return true;
            }

            /** @brief 从已认证编译图的查询结果重放负重轮悬挂行程，单位为米。 */
            bool suspension_travel(const TrackMotionProgram &program,
                View bytes,
                std::array<std::vector<float>, 2> &travel,
                std::array<std::vector<float>, 2> &road_travel,
                std::size_t road_step,
                diagnostics::Failure &failure) {
                const auto original_float = [&](std::size_t offset) {
                    return std::bit_cast<float>(little<std::uint32_t>(bytes, offset));
                };
                const float base = original_float(program.scale) + original_float(program.clearance);
                const float ray = base + original_float(program.extension);
                const float minimum = base - original_float(program.bump);
                for (auto &side : travel) {
                    side.resize(program.road_wheels);
                }
                using State = asset::VehicleSuspensionContact::State;
                std::size_t ordinal = 0;
                for (const auto &step : options.vehicle_track_motion) {
                    ++ordinal;
                    if (content.stop().stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (step.suspension_contacts) {
                        const auto &contacts = *step.suspension_contacts;
                        for (std::size_t side = 0; side < contacts.size(); ++side) {
                            if (contacts[side].size() != program.road_wheels) {
                                failure = {"invalid_preview",
                                    std::format(
                                        "The original suspension expects {} contacts per track.", program.road_wheels)};
                                return false;
                            }
                            for (std::size_t wheel = 0; wheel < contacts[side].size(); ++wheel) {
                                const auto &sample = contacts[side][wheel];
                                if (sample.state == State::pending) {
                                    continue;
                                }
                                const float distance = sample.state == State::miss ? ray : sample.distance_metres;
                                if (!std::isfinite(distance) || distance < 0.0f || distance > ray) {
                                    failure = {"invalid_preview",
                                        std::format(
                                            "Suspension contact distance must be within the original {} m query.",
                                            ray)};
                                    return false;
                                }
                                travel[side][wheel] = base - std::max(distance, minimum);
                            }
                        }
                    }
                    if (ordinal == road_step) {
                        road_travel = travel;
                    }
                }
                return true;
            }

            /** @brief 在编译骨骼输入的原 SkeletonID 作用域内解析关节序号。 */
            bool suspension_joint(const Document &graph,
                const TrackBoneSource &binding,
                const VehicleBonePose &pose,
                View selector,
                TrackSuspensionJoint &output,
                diagnostics::Failure &failure) {
                if (selector.empty() != (binding.selector_field == 0)) {
                    return unavailable_content(failure, "The authored suspension input selects a different rig scope");
                }
                if (binding.selector_field) {
                    View original;
                    if (!graph.ebx.external(binding.selector_field, original, failure)) {
                        return false;
                    }
                    if (!std::ranges::equal(selector, original)) {
                        return unavailable_content(
                            failure, "The selected track lacks the authored suspension SkeletonID");
                    }
                }
                const Document *bone;
                std::size_t object;
                std::optional<std::uint32_t> joint;
                if (!follow(graph, binding.bone_field, bone, object, failure) ||
                    !gameplay_bone(*bone, object, *pose.rig, pose.root, joint, failure)) {
                    return false;
                }
                if (!joint || *joint >= 0x8000) {
                    return unavailable_content(failure, "The suspension input has no unique joint in its original rig");
                }
                output = {static_cast<std::uint16_t>(*joint), little<std::uint32_t>(bone->ebx.bytes, object + 32)};
                return true;
            }

            /** @brief 分别重建原车身摆臂、负重轮和两条履带的局部姿态，保持编译写入顺序。 */
            bool track_suspension_pose(const Document &definition,
                const TrackMotionProgram &program,
                const TrackMotionSources &sources,
                View bytes,
                const std::array<std::optional<std::size_t>, 2> &variants,
                const std::optional<RoadWheelReplay> &road,
                std::array<VehicleBonePose, 3> &poses,
                diagnostics::Failure &failure) {
                std::array<std::vector<float>, 2> travel, road_travel;
                if (!suspension_travel(program, bytes, travel, road_travel, road ? road->step : 0, failure)) {
                    return false;
                }
                if (road) {
                    std::string author_digest;
                    if (!crypto::sha256(
                            std::as_bytes(View(sources.graph->body.bytes)), author_digest, failure, content.stop())) {
                        return false;
                    }
                    if (author_digest != program.author_sha256) {
                        return unavailable_content(
                            failure, "The original road wheel expression has unverified author bindings");
                    }
                }
                const float wobble_minimum = std::bit_cast<float>(little<std::uint32_t>(bytes, program.wobble_minimum));
                const float wobble_maximum = std::bit_cast<float>(little<std::uint32_t>(bytes, program.wobble_maximum));
                std::vector<std::uint32_t> inputs;
                for (const auto first : program.suspension_inputs) {
                    for (std::uint32_t wheel = 0; wheel < program.road_wheels; ++wheel) {
                        inputs.push_back(first + wheel * 72);
                        inputs.push_back(first + wheel * 72 + 24);
                        inputs.push_back(first + wheel * 72 + 48);
                    }
                }
                std::vector<TrackBoneSource> bindings(inputs.size());
                auto &body_pose = poses[0];
                CharacterBindPose rest;
                if (!track_bone_sources(sources, inputs, bindings, failure) ||
                    !skeleton_bind_pose(body_pose.rig->ebx, body_pose.root, {}, rest, failure, content.stop())) {
                    return false;
                }
                std::size_t input = 0;
                const auto &ebx = definition.ebx;
                for (std::size_t side = 0; side < variants.size(); ++side) {
                    auto &track = poses[side + 1];
                    track.variant = *variants[side];
                    View frames;
                    if (!ebx.array(track.variant + 40, 96, frames, failure)) {
                        return false;
                    }
                    if (frames.size() != 96) {
                        return unavailable_content(
                            failure, "Suspension playback requires one authored frame per track");
                    }
                    const auto frame = static_cast<std::size_t>(frames.data() - ebx.bytes.data());
                    if (!ebx.registered(ebx.import_offsets, frame + 72)) {
                        return unavailable_content(failure, "The selected track has no original SkeletonID");
                    }
                    View selector;
                    if (!ebx.external(frame + 72, selector, failure) ||
                        !follow(definition, frame + 80, track.rig, track.root, failure)) {
                        return false;
                    }
                    track.cache_id = ++last_vehicle_pose_id;
                    for (std::size_t wheel = 0; wheel < travel[side].size(); ++wheel) {
                        TrackSuspensionJoint wheel_joint, track_joint, arm_joint;
                        if (!suspension_joint(*sources.graph, bindings[input], body_pose, {}, wheel_joint, failure) ||
                            !suspension_joint(
                                *sources.graph, bindings[input + 1], track, selector, track_joint, failure) ||
                            !suspension_joint(*sources.graph, bindings[input + 2], body_pose, {}, arm_joint, failure)) {
                            return false;
                        }
                        input += 3;
                        if (wheel_joint.index >= rest.worlds.size() || arm_joint.index >= rest.worlds.size()) {
                            return invalid_content(failure, "A suspension bone is outside the authored body rig");
                        }
                        const auto &arm = rest.worlds[arm_joint.index];
                        const auto &wheel_rest = rest.worlds[wheel_joint.index];
                        const float dy = arm[13] - wheel_rest[13];
                        const float dz = arm[14] - wheel_rest[14];
                        const float rest_angle = std::atan2(dy, dz);
                        const float length = std::sqrt(dy * dy + dz * dz);
                        const float slide = travel[side][wheel];
                        const auto contact_angle = [&](float distance) {
                            return std::asin(std::sin(rest_angle) - (-distance / length));
                        };
                        const float angle = contact_angle(slide);
                        const float mirror = arm[0] >= 0.0f ? 1.0f : -1.0f;
                        const float rotation = (angle - rest_angle) * mirror;
                        const float longitudinal = (std::cos(angle) - std::cos(rest_angle)) * length;
                        if (!std::isfinite(rotation) || !std::isfinite(longitudinal)) {
                            return unavailable_content(failure, "An original suspension transform is nonfinite");
                        }
                        body_pose.deltas.insert_or_assign(arm_joint.index, track_rotation_x(rotation));
                        if (road) {
                            constexpr auto two_pi = std::bit_cast<float>(0x40c90fdbu);
                            constexpr auto degrees_to_radians = std::bit_cast<float>(0x3c8efa35u);
                            const float arm_at_write = (contact_angle(road_travel[side][wheel]) - rest_angle) * mirror;
                            if (!std::isfinite(arm_at_write)) {
                                return unavailable_content(
                                    failure, "The road wheel step has a nonfinite suspension angle");
                            }
                            const float spin = road->track_angles[side] - arm_at_write;
                            const float noise = road_wheel_random(wheel_joint.marker, road->state.entity_seed);
                            const float jitter = noise * two_pi;
                            float wobble = 0.0f;
                            if (road->state.side_health[side] < noise) {
                                wobble = ((wobble_minimum - wobble_minimum * noise) + wobble_maximum * noise) *
                                    degrees_to_radians;
                            }
                            auto y = identity;
                            const float cosine = std::cos(wobble), sine = std::sin(wobble);
                            y[0] = y[10] = cosine;
                            y[2] = -sine;
                            y[8] = sine;
                            const auto delta = compose(track_rotation_x(spin), compose(track_rotation_x(jitter), y));
                            body_pose.deltas.insert_or_assign(wheel_joint.index, delta);
                            scene.diagnostics.push_back({"vehicle_road_wheel_state_replayed",
                                std::format("Original {} wheel {} uses body joint {} with seed {} at step {}: "
                                            "spin {} rad, offset {} rad, wobble {} rad.",
                                    side == 0 ? "left" : "right",
                                    wheel + 1,
                                    wheel_joint.index,
                                    road->state.entity_seed,
                                    road->step,
                                    spin,
                                    jitter,
                                    wobble)});
                        }
                        auto offset = identity;
                        offset[13] = slide;
                        offset[14] = longitudinal;
                        track.deltas.insert_or_assign(track_joint.index, offset);
                        scene.diagnostics.push_back({"vehicle_suspension_contact_replayed",
                            std::format("Original {} wheel {} body joints {}/{} and SkeletonID {} track joint {}: "
                                        "travel {} m, longitudinal {} m, arm {} rad.",
                                side == 0 ? "left" : "right",
                                wheel + 1,
                                arm_joint.index,
                                wheel_joint.index,
                                hex_bytes(selector.last(16)),
                                track_joint.index,
                                slide,
                                longitudinal,
                                rotation)});
                    }
                }
                scene.diagnostics.push_back({"vehicle_suspension_state_unresolved",
                    "Runtime suspension queries and track damage mesh selection require separate source bindings."});
                return true;
            }

            bool vehicle(const Document &owner,
                std::size_t object,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure) {
                const Document *entity_document;
                std::size_t entity;
                if (!follow(owner, object + 104, entity_document, entity, failure)) {
                    return false;
                }
                const auto &entity_ebx = entity_document->ebx;
                using Component = VehicleModelComponent;
                if (entity_ebx.type(entity) != Component::entity_type ||
                    entity_ebx.signature(entity) != Component::entity_signature) {
                    return unavailable_content(failure, "Frostbite vehicle blueprint has an unverified entity layout");
                }
                View components;
                if (!entity_ebx.array(entity + Component::components_offset, 8, components, failure)) {
                    return false;
                }
                auto track_phases = options.vehicle_track_phases;
                TrackMotionSources motion_sources;
                const TrackMotionProgram *motion_program = nullptr;
                Body motion_body;
                TrackMotionFrame motion;
                if (!options.vehicle_track_motion.empty()) {
                    if (!vehicle_track_motion_program(
                            *entity_document, components, motion_program, motion_body, motion_sources, failure) ||
                        !replay_track_motion(*motion_program,
                            motion_body.bytes,
                            options.vehicle_track_motion,
                            motion,
                            failure,
                            content.stop())) {
                        return false;
                    }
                    track_phases = motion.phases;
                    scene.diagnostics.push_back({"vehicle_track_motion_replayed",
                        std::format("Original graph {} ResourceRef {} SHA-256 {} replayed {} steps.",
                            motion_program->file,
                            motion_body.ref.native_key.value_or(motion_body.ref.asset_id),
                            motion_program->sha256,
                            options.vehicle_track_motion.size())});
                }
                const Document *definition = nullptr;
                std::size_t root = 0;
                std::array<View, 2> track_slots;
                for (std::size_t index = 0; index < components.size(); index += 8) {
                    if (!little<std::uint64_t>(components, index)) {
                        continue;
                    }
                    std::size_t component;
                    if (!entity_ebx.internal(components.data() - entity_ebx.bytes.data() + index, component, failure)) {
                        return false;
                    }
                    if (entity_ebx.type(component) != Component::type ||
                        entity_ebx.signature(component) != Component::signature) {
                        continue;
                    }
                    if (definition) {
                        return unavailable_content(failure, "Frostbite vehicle declares multiple model components");
                    }
                    if (!follow(*entity_document, component + Component::model_offset, definition, root, failure)) {
                        return false;
                    }
                    if (track_phases && !vehicle_track_phase_slots(*entity_document, component, track_slots, failure)) {
                        return false;
                    }
                }
                if (!definition || definition->ebx.type(root) != "eb8a8ed2b9016705dd720bed201f5a9a" ||
                    definition->ebx.signature(root) != "a730e61f") {
                    return unavailable_content(failure, "Frostbite vehicle has an unverified model definition");
                }
                const auto &ebx = definition->ebx;
                View slots;
                if (!ebx.array(root + 104, 8, slots, failure)) {
                    return false;
                }
                const auto &requested = options.variant_selections;
                std::vector<VehicleAbilityChoices> context_choices;
                if (options.vehicle_context &&
                    (!vehicle_context_choices(owner, object, context_choices, failure) ||
                        !apply_vehicle_context_overrides(ebx, slots, context_choices, failure))) {
                    return false;
                }
                std::optional<std::size_t> body_variant;
                std::vector<std::size_t> part_variants, selected_variants;
                std::array<std::optional<std::size_t>, 2> track_variants;
                const auto remember_track_slot = [&](std::size_t slot, std::size_t variant) {
                    if (!track_phases || !ebx.registered(ebx.import_offsets, slot + 24)) {
                        return true;
                    }
                    View scope;
                    if (!ebx.external(slot + 24, scope, failure)) {
                        return false;
                    }
                    for (std::size_t side = 0; side < track_slots.size(); ++side) {
                        if (std::ranges::equal(scope, track_slots[side])) {
                            if (track_variants[side]) {
                                return unavailable_content(failure, "Frostbite vehicle repeats a selected track part");
                            }
                            track_variants[side] = variant;
                        }
                    }
                    return true;
                };
                struct PartSlot {
                    std::size_t index, object;
                };
                std::vector<PartSlot> other_parts;
                for (std::size_t index = 0; index < slots.size() / 8; ++index) {
                    std::size_t slot, category;
                    const Document *category_document;
                    if (!ebx.internal(slots.data() - ebx.bytes.data() + index * 8, slot, failure)) {
                        return false;
                    }
                    if (ebx.type(slot) != "254683b22805a2cacf746081516fe298" || ebx.signature(slot) != "005e120e") {
                        continue;
                    }
                    if (!follow(*definition, slot + 24, category_document, category, failure)) {
                        return false;
                    }
                    const auto &category_ebx = category_document->ebx;
                    if (category_ebx.type(category) != "bae6994ffb132ece40717bf784ce1f77" ||
                        category_ebx.signature(category) != "b8c32b17") {
                        continue;
                    }
                    std::string_view name;
                    if (!category_ebx.string(category + 24, name, failure)) {
                        return false;
                    }
                    const auto body =
                        ascii_equal(name, "common/gameplay/vehicles/template/meshdefinitionslots/vehicle_base");
                    const auto explicit_selection = requested_variant(index);
                    auto selected = explicit_selection;
                    View variants;
                    if ((!context_choices.empty() || body || selected) && !ebx.array(slot + 48, 8, variants, failure)) {
                        return false;
                    }
                    if (!body && !selected && !context_choices.empty()) {
                        for (std::size_t ordinal = 0; ordinal < variants.size() / 8; ++ordinal) {
                            std::size_t variant;
                            if (!ebx.internal(variants.data() - ebx.bytes.data() + ordinal * 8, variant, failure)) {
                                return false;
                            }
                            if (ebx.type(variant) != "7d2e4292526e581b2a516899eb9e8a52" ||
                                ebx.signature(variant) != "953cde99" ||
                                !ebx.registered(ebx.import_offsets, variant + 56)) {
                                continue;
                            }
                            View ids;
                            if (!ebx.external(variant + 56, ids, failure)) {
                                return false;
                            }
                            if (std::ranges::none_of(context_choices, [&](const auto &group) {
                                return std::ranges::any_of(group, [&](const auto &choice) {
                                    return std::ranges::equal(choice, ids);
                                });
                            })) {
                                continue;
                            }
                            if (selected) {
                                return unavailable_content(
                                    failure, "Frostbite vehicle context selects multiple variants in a slot");
                            }
                            selected = static_cast<std::uint32_t>(ordinal);
                        }
                    }
                    if (!body && !selected) {
                        if (!requested.empty()) {
                            other_parts.push_back({index, slot});
                        }
                        continue;
                    }
                    if (body && body_variant) {
                        return invalid_content(failure, "Frostbite vehicle repeats its original body slot");
                    }
                    const auto ordinal = selected.value_or(0u);
                    std::size_t variant;
                    if (ordinal >= variants.size() / 8) {
                        failure = {"scene_variant_unavailable", "Frostbite vehicle variant is outside its source slot"};
                        return false;
                    }
                    if (!ebx.internal(
                            variants.data() - ebx.bytes.data() + std::size_t{ordinal} * 8, variant, failure)) {
                        return false;
                    }
                    if (ebx.type(variant) != "7d2e4292526e581b2a516899eb9e8a52" ||
                        ebx.signature(variant) != "953cde99") {
                        return unavailable_content(failure, "Frostbite vehicle variant has an unverified layout");
                    }
                    if (!vehicle_variant(ebx, variant, index, ordinal, body, failure)) {
                        return false;
                    }
                    if (body) {
                        body_variant = variant;
                    } else {
                        if (!remember_track_slot(slot, variant)) {
                            return false;
                        }
                        part_variants.push_back(variant);
                    }
                    if (explicit_selection) {
                        selected_variants.push_back(variant);
                    }
                }
                if (selected_variants.size() != requested.size()) {
                    failure = {"scene_variant_unavailable", "Frostbite vehicle slot is outside the supported source"};
                    return false;
                }
                if (!body_variant) {
                    return unavailable_content(failure, "Frostbite vehicle model definition has no original body slot");
                }
                struct PartChoice {
                    View identity;
                    std::size_t source_variant;
                    std::size_t related_slots = 0;
                };
                std::vector<PartChoice> choices;
                for (const auto variant : selected_variants) {
                    if (!ebx.registered(ebx.import_offsets, variant + 56)) {
                        continue;
                    }
                    View ids;
                    if (!ebx.external(variant + 56, ids, failure)) {
                        return false;
                    }
                    if (std::ranges::none_of(choices, [&](const auto &choice) {
                        return std::ranges::equal(choice.identity, ids);
                    })) {
                        choices.push_back({ids, variant});
                    }
                }
                if (!choices.empty()) {
                    for (const auto &slot : other_parts) {
                        View variants;
                        if (!ebx.array(slot.object + 48, 8, variants, failure)) {
                            return false;
                        }
                        std::optional<std::size_t> related;
                        for (std::size_t index = 0; index < variants.size() / 8; ++index) {
                            std::size_t variant;
                            if (!ebx.internal(variants.data() - ebx.bytes.data() + index * 8, variant, failure)) {
                                return false;
                            }
                            if (ebx.type(variant) != "7d2e4292526e581b2a516899eb9e8a52" ||
                                ebx.signature(variant) != "953cde99" ||
                                !ebx.registered(ebx.import_offsets, variant + 56)) {
                                continue;
                            }
                            View candidate;
                            if (!ebx.external(variant + 56, candidate, failure)) {
                                return false;
                            }
                            const auto choice = std::ranges::find_if(choices, [&](const auto &item) {
                                return std::ranges::equal(candidate, item.identity);
                            });
                            if (choice == choices.end()) {
                                continue;
                            }
                            if (related) {
                                return unavailable_content(failure,
                                    "Frostbite vehicle slot has multiple variant matches for the selected original part choices");
                            }
                            if (!vehicle_variant(ebx, variant, slot.index, index, false, failure)) {
                                return false;
                            }
                            related = variant;
                            ++choice->related_slots;
                        }
                        if (related) {
                            if (!remember_track_slot(slot.object, *related)) {
                                return false;
                            }
                            part_variants.push_back(*related);
                        }
                    }
                    for (const auto &choice : choices) {
                        if (!choice.related_slots) {
                            continue;
                        }
                        const Document *source;
                        std::size_t unlock;
                        if (!follow(*definition, choice.source_variant + 56, source, unlock, failure)) {
                            return false;
                        }
                        if (source->ebx.type(unlock) != "1618266d97cf06e19171fc355666c470" ||
                            source->ebx.signature(unlock) != "9a830f8b") {
                            return unavailable_content(
                                failure, "Frostbite vehicle has an unverified part choice layout");
                        }
                        scene.diagnostics.push_back({"vehicle_shared_part_choice",
                            std::format("Original choice {} also selects parts in {} slots.",
                                hex_bytes(choice.identity.last(16)),
                                choice.related_slots)});
                    }
                }
                if (track_phases &&
                    (!track_variants[0] || !track_variants[1] || track_variants[0] == track_variants[1])) {
                    return unavailable_content(
                        failure, "Frostbite track phases require both original track parts to be selected");
                }
                std::array<VehicleBonePose, 3> poses;
                std::span<const VehicleBonePose> active_poses;
                if (motion_program) {
                    if (!track_wheel_pose(*definition,
                            *body_variant,
                            *motion_program,
                            motion_sources,
                            motion.wheels,
                            poses[0],
                            failure)) {
                        return false;
                    }
                    active_poses = std::span(poses).first(1);
                    if (motion.road_wheels || std::ranges::any_of(options.vehicle_track_motion, [](const auto &step) {
                        return step.suspension_contacts.has_value();
                    })) {
                        if (!track_suspension_pose(*definition,
                                *motion_program,
                                motion_sources,
                                motion_body.bytes,
                                track_variants,
                                motion.road_wheels,
                                poses,
                                failure)) {
                            return false;
                        }
                        active_poses = poses;
                    }
                }
                const auto *body_pose = active_poses.empty() ? nullptr : &active_poses.front();
                if (!bundle_variant(
                        *definition, *body_variant, placement, BundleReference::vehicle, failure, nullptr, body_pose)) {
                    return false;
                }
                for (const auto part_variant : part_variants) {
                    asset::SceneTransform mounted;
                    std::optional<TrackMaterialPhase> phase;
                    for (std::size_t side = 0; side < track_variants.size(); ++side) {
                        if (track_variants[side] == part_variant) {
                            phase.emplace((*track_phases)[side]);
                        }
                    }
                    const auto part_pose = std::ranges::find(active_poses, part_variant, &VehicleBonePose::variant);
                    if (!vehicle_part_placement(*definition,
                            *body_variant,
                            part_variant,
                            part_variants,
                            placement,
                            mounted,
                            failure,
                            active_poses) ||
                        !bundle_variant(*definition,
                            part_variant,
                            mounted,
                            BundleReference::vehicle,
                            failure,
                            phase ? &*phase : nullptr,
                            part_pose != active_poses.end() ? &*part_pose : body_pose)) {
                        return false;
                    }
                    if (phase && !phase->applied) {
                        return unavailable_content(
                            failure, "The original track phase has no prepared material consumer");
                    }
                }
                if (track_phases) {
                    scene.diagnostics.push_back({"vehicle_track_phases_bound",
                        std::format("Original material phase parameter 59567081: left {}, right {}.",
                            (*track_phases)[0],
                            (*track_phases)[1])});
                }
                scene.diagnostics.push_back({"vehicle_state_unresolved",
                    "The original vehicle reference is prepared. Default part selection, runtime states and decals need source bindings."});
                return true;
            }

            /** @brief 从装备的默认附件，经 Ability 的原始 progression 节点取出图形变体标识。 */
            bool equipment_unlocks(const Document &owner,
                std::size_t object,
                const Document &ability,
                std::size_t ability_root,
                std::set<std::string> &unlocks,
                diagnostics::Failure &failure) {
                View defaults, entries;
                if (!owner.ebx.array(object + 136, 8, defaults, failure) ||
                    !ability.ebx.array(ability_root + 184, 8, entries, failure)) {
                    return false;
                }
                std::set<std::string> progression;
                for (std::size_t at = 0; at < defaults.size(); at += 8) {
                    const Document *attachment;
                    std::size_t attachment_object;
                    if (!follow(owner,
                            defaults.data() - owner.ebx.bytes.data() + at,
                            attachment,
                            attachment_object,
                            failure)) {
                        return false;
                    }
                    if (attachment->ebx.type(attachment_object) != "8e16a8a608d518da092905ed1a3684cf" ||
                        attachment->ebx.signature(attachment_object) != "e83b6853") {
                        return unavailable_content(failure, "Frostbite equipment attachment layout is unsupported");
                    }
                    View ids;
                    if (!attachment->ebx.external(attachment_object + 48, ids, failure)) {
                        return false;
                    }
                    progression.insert(hex_bytes(ids));
                }
                const auto &ebx = ability.ebx;
                for (std::size_t at = 0; at < entries.size(); at += 8) {
                    std::size_t entry;
                    if (!ebx.internal(entries.data() - ebx.bytes.data() + at, entry, failure)) {
                        return false;
                    }
                    if (ebx.type(entry) != "5bf82c0b7fa82d18e08cdac1854a07ac" || ebx.signature(entry) != "f15ad185" ||
                        !ebx.registered(ebx.import_offsets, entry + 24)) {
                        continue;
                    }
                    View ids, effects;
                    if (!ebx.external(entry + 24, ids, failure)) {
                        return false;
                    }
                    if (!progression.contains(hex_bytes(ids))) {
                        continue;
                    }
                    if (!ebx.array(entry + 96, 8, effects, failure)) {
                        return false;
                    }
                    for (std::size_t effect_at = 0; effect_at < effects.size(); effect_at += 8) {
                        std::size_t effect;
                        if (!ebx.internal(effects.data() - ebx.bytes.data() + effect_at, effect, failure)) {
                            return false;
                        }
                        if (ebx.type(effect) != "086e5718a50c33eed5b4ddff17a2bbb9" ||
                            ebx.signature(effect) != "d4851004") {
                            unhandled_object(ability, effect);
                            continue;
                        }
                        View variants;
                        if (!ebx.array(effect + 24, 8, variants, failure)) {
                            return false;
                        }
                        for (std::size_t ordinal = 0; ordinal < variants.size(); ordinal += 8) {
                            if (!little<std::uint64_t>(variants, ordinal)) {
                                continue;
                            }
                            View variant;
                            if (!ebx.external(variants.data() - ebx.bytes.data() + ordinal, variant, failure)) {
                                return false;
                            }
                            unlocks.insert(hex_bytes(variant));
                        }
                    }
                }
                return !unlocks.empty() ||
                    unavailable_content(failure, "Frostbite equipment factory choices declare no model variants");
            }

            /** @brief 使用装备原始 Ability、Customization 和模型槽形成可切换的参考文档。 */
            bool equipment(const Document &owner,
                std::size_t object,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure) {
                const Document *ability, *customization, *definition;
                std::size_t ability_root, custom_root, definition_root;
                if (!follow(owner, object + 104, ability, ability_root, failure)) {
                    return false;
                }
                if (ability->ebx.type(ability_root) != "e0ac9c142b09167d686a230f25b99629" ||
                    ability->ebx.signature(ability_root) != "82189fe5") {
                    return unavailable_content(failure, "Frostbite equipment Ability layout is unsupported");
                }
                if (!follow(*ability, ability_root + 496, customization, custom_root, failure)) {
                    return false;
                }
                if (customization->ebx.type(custom_root) != "e6fdb25dbff42702152a84ce3eff529f" ||
                    customization->ebx.signature(custom_root) != "1a0376e8") {
                    return unavailable_content(failure, "Frostbite equipment Customization layout is unsupported");
                }
                if (!follow(*customization, custom_root + 40, definition, definition_root, failure)) {
                    return false;
                }
                const auto &ebx = definition->ebx;
                if (ebx.type(definition_root) != "eb8a8ed2b9016705dd720bed201f5a9a" ||
                    ebx.signature(definition_root) != "a730e61f") {
                    return unavailable_content(failure, "Frostbite equipment model definition layout is unsupported");
                }
                std::set<std::string> unlocks;
                View slots;
                if (!equipment_unlocks(owner, object, *ability, ability_root, unlocks, failure) ||
                    !ebx.array(definition_root + 104, 8, slots, failure)) {
                    return false;
                }
                const auto &requested = options.variant_selections;
                if (std::ranges::any_of(requested, [&](const auto &selection) {
                    return selection.slot >= slots.size() / 8;
                })) {
                    failure = {"scene_variant_unavailable", "Frostbite equipment slot ordinal is outside the source"};
                    return false;
                }
                std::size_t applied = 0;
                std::vector<std::size_t> selected_variants;
                for (std::size_t index = 0; index < slots.size() / 8; ++index) {
                    std::size_t slot;
                    if (!ebx.internal(slots.data() - ebx.bytes.data() + index * 8, slot, failure)) {
                        return false;
                    }
                    if (ebx.type(slot) != "254683b22805a2cacf746081516fe298" || ebx.signature(slot) != "005e120e") {
                        unhandled_object(*definition, slot);
                        continue;
                    }
                    const Document *category;
                    std::size_t category_object;
                    if (!follow(*definition, slot + 24, category, category_object, failure)) {
                        return false;
                    }
                    const auto &category_ebx = category->ebx;
                    std::string_view name;
                    if (category_ebx.type(category_object) != "bae6994ffb132ece40717bf784ce1f77" ||
                        category_ebx.signature(category_object) != "b8c32b17") {
                        unhandled_object(*category, category_object);
                        continue;
                    }
                    View variants;
                    if (!category_ebx.string(category_object + 24, name, failure) ||
                        !ebx.array(slot + 48, 8, variants, failure)) {
                        return false;
                    }
                    std::optional<std::size_t> selected;
                    if (const auto chosen = requested_variant(index)) {
                        selected = *chosen;
                        if (*selected >= variants.size() / 8) {
                            failure = {"scene_variant_unavailable",
                                "Frostbite equipment variant ordinal is outside the source slot"};
                            return false;
                        }
                        ++applied;
                    } else if (!variants.empty() &&
                        ascii_equal(name, "common/gameplay/weapons/template/definitionslots_weapons/weapon_base")) {
                        selected = 0;
                        scene.diagnostics.push_back({"equipment_reference_receiver",
                            "The receiver uses the first original model variant as the preview reference."});
                    } else {
                        for (std::size_t ordinal = 0; ordinal < variants.size() / 8; ++ordinal) {
                            std::size_t variant;
                            if (!ebx.internal(variants.data() - ebx.bytes.data() + ordinal * 8, variant, failure)) {
                                return false;
                            }
                            if (!ebx.registered(ebx.import_offsets, variant + 56)) {
                                continue;
                            }
                            View ids;
                            if (!ebx.external(variant + 56, ids, failure)) {
                                return false;
                            }
                            if (!unlocks.contains(hex_bytes(ids))) {
                                continue;
                            }
                            if (selected) {
                                scene.diagnostics.push_back({"equipment_variant_unresolved",
                                    std::format("Original slot {} has multiple default matches. Showing variant {}.",
                                        index,
                                        *selected)});
                                break;
                            }
                            selected = ordinal;
                        }
                    }
                    if (!selected) {
                        continue;
                    }
                    std::size_t variant;
                    if (!ebx.internal(variants.data() - ebx.bytes.data() + *selected * 8, variant, failure)) {
                        return false;
                    }
                    if (ebx.type(variant) != "7d2e4292526e581b2a516899eb9e8a52" ||
                        ebx.signature(variant) != "953cde99") {
                        return unavailable_content(failure, "Frostbite equipment model variant layout is unsupported");
                    }
                    selected_variants.push_back(variant);
                    scene.diagnostics.push_back({"equipment_selected_variant",
                        std::format("Original slot {} uses variant {} ({}).", index, *selected, name)});
                }
                if (applied != requested.size()) {
                    failure = {"scene_variant_unavailable", "Frostbite equipment slot layout is unsupported"};
                    return false;
                }
                if (!follow(*definition, definition_root + 208, equipment_skeleton, equipment_skeleton_root, failure)) {
                    return false;
                }
                for (const auto variant : selected_variants) {
                    if (!variant_attachment(*definition, variant, failure)) {
                        return false;
                    }
                }
                diagnostics::Failure issue;
                if (!equipment_pose(ebx,
                        definition_root,
                        equipment_skeleton->ebx,
                        equipment_skeleton_root,
                        selected_variants,
                        equipment_attachments,
                        equipment_frames,
                        issue,
                        content.stop())) {
                    if (issue.code != "unsupported_content") {
                        failure = std::move(issue);
                        return false;
                    }
                    scene.diagnostics.push_back({"equipment_mount_unresolved", std::move(issue.message)});
                } else {
                    scene.diagnostics.push_back({"equipment_reference_pose",
                        std::format("Prepared {} original joint matrices for the selected model variants.",
                            equipment_frames.size())});
                    const auto anchored = std::ranges::count_if(equipment_attachments, [](const auto &entry) {
                        return entry.second.used_in_pose;
                    });
                    if (anchored) {
                        scene.diagnostics.push_back({"equipment_attachment_pose",
                            std::format("Applied {} authored attachment offsets through their mapped skeleton joints.",
                                anchored)});
                    }
                }
                for (const auto variant : selected_variants) {
                    if (!bundle_variant(*definition, variant, placement, BundleReference::equipment, failure)) {
                        return false;
                    }
                }
                return true;
            }

            /** @brief 使用原始 GameplayBone 的哈希与骨架映射确认变体共享的附件关节。 */
            bool variant_attachment(const Document &definition, std::size_t variant, diagnostics::Failure &failure) {
                const auto &ebx = definition.ebx;
                const auto &rig = equipment_skeleton->ebx;
                if (rig.signature(equipment_skeleton_root) != "92dd7fe3") {
                    return true;
                }
                View frames;
                if (!ebx.array(variant + 40, 96, frames, failure)) {
                    return false;
                }
                if (frames.empty() || !little<std::uint64_t>(frames, 88)) {
                    return true;
                }
                asset::SceneTransform offset;
                if (!transform(frames, 0, offset, failure)) {
                    return false;
                }
                if (offset == identity) {
                    return true;
                }
                const auto first = static_cast<std::size_t>(frames.data() - ebx.bytes.data());
                if (!ebx.registered(ebx.import_offsets, first + 88) ||
                    !ebx.registered(ebx.import_offsets, first + 80)) {
                    return true;
                }
                View anchor_ids, rig_ids;
                if (!ebx.external(first + 88, anchor_ids, failure) || !ebx.external(first + 80, rig_ids, failure)) {
                    return false;
                }
                if (!std::ranges::equal(rig_ids.first(16), rig.file_guid) || !rig.exported_count ||
                    equipment_skeleton_root < 16 ||
                    !std::ranges::equal(rig_ids.last(16), rig.bytes.subspan(equipment_skeleton_root - 16, 16))) {
                    return true;
                }
                for (std::size_t at = 96; at < frames.size(); at += 96) {
                    View next_anchor, next_rig;
                    asset::SceneTransform next_offset;
                    if (!ebx.registered(ebx.import_offsets, first + at + 80) ||
                        !ebx.registered(ebx.import_offsets, first + at + 88)) {
                        return true;
                    }
                    if (!transform(frames, at, next_offset, failure) ||
                        !ebx.external(first + at + 88, next_anchor, failure) ||
                        !ebx.external(first + at + 80, next_rig, failure)) {
                        return false;
                    }
                    if (offset != next_offset || !std::ranges::equal(anchor_ids, next_anchor) ||
                        !std::ranges::equal(rig_ids, next_rig)) {
                        return true;
                    }
                }
                const Document *anchor;
                std::size_t anchor_object;
                std::optional<std::uint32_t> joint;
                if (!follow(definition, first + 88, anchor, anchor_object, failure) ||
                    !gameplay_bone(
                        *anchor, anchor_object, *equipment_skeleton, equipment_skeleton_root, joint, failure)) {
                    return false;
                }
                if (joint) {
                    equipment_attachments.emplace(variant, EquipmentAttachment{*joint, offset});
                }
                return true;
            }

            /** @brief 从模型包部件的原始布料引用回读同一网格的模拟与包裹数据。 */
            bool cloth_sources(const Document &bundle,
                const ModelBundlePart &part,
                ClothReference &reference,
                diagnostics::Failure &failure) {
                const Document *cloth, *wrapping, *simulation;
                std::size_t object, component, wrap, sim;
                if (!follow(bundle, part.cloth_field, cloth, object, failure)) {
                    return false;
                }
                const auto &ebx = cloth->ebx;
                if (ebx.type(object) != "c1068bbfeb13ae918ccd023eff53038e" || ebx.signature(object) != "bb9a1277") {
                    return unavailable_content(failure, "Frostbite model part uses an unverified cloth asset layout");
                }
                if (!ebx.internal(object + 104, component, failure)) {
                    return false;
                }
                if (ebx.type(component) != "75d4a2d5059500b70b0688c9ca2efe75" ||
                    ebx.signature(component) != "0d843a83") {
                    return unavailable_content(failure, "Frostbite cloth component uses an unverified layout");
                }
                View part_mesh, cloth_mesh;
                if (!bundle.ebx.external(part.mesh_field, part_mesh, failure) ||
                    !ebx.external(component + 192, cloth_mesh, failure)) {
                    return false;
                }
                if (!std::ranges::equal(part_mesh, cloth_mesh)) {
                    return unavailable_content(failure, "Frostbite cloth mesh differs from the model bundle part");
                }
                if (!follow(*cloth, component + 208, simulation, sim, failure) ||
                    !follow(*cloth, component + 216, wrapping, wrap, failure)) {
                    return false;
                }
                if (simulation->ebx.type(sim) != "05f3b3d272d9ddf56cdda03b96589ec6" ||
                    simulation->ebx.signature(sim) != "d389951f" ||
                    wrapping->ebx.type(wrap) != "a68de402d6901b1b93ab68dc439162e5" ||
                    wrapping->ebx.signature(wrap) != "00cbae2d") {
                    return unavailable_content(failure, "Frostbite cloth dependencies use an unverified layout");
                }
                std::string sim_key, wrap_key;
                Body sim_data, wrap_data;
                if (!simulation->ebx.resource(sim + 32, sim_key, failure) ||
                    !wrapping->ebx.resource(wrap + 32, wrap_key, failure) ||
                    !content.body(simulation->body.ref, "native:frostbite:res:85ac783d", sim_key, sim_data, failure) ||
                    !content.body(wrapping->body.ref, "native:frostbite:res:85ea8656", wrap_key, wrap_data, failure)) {
                    return false;
                }
                if (!cloth_reference(sim_data.bytes, wrap_data.bytes, content.stop(), reference, failure)) {
                    return false;
                }
                if (reference.rigid_region_lods) {
                    scene.diagnostics.push_back({"character_cloth_rigid_regions",
                        std::format(
                            "{} original cloth LODs use rigid regions evaluated from source triangles and bind matrices.",
                            reference.rigid_region_lods)});
                }
                scene.diagnostics.push_back({"character_cloth_sources",
                    std::format(
                        "Original cloth part {}: simulation {} ({} bytes), wrapping {} ({} bytes), "
                        "{} original wrapping LODs and {} LOD0 vertex records. Prepared {} source bone transforms.",
                        part.part,
                        sim_key,
                        sim_data.bytes.size(),
                        wrap_key,
                        wrap_data.bytes.size(),
                        reference.lod_vertices.size(),
                        reference.first_lod.size(),
                        reference.used_bones)});
                return true;
            }

            /** @brief 解析原始履带完好参考态中禁用的备选关节及其子链。
             * @note 原状态表以 GameplayBone 为基准。原程序为基准关节插入阈值 1，
             * 再以带符号相对索引和作者阈值装入备选关节。此处仅准备已核验的零阈值备选状态。
             */
            bool vehicle_reference_joints(const Document &definition,
                std::size_t variant,
                std::size_t frame,
                const Document &skeleton,
                std::size_t rig,
                std::vector<std::uint16_t> &inactive,
                diagnostics::Failure &failure) {
                using Layout = VehicleBoneStateLayout;
                const auto &ebx = definition.ebx;
                View groups;
                if (!ebx.array(variant + Layout::groups, 8, groups, failure)) {
                    return false;
                }
                if (groups.size() != 8 || !little<std::uint64_t>(groups, 0)) {
                    return true;
                }
                std::size_t group;
                if (!ebx.internal(groups.data() - ebx.bytes.data(), group, failure)) {
                    return false;
                }
                if (ebx.type(group) != Layout::group_type || ebx.signature(group) != Layout::group_signature ||
                    !ebx.registered(ebx.import_offsets, frame + 72) ||
                    !ebx.registered(ebx.import_offsets, group + Layout::skeleton_id) ||
                    !ebx.registered(ebx.import_offsets, group + Layout::skeleton)) {
                    return true;
                }
                View frame_selector, group_selector, frame_rig, group_rig, bindings;
                if (!ebx.external(frame + 72, frame_selector, failure) ||
                    !ebx.external(group + Layout::skeleton_id, group_selector, failure) ||
                    !ebx.external(frame + 80, frame_rig, failure) ||
                    !ebx.external(group + Layout::skeleton, group_rig, failure) ||
                    !ebx.array(group + Layout::bindings, 8, bindings, failure)) {
                    return false;
                }
                if (!std::ranges::equal(frame_selector, group_selector) || !std::ranges::equal(frame_rig, group_rig) ||
                    bindings.size() != 8 || !little<std::uint64_t>(bindings, 0)) {
                    return true;
                }
                std::size_t binding;
                if (!ebx.internal(bindings.data() - ebx.bytes.data(), binding, failure)) {
                    return false;
                }
                if (ebx.type(binding) != Layout::binding_type || ebx.signature(binding) != Layout::binding_signature ||
                    !ebx.registered(ebx.import_offsets, binding + Layout::gameplay_bone)) {
                    return true;
                }
                const Document *bone;
                std::size_t bone_object;
                std::optional<std::uint32_t> original_joint;
                View states;
                if (!follow(definition, binding + Layout::gameplay_bone, bone, bone_object, failure) ||
                    !gameplay_bone(*bone, bone_object, skeleton, rig, original_joint, failure) ||
                    !ebx.array(binding + Layout::states, 8, states, failure)) {
                    return false;
                }
                if (!original_joint || states.size() != 8 || !little<std::uint64_t>(states, 0)) {
                    return true;
                }
                std::string_view bone_name;
                if (!bone->ebx.string(bone_object + 24, bone_name, failure)) {
                    return false;
                }
                if (bone_name != "Track") {
                    return true;
                }
                std::size_t state;
                if (!ebx.internal(states.data() - ebx.bytes.data(), state, failure)) {
                    return false;
                }
                const auto bytes = ebx.bytes.first(ebx.data_end);
                if (ebx.type(state) != Layout::state_type || ebx.signature(state) != Layout::state_signature) {
                    return true;
                }
                if (!contains(bytes, state, Layout::state_bytes)) {
                    return invalid_content(failure, "Frostbite vehicle bone state exceeds its source object");
                }
                const auto threshold = std::bit_cast<float>(little<std::uint32_t>(bytes, state + Layout::threshold));
                if (threshold != 0.0f || bytes[state + Layout::flags] || bytes[state + Layout::flags + 1]) {
                    return true;
                }
                View parents;
                if (!skeleton.ebx.array(rig + 72, 4, parents, failure)) {
                    return false;
                }
                const auto alternate = std::int64_t{*original_joint} +
                    std::bit_cast<std::int32_t>(little<std::uint32_t>(bytes, state + Layout::relative_joint));
                if (alternate <= *original_joint || alternate >= 0x8000 ||
                    static_cast<std::uint64_t>(alternate) >= parents.size() / 4) {
                    return unavailable_content(
                        failure, "Frostbite vehicle bone state cannot resolve its alternate joint");
                }
                const auto first_inactive = static_cast<std::size_t>(alternate);
                for (auto n = first_inactive; n < parents.size() / 4; ++n) {
                    const auto parent = little<std::uint32_t>(parents, n * 4);
                    if (n == first_inactive || std::ranges::binary_search(inactive, parent)) {
                        inactive.push_back(static_cast<std::uint16_t>(n));
                    }
                }
                scene.diagnostics.push_back({"vehicle_authored_reference_state",
                    std::format(
                        "Original Track has active reference joint {} and inactive alternate joint {} at threshold {}.",
                        *original_joint,
                        alternate,
                        threshold)});
                return true;
            }

            /** @brief 沿变体的原始包 URI 和有序绑定记录恢复部件及其原始参考矩阵。 */
            bool bundle_variant(const Document &definition,
                std::size_t variant,
                const asset::SceneTransform &parent,
                BundleReference reference,
                diagnostics::Failure &failure,
                TrackMaterialPhase *track_phase = nullptr,
                const VehicleBonePose *wheel_pose = nullptr) {
                const auto character_reference = reference == BundleReference::character;
                const auto vehicle_reference = reference == BundleReference::vehicle;
                const auto &ebx = definition.ebx;
                if (ebx.type(variant) != "7d2e4292526e581b2a516899eb9e8a52" || ebx.signature(variant) != "953cde99") {
                    return unavailable_content(failure, "Frostbite model reference variant has an unverified layout");
                }
                View matrices, selection;
                std::string_view uri;
                const auto source = ebx.bytes.first(ebx.data_end);
                const auto third_person_field = variant + 24;
                if (!contains(source, third_person_field, 8)) {
                    return invalid_content(failure, "Frostbite model variant URI field exceeds its source object");
                }
                if (!character_reference && !little<std::uint32_t>(source, third_person_field)) {
                    return true;
                }
                const auto uri_field = character_reference ? variant + 96 : third_person_field;
                if (!ebx.array(variant + 32, 16, selection, failure) ||
                    !ebx.array(variant + 40, 96, matrices, failure) || !ebx.string(uri_field, uri, failure)) {
                    return false;
                }
                if (character_reference && !selection.empty()) {
                    return unavailable_content(
                        failure, "Frostbite character reference variant has unresolved native conditions");
                }
                if (uri.empty()) {
                    if (!character_reference) {
                        return true;
                    }
                    // Wisp 与 Raze 的原始服装变体明示空高清 URI，同时在同一记录声明普通第三人称包。
                    if (!ebx.string(third_person_field, uri, failure)) {
                        return false;
                    }
                    if (uri.empty()) {
                        return unavailable_content(
                            failure, "Frostbite character variant has no authored third-person bundle");
                    }
                    scene.diagnostics.push_back({"character_standard_reference_bundle",
                        std::format("The source variant declares the standard third-person bundle {}.", uri)});
                }
                Document bundle;
                if (!content.named_body(definition.body.ref, {model_bundle_type}, uri, bundle.body, failure) ||
                    !parse(bundle, failure)) {
                    return false;
                }
                std::vector<ModelBundlePart> parts;
                if (!model_bundle_parts(bundle.ebx, parts, failure)) {
                    return false;
                }
                const auto outer_partition = partition;
                partition = static_cast<std::uint32_t>(scene.partitions.size());
                scene.partitions.push_back({std::string(uri), bundle.body.ref.payload});
                const auto bytes = bundle.ebx.bytes.first(bundle.ebx.data_end);
                for (const auto &part : parts) {
                    if (!little<std::uint64_t>(bytes, part.mesh_field)) {
                        continue;
                    }
                    ClothModelPart cloth;
                    if (character_reference && little<std::uint64_t>(bytes, part.cloth_field)) {
                        diagnostics::Failure issue;
                        if (cloth_sources(bundle, part, cloth.reference, issue)) {
                            cloth.field = part.cloth_field;
                        } else {
                            if (issue.code != "missing_dependency" && issue.code != "ambiguous_dependency" &&
                                issue.code != "unsupported_content") {
                                failure = std::move(issue);
                                return false;
                            }
                            scene.diagnostics.push_back({"character_cloth_unresolved", std::move(issue.message)});
                        }
                    }
                    const auto basis = std::uint64_t{part.binding} * 96;
                    if (!contains(matrices, basis, 96)) {
                        return invalid_content(failure, "Frostbite model bundle binding is outside its variant table");
                    }
                    const auto matrix_at = static_cast<std::size_t>(matrices.data() - ebx.bytes.data()) + basis;
                    const Document *skeleton;
                    std::size_t joint_root;
                    if (!follow(definition, matrix_at + 80, skeleton, joint_root, failure)) {
                        return false;
                    }
                    if (skeleton->ebx.type(joint_root) != "83ef3aa41f0c43ee708517f5768a1b34" ||
                        skeleton->ebx.signature(joint_root) != "92dd7fe3") {
                        return unavailable_content(failure, "Frostbite model mesh references an unverified skeleton");
                    }
                    asset::SceneTransform local;
                    const Document *target;
                    std::size_t mesh_object;
                    std::optional<std::uint32_t> material_variation;
                    if (little<std::uint64_t>(bytes, part.material_variation_field)) {
                        std::uint32_t value;
                        if (!object_variation(bundle, part.material_variation_field, value, failure)) {
                            return false;
                        }
                        material_variation = value;
                    }
                    const bool apply_equipment_pose = reference == BundleReference::equipment &&
                        !equipment_frames.empty() && skeleton == equipment_skeleton &&
                        joint_root == equipment_skeleton_root;
                    const auto attachment = equipment_attachments.find(variant);
                    const bool placed_in_skin = apply_equipment_pose && attachment != equipment_attachments.end() &&
                        attachment->second.used_in_pose;
                    const CharacterBindPose *reference_bind = nullptr;
                    const auto bind_source =
                        vehicle_reference ? MeshSkinSource::vehicle_bind : MeshSkinSource::character_bind;
                    const auto *local_motion = wheel_pose && wheel_pose->rig == skeleton &&
                            wheel_pose->root == joint_root && !wheel_pose->deltas.empty()
                        ? &wheel_pose->deltas
                        : nullptr;
                    if (character_reference || vehicle_reference) {
                        diagnostics::Failure issue;
                        if (!bundle_part_bind(bundle,
                                part,
                                *skeleton,
                                joint_root,
                                bind_source,
                                reference_bind,
                                issue,
                                local_motion,
                                local_motion ? wheel_pose->cache_id : 0)) {
                            if (local_motion) {
                                failure = std::move(issue);
                                return false;
                            }
                            if (issue.code != "unsupported_content") {
                                failure = std::move(issue);
                                return false;
                            }
                            scene.diagnostics.push_back({vehicle_reference ? "vehicle_bind_override_unavailable"
                                                                           : "character_bind_override_unavailable",
                                std::move(issue.message)});
                        }
                    }
                    std::vector<std::uint16_t> inactive_joints;
                    if (vehicle_reference && reference_bind &&
                        !vehicle_reference_joints(
                            definition, variant, matrix_at, *skeleton, joint_root, inactive_joints, failure)) {
                        return false;
                    }
                    if (!transform(matrices, basis, local, failure) ||
                        !follow(bundle, part.mesh_field, target, mesh_object, failure) ||
                        !mesh(*target,
                            mesh_object,
                            compose(parent, local),
                            failure,
                            std::nullopt,
                            &bundle.body.ref,
                            std::nullopt,
                            material_variation,
                            apply_equipment_pose,
                            placed_in_skin ? &parent : nullptr,
                            reference_bind,
                            cloth.field ? &cloth : nullptr,
                            bind_source,
                            inactive_joints,
                            track_phase)) {
                        return false;
                    }
                }
                partition = outer_partition;
                return true;
            }

            /** @brief 按原始骨架和部件覆盖表准备已核验的主绑定矩阵。 */
            bool bundle_part_bind(const Document &bundle,
                const ModelBundlePart &part,
                const Document &skeleton,
                std::size_t object,
                MeshSkinSource bind_source,
                const CharacterBindPose *&output,
                diagnostics::Failure &failure,
                const MeshReferenceTransforms *local_motion,
                std::size_t motion_id) {
                View overrides;
                if (!model_bundle_skin_overrides(bundle.ebx, part, overrides, failure)) {
                    return false;
                }
                const auto key = std::tuple{skeleton.body.ref.asset_id,
                    object,
                    overrides.empty() ? std::string{} : bundle.body.ref.asset_id,
                    overrides.empty() ? std::size_t{0}
                                      : static_cast<std::size_t>(overrides.data() - bundle.ebx.bytes.data()),
                    motion_id};
                auto found = character_frames.find(key);
                if (found == character_frames.end()) {
                    CharacterBindPose frames;
                    if (!skeleton_bind_pose(
                            skeleton.ebx, object, overrides, frames, failure, content.stop(), local_motion)) {
                        return false;
                    }
                    found = character_frames.emplace(key, std::move(frames)).first;
                }
                output = &found->second;
                character_bind_override_parts += !overrides.empty() && bind_source == MeshSkinSource::character_bind;
                return true;
            }

            /** @brief 读取 GameMode 声明的原始值，不以图层名推定活动模式。 */
            bool game_mode(
                const Document &document, std::size_t clause, std::string_view &output, diagnostics::Failure &failure) {
                const Document *definition;
                std::size_t object;
                if (!follow(document, clause + 32, definition, object, failure)) {
                    return false;
                }
                if (definition->ebx.type(object) != "9fdb038fd020ba147deb85d68e444798" ||
                    definition->ebx.signature(object) != "62d33dc3") {
                    return unavailable_content(
                        failure, "Frostbite layer condition uses an unverified value declaration");
                }
                std::string_view key;
                View valid;
                if (!definition->ebx.string(object + 32, key, failure) ||
                    !definition->ebx.array(object + 24, 8, valid, failure)) {
                    return false;
                }
                if (key != "GameMode") {
                    return unavailable_content(failure, "Frostbite layer condition is outside the GameMode domain");
                }
                const auto index = std::uint64_t{*mode_ordinal} * 8;
                if (!contains(valid, index, 8)) {
                    failure = {"scene_mode_unavailable", "Mode ordinal is outside this scene's GameMode declaration"};
                    return false;
                }
                const auto field = valid.data() - definition->ebx.bytes.data() + index;
                if (!definition->ebx.string(field, output, failure)) {
                    return false;
                }
                if (selected_mode && !ascii_equal(*selected_mode, output)) {
                    return invalid_content(failure, "Frostbite layer clauses disagree on the selected GameMode value");
                }
                selected_mode = output;
                return true;
            }

            /** @brief 当前布局的条件按首条非空允许列表匹配实际模式，平台数组单独判定。 */
            bool layer_active(
                const Document &document, std::size_t object, bool &enabled, diagnostics::Failure &failure) {
                View platforms;
                if (!document.ebx.array(object + 192, 8, platforms, failure)) {
                    return false;
                }
                if (!platforms.empty()) {
                    return unavailable_content(failure, "Frostbite layer has unverified platform conditions");
                }
                const auto bytes = document.ebx.bytes.first(document.ebx.data_end);
                if (!contains(bytes, object + 216, 8)) {
                    return invalid_content(failure, "Frostbite layer condition pointer exceeds EBXD");
                }
                if (!little<std::uint64_t>(bytes, object + 216)) {
                    enabled = true;
                    return true;
                }
                if (!mode_ordinal) {
                    enabled = false;
                    return true;
                }
                const Document *condition_document;
                std::size_t condition;
                if (!follow(document, object + 216, condition_document, condition, failure)) {
                    return false;
                }
                if (condition_document->ebx.type(condition) != "ae5ebf1014b678b36035ab595d22ff55" ||
                    condition_document->ebx.signature(condition) != "af5b9160") {
                    return unavailable_content(failure, "Frostbite layer condition has an unverified layout");
                }
                View clauses;
                if (!condition_document->ebx.array(condition + 24, 8, clauses, failure)) {
                    return false;
                }
                for (std::size_t index = 0; index < clauses.size(); index += 8) {
                    const Document *clause_document;
                    std::size_t clause;
                    const auto field = clauses.data() - condition_document->ebx.bytes.data() + index;
                    if (!follow(*condition_document, field, clause_document, clause, failure)) {
                        return false;
                    }
                    if (clause_document->ebx.type(clause) != "1e68fdc60612a26525761fc39390a5c3" ||
                        clause_document->ebx.signature(clause) != "195b0dbd") {
                        return unavailable_content(failure, "Frostbite layer clause has an unverified layout");
                    }
                    View allowed;
                    if (!clause_document->ebx.array(clause + 24, 8, allowed, failure)) {
                        return false;
                    }
                    if (allowed.empty()) {
                        continue;
                    }
                    std::string_view mode;
                    if (!game_mode(*clause_document, clause, mode, failure)) {
                        return false;
                    }
                    enabled = false;
                    for (std::size_t offset = 0; offset < allowed.size(); offset += 8) {
                        std::string_view value;
                        const auto value_field = allowed.data() - clause_document->ebx.bytes.data() + offset;
                        if (!clause_document->ebx.string(value_field, value, failure)) {
                            return false;
                        }
                        if (ascii_equal(value, mode)) {
                            enabled = true;
                        }
                    }
                    return true;
                }
                enabled = true;
                return true;
            }

            bool layer(const Document &document,
                std::size_t object,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure) {
                bool enabled;
                diagnostics::Failure issue;
                if (!layer_active(document, object, enabled, issue)) {
                    if (issue.code != "unsupported_content") {
                        failure = std::move(issue);
                        return false;
                    }
                    unhandled_object(document, object);
                    scene.diagnostics.push_back({issue.code, std::move(issue.message)});
                    return true;
                }
                if (!enabled) {
                    ++filtered_layers;
                    return true;
                }
                std::string_view uri;
                asset::SceneTransform local;
                if (!document.ebx.string(object + 200, uri, failure) ||
                    !transform(document.ebx.bytes.first(document.ebx.data_end), object + 32, local, failure)) {
                    return false;
                }
                const auto key =
                    std::tuple{document.body.ref.source_path, document.body.ref.object_key, std::format("uri:{}", uri)};
                auto found = documents.find(key);
                if (found == documents.end()) {
                    Document target;
                    if (!content.named_body(
                            document.body.ref, {layer_type, menu_layer_type}, uri, target.body, failure) ||
                        !parse(target, failure)) {
                        return false;
                    }
                    if (target.ebx.objects.empty()) {
                        return invalid_content(failure, "Frostbite layer URI has no root object");
                    }
                    found = documents.emplace(key, std::move(target)).first;
                }
                const auto &target = found->second;
                if (target.body.ref.type_id == menu_layer_type) {
                    const auto root = target.ebx.object(0);
                    if (target.ebx.type(root) != "4af56ba03807a43f4b89e684fa831844" ||
                        target.ebx.signature(root) != "16202e2c") {
                        return unavailable_content(failure, "Frostbite menu layer uses an unverified layout");
                    }
                    // Build 26325108 的 Flow_PauseMenu 派生图层属于共享界面，来源保留在读取回执中。
                    ++filtered_layers;
                    return true;
                }
                const auto parent_partition = partition;
                partition = static_cast<std::uint32_t>(scene.partitions.size());
                scene.partitions.push_back({std::string(uri), target.body.ref.payload});
                material_ancestors.push_back(&document.body.ref);
                const auto ok = visit(target, target.ebx.object(0), compose(placement, local), failure);
                material_ancestors.pop_back();
                partition = parent_partition;
                return ok;
            }

            /** @brief 依次核对 TerrainEntityData、TerrainData 与 TerrainAsset 的原始导出身份和引用字段。 */
            bool terrain(const Document &document,
                std::size_t object,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure) {
                const Document *data_document;
                std::size_t data;
                asset::SceneTransform local;
                if (!follow(document, object + 144, data_document, data, failure) ||
                    !transform(document.ebx.bytes.first(document.ebx.data_end), object + 32, local, failure)) {
                    return false;
                }
                std::optional<TerrainDecalSource> decals;
                if (appearance) {
                    diagnostics::Failure issue;
                    if (!terrain_decals(document, object, decals.emplace(), issue)) {
                        decals.reset();
                        if (issue.code != "missing_dependency" && issue.code != "ambiguous_dependency" &&
                            issue.code != "unsupported_content") {
                            failure = std::move(issue);
                            return false;
                        }
                        scene.diagnostics.push_back({"terrain_decal_source_unavailable", std::move(issue.message)});
                    }
                }
                return terrain_data(
                    *data_document, data, compose(placement, local), failure, decals ? &*decals : nullptr);
            }

            /** @brief 沿地形实体的 d3e3908f 字段和包装对象的 e539a95d 字段回读贴花。 */
            bool terrain_decals(const Document &document,
                std::size_t object,
                TerrainDecalSource &source,
                diagnostics::Failure &failure) {
                const auto field = object + 152;
                const auto bytes = document.ebx.bytes.first(document.ebx.data_end);
                if (!contains(bytes, field, 8)) {
                    return invalid_content(failure, "Frostbite terrain decal reference is truncated");
                }
                if (little<std::uint64_t>(bytes, field) == 0) {
                    return true;
                }
                const Document *wrapper;
                std::size_t export_object;
                if (!follow(document, field, wrapper, export_object, failure)) {
                    return false;
                }
                if (wrapper->ebx.type(export_object) != "b3c82282355c1578c35b79d8e4ab5987" ||
                    wrapper->ebx.signature(export_object) != "43c7976b") {
                    return unavailable_content(failure, "Frostbite terrain decal wrapper uses an unverified layout");
                }
                std::string key;
                Body compiled;
                return wrapper->ebx.resource(export_object + 32, key, failure) &&
                    content.body(wrapper->body.ref, terrain_decals_type, key, compiled, failure) &&
                    read_terrain_decals(content, compiled, options.image_options, source, scene, failure);
            }

            /** @brief 从 MaterialGrid 的有序单元定位唯一原始动态贴花属性。 */
            bool decal_grid_property(const Ebx &grid,
                View rows,
                std::uint32_t row,
                std::uint32_t column,
                std::optional<std::size_t> &property,
                diagnostics::Failure &failure) {
                View columns;
                const auto row_field = static_cast<std::size_t>(rows.data() - grid.bytes.data()) + row * 8;
                if (!grid.array(row_field, 16, columns, failure)) {
                    return false;
                }
                if (columns.size() / 16 != rows.size() / 8) {
                    return unavailable_content(failure, "Frostbite terrain MaterialGrid rows use an unverified width");
                }
                View groups;
                const auto cell = static_cast<std::size_t>(columns.data() - grid.bytes.data()) + column * 16;
                if (!grid.array(cell, 8, groups, failure)) {
                    return false;
                }
                for (std::size_t g = 0; g < groups.size(); g += 8) {
                    View members;
                    const auto field = static_cast<std::size_t>(groups.data() - grid.bytes.data()) + g;
                    if (!grid.array(field, 16, members, failure)) {
                        return false;
                    }
                    for (std::size_t i = 0; i < members.size(); i += 16) {
                        const auto pointer = static_cast<std::size_t>(members.data() - grid.bytes.data()) + i;
                        std::size_t object;
                        if (!grid.internal(pointer, object, failure)) {
                            return false;
                        }
                        if (grid.type(object) != "186a4598459fdbb8283d09b6acac5c08" ||
                            grid.signature(object) != "1ec0d67a") {
                            continue;
                        }
                        if (property || little<std::uint32_t>(members, i + 8)) {
                            return unavailable_content(failure, "Frostbite terrain MaterialGrid property is ambiguous");
                        }
                        property = object;
                    }
                }
                return true;
            }

            /** @brief 按原始响应阈值及直连回退，绑定实际 DynamicDecalTemplate 的编译键。 */
            bool decal_grid_template(const Document &grid,
                std::size_t property,
                float response,
                TerrainDecalTemplatePlacement &value,
                diagnostics::Failure &failure) {
                const auto &ebx = grid.ebx;
                if (!contains(ebx.bytes.first(ebx.data_end), property, 40)) {
                    return invalid_content(failure, "Frostbite terrain decal property is truncated");
                }
                const Document *owner = &grid;
                auto field = property + 24;
                if (little<std::uint64_t>(ebx.bytes, property + 32)) {
                    const Document *selector;
                    std::size_t object;
                    if (!follow(grid, property + 32, selector, object, failure)) {
                        return false;
                    }
                    if (selector->ebx.type(object) != "6845cc62a0ab9a2208102e1c6c5c1022" ||
                        selector->ebx.signature(object) != "3270610d") {
                        return unavailable_content(
                            failure, "Frostbite terrain decal selector uses an unverified layout");
                    }
                    View entries;
                    if (!selector->ebx.array(object + 24, 16, entries, failure)) {
                        return false;
                    }
                    for (std::size_t i = 0; i < entries.size(); i += 16) {
                        const auto threshold = std::bit_cast<float>(little<std::uint32_t>(entries, i + 8));
                        if (!std::isfinite(threshold)) {
                            return invalid_content(
                                failure, "Frostbite terrain decal selector has a nonfinite threshold");
                        }
                        if (response >= threshold) {
                            if (little<std::uint64_t>(entries, i)) {
                                owner = selector;
                                field = static_cast<std::size_t>(entries.data() - selector->ebx.bytes.data()) + i;
                            }
                            break;
                        }
                    }
                }
                if (!little<std::uint64_t>(owner->ebx.bytes, field)) {
                    return true;
                }
                const Document *target;
                std::size_t object;
                if (!follow(*owner, field, target, object, failure)) {
                    return false;
                }
                if (target->ebx.type(object) != "d17a6ab7cecb825a2c848df8b9866ded" ||
                    target->ebx.signature(object) != "bcacbd29") {
                    return unavailable_content(failure, "Frostbite terrain decal template uses an unverified layout");
                }
                const auto bytes = target->ebx.bytes.first(target->ebx.data_end);
                if (!contains(bytes, object, 236)) {
                    return invalid_content(failure, "Frostbite terrain decal template is truncated");
                }
                // Build 26763170，143CD7BF0：模板的尺寸、缩放、幅值及扰动取自当前类型的原始字段。
                const auto scalar = [&](std::size_t offset) {
                    return std::bit_cast<float>(little<std::uint32_t>(bytes, object + offset));
                };
                value.material_key = little<std::uint64_t>(bytes, object + 152);
                std::ranges::copy(bytes.subspan(object + 168, 16), value.layer_guid.begin());
                value.width_jitter = scalar(184);
                value.scale = scalar(188);
                value.width = scalar(192);
                value.gain_jitter = scalar(204);
                value.gain = scalar(212);
                value.rotation_jitter = scalar(228);
                std::ranges::copy(bytes.subspan(object + 232, value.flags.size()), value.flags.begin());
                return true;
            }

            /** @brief 以文件中的初次材质查询准备地形贴花模板，保留无模板和范围外放置。 */
            bool terrain_decal_templates(View streaming,
                const asset::SceneTransform &world,
                TerrainDecalSource &decals,
                diagnostics::Failure &failure) {
                if (!world_document || terrain_decal_placements.empty()) {
                    return true;
                }
                if (world[0] != 1 || world[10] != 1 || world[2] || world[4] || world[6] || world[8] || world[12] ||
                    world[14]) {
                    return unavailable_content(
                        failure, "Frostbite terrain decal raster uses an unverified XZ transform");
                }
                const auto root = world_document->ebx.object(0);
                if (world_document->ebx.signature(root) != "0d03ab37") {
                    return unavailable_content(
                        failure, "Frostbite map MaterialGrid reference uses an unverified layout");
                }
                const Document *source;
                std::size_t grid;
                if (!follow(*world_document, root + 128, source, grid, failure)) {
                    return false;
                }
                const auto &ebx = source->ebx;
                if (ebx.type(grid) != "d672766ea4ad122b9fef48899aa25f92" || ebx.signature(grid) != "04ec309e") {
                    return unavailable_content(failure, "Frostbite terrain MaterialGrid uses an unverified layout");
                }
                View rows, aliases;
                std::vector<std::optional<TerrainDecalMaterialSample>> samples;
                if (!ebx.array(grid + 32, 8, rows, failure) || !ebx.array(grid + 40, 4, aliases, failure) ||
                    !sample_terrain_decal_materials(
                        streaming, terrain_decal_placements, samples, failure, content.stop())) {
                    return false;
                }
                if (rows.empty() || aliases.empty()) {
                    return unavailable_content(failure, "Frostbite terrain MaterialGrid has no original axes");
                }
                std::optional<std::size_t> fallback;
                if (!decal_grid_property(ebx, rows, 0, 0, fallback, failure)) {
                    return false;
                }
                std::map<std::uint64_t, std::size_t> selected;
                std::vector<TerrainDecalTemplatePlacement> resolved;
                std::size_t in_bounds = 0;
                for (std::size_t i = 0; i < samples.size(); ++i) {
                    if (!samples[i]) {
                        continue;
                    }
                    ++in_bounds;
                    const auto first = terrain_decal_placements[i].first_material;
                    const auto second = samples[i]->material;
                    const auto first_index = (first >> 20) * 4;
                    const auto second_index = (second >> 20) * 4;
                    if (!(second & 128) || !contains(aliases, first_index, 4) || !contains(aliases, second_index, 4)) {
                        return unavailable_content(
                            failure, "Frostbite terrain decal material key cannot address its axes");
                    }
                    const auto row = little<std::uint32_t>(aliases, first_index);
                    const auto column = little<std::uint32_t>(aliases, second_index);
                    if (row >= rows.size() / 8 || column >= rows.size() / 8) {
                        return invalid_content(
                            failure, "Frostbite terrain MaterialGrid alias exceeds the original axes");
                    }
                    std::optional<std::size_t> property;
                    if (!decal_grid_property(ebx, rows, row, column, property, failure)) {
                        return false;
                    }
                    if (!property) {
                        property = fallback;
                    }
                    TerrainDecalTemplatePlacement entry{terrain_decal_placements[i].xz};
                    if (property && !decal_grid_template(*source, *property, samples[i]->response, entry, failure)) {
                        return false;
                    }
                    if (entry.material_key) {
                        ++selected[entry.material_key];
                        resolved.push_back(entry);
                    }
                }
                scene.diagnostics.push_back({"terrain_decal_file_templates",
                    std::format(
                        "Original terrain decal placement: {} receivers in raster bounds, {}/{} initial template "
                        "keys resolved, {} distinct templates; event activation remains unresolved",
                        in_bounds,
                        resolved.size(),
                        terrain_decal_placements.size(),
                        selected.size())});
                for (const auto &[key, count] : selected) {
                    scene.diagnostics.push_back({"terrain_decal_template_key",
                        std::format("Original terrain decal template {:016x}: {} file placements", key, count)});
                }
                decals.templates = std::move(resolved);
                return true;
            }

            /** @brief 沿 TerrainData 的两级原生引用定位独立的 LayerGraphs RES。 */
            bool terrain_graph(
                const Document &document, std::size_t terrain_data, Body &graph, diagnostics::Failure &failure) {
                const Document *layer_data, *graph_asset;
                std::size_t layers, asset;
                if (!follow(document, terrain_data + 40, layer_data, layers, failure)) {
                    return false;
                }
                if (layer_data->ebx.type(layers) != "0c30dcc424bb077d68e11ed78d1859bb" ||
                    layer_data->ebx.signature(layers) != "845af23d") {
                    return unavailable_content(failure, "Frostbite terrain layer data uses an unverified layout");
                }
                if (!follow(*layer_data, layers + 32, graph_asset, asset, failure)) {
                    return false;
                }
                if (graph_asset->ebx.type(asset) != "dba1187fb463a8508765903fd4a9af77" ||
                    graph_asset->ebx.signature(asset) != "90f7d2e3") {
                    return unavailable_content(
                        failure, "Frostbite terrain layer graph asset uses an unverified layout");
                }
                std::string key;
                return graph_asset->ebx.resource(asset + 32, key, failure) &&
                    content.body(graph_asset->body.ref, terrain_graph_type, key, graph, failure);
            }

            /** @brief 在地图或独立地形文档中展开同一 TerrainData 源。 */
            bool terrain_data(const Document &document,
                std::size_t data,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure,
                TerrainDecalSource *decals = nullptr) {
                if (document.ebx.type(data) != "9da33aa890c8a92d18493ef2d0193868" ||
                    document.ebx.signature(data) != "6ae4dded") {
                    return unavailable_content(failure, "Frostbite terrain data uses an unverified layout");
                }
                const Document *asset_document;
                std::size_t terrain_asset;
                if (!follow(document, data + 32, asset_document, terrain_asset, failure)) {
                    return false;
                }
                if (asset_document->ebx.type(terrain_asset) != "427ff99865074e00a731bd7c6e5add1b" ||
                    asset_document->ebx.signature(terrain_asset) != "5076141a") {
                    return unavailable_content(failure, "Frostbite terrain asset uses an unverified layout");
                }
                std::string key;
                Body streaming;
                if (!asset_document->ebx.resource(terrain_asset + 48, key, failure) ||
                    !content.body(asset_document->body.ref, terrain_streaming_type, key, streaming, failure)) {
                    return false;
                }
                std::optional<Body> visual, graph;
                if (appearance) {
                    diagnostics::Failure issue;
                    if (!document.ebx.resource(data + 56, key, issue) ||
                        !content.body(document.body.ref, terrain_visual_type, key, visual.emplace(), issue)) {
                        if (issue.code != "missing_dependency" && issue.code != "unsupported_content") {
                            failure = std::move(issue);
                            return false;
                        }
                        visual.reset();
                        scene.diagnostics.push_back({"terrain_holes_unresolved", std::move(issue.message)});
                    }
                    issue = {};
                    if (!terrain_graph(document, data, graph.emplace(), issue)) {
                        if (issue.code != "missing_dependency" && issue.code != "unsupported_content" &&
                            issue.code != "ambiguous_dependency") {
                            failure = std::move(issue);
                            return false;
                        }
                        graph.reset();
                        scene.diagnostics.push_back({"terrain_layer_source_unavailable", std::move(issue.message)});
                    }
                    if (decals && !terrain_decal_templates(streaming.bytes, placement, *decals, issue)) {
                        if (issue.code != "missing_dependency" && issue.code != "unsupported_content" &&
                            issue.code != "ambiguous_dependency") {
                            failure = std::move(issue);
                            return false;
                        }
                        scene.diagnostics.push_back(
                            {"terrain_decal_template_source_unavailable", std::move(issue.message)});
                    }
                    if (unresolved_decal_placements) {
                        scene.diagnostics.push_back({"terrain_decal_placement_unresolved",
                            std::format("{} original terrain decal receivers have unresolved placement controls",
                                unresolved_decal_placements)});
                    }
                }
                return read_terrain(content,
                    streaming,
                    visual ? &*visual : nullptr,
                    graph ? &*graph : nullptr,
                    root_asset,
                    decals,
                    bundle_materials,
                    placement,
                    partition,
                    scene,
                    appearance,
                    failure);
            }

            bool group(const Document &document,
                std::size_t object,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure) {
                View entries;
                asset::SceneTransform world;
                if (!creation_transform(
                        document.ebx.bytes.first(document.ebx.data_end), object + 32, placement, world, failure) ||
                    !document.ebx.array(object + 144, 224, entries, failure)) {
                    return false;
                }
                for (std::size_t n = 0; n < entries.size(); n += 224) {
                    const auto at = entries.data() - document.ebx.bytes.data() + n;
                    View matrices, variants;
                    if (!document.ebx.array(at + 88, 64, matrices, failure) ||
                        (appearance && !document.ebx.array(at + 32, 8, variants, failure))) {
                        return false;
                    }
                    if (matrices.empty()) {
                        continue;
                    }
                    const Document *target;
                    std::size_t model;
                    if (!follow(document, at + 160, target, model, failure)) {
                        return false;
                    }
                    for (std::size_t matrix = 0; matrix < matrices.size(); matrix += 64) {
                        asset::SceneTransform local;
                        PlacementMaterialSource source{document.body.ref, {}, {}};
                        if (appearance &&
                            !static_selector(document, variants, matrices.size() / 64, matrix / 64, source, failure)) {
                            return false;
                        }
                        if (!transform(matrices, matrix, local, failure) ||
                            !mesh(*target, model, compose(world, local), failure, std::nullopt, nullptr, source)) {
                            return false;
                        }
                    }
                }
                return true;
            }

            /** @brief 读取与原始矩阵同序的变体表。尾部未存储的位置使用原始空选择值。 */
            bool static_selector(const Document &document,
                View variants,
                std::size_t placements,
                std::size_t index,
                PlacementMaterialSource &source,
                diagnostics::Failure &failure) {
                const auto stored = variants.size() / 8;
                // Build 26325108 的 e2ffcc45 保留中间空槽，非空表在最后一个非空引用处结束。
                if (stored > placements ||
                    (stored && stored < placements && !little<std::uint64_t>(variants, variants.size() - 8))) {
                    source.selector_failure = diagnostics::Failure{"unsupported_content",
                        "Frostbite placement matrix and variation arrays do not use a verified parallel layout"};
                    return true;
                }
                if (index >= stored) {
                    source.selector = 0;
                    return true;
                }
                const auto field = static_cast<std::size_t>(variants.data() - document.ebx.bytes.data()) + index * 8;
                return placement_selector(document, field, source, failure);
            }

            /** @brief 区分原始空选择值与无法解析的非空 ObjectVariation 引用。 */
            bool placement_selector(const Document &document,
                std::size_t field,
                PlacementMaterialSource &source,
                diagnostics::Failure &failure) {
                const auto &ebx = document.ebx;
                if (!contains(ebx.bytes.first(ebx.data_end), field, 8)) {
                    return invalid_content(failure, "Frostbite material selection is truncated");
                }
                if (!little<std::uint64_t>(ebx.bytes, field) && !ebx.registered(ebx.pointers, field) &&
                    !ebx.registered(ebx.import_offsets, field)) {
                    source.selector = 0;
                    return true;
                }
                std::uint32_t value;
                if (object_variation(document, field, value, failure, &source.selector_asset)) {
                    source.selector = value;
                    return true;
                }
                if (failure.code != "missing_dependency" && failure.code != "ambiguous_dependency" &&
                    failure.code != "unsupported_content") {
                    return false;
                }
                source.selector_failure = std::exchange(failure, {});
                return true;
            }

            /** @brief 读取实体或部件指向的原始 ObjectVariation 键。 */
            bool object_variation(
                const Document &document, std::size_t field, std::uint32_t &output, diagnostics::Failure &failure,
                std::string *source_asset = nullptr) {
                const Document *target;
                std::size_t object;
                if (!follow(document, field, target, object, failure)) {
                    return false;
                }
                const auto &ebx = target->ebx;
                if (ebx.type(object) != "235f2a9c2c2819d359772c072bc47082" || ebx.signature(object) != "88f148dc") {
                    return unavailable_content(failure, "Frostbite ObjectVariation has an unverified source layout");
                }
                if (!contains(ebx.bytes.first(ebx.data_end), object + 32, 4)) {
                    return invalid_content(failure, "Frostbite ObjectVariation source is truncated");
                }
                output = little<std::uint32_t>(ebx.bytes, object + 32);
                if (source_asset) {
                    *source_asset = target->body.ref.asset_id;
                }
                return true;
            }

            bool mesh(const Document &document,
                std::size_t object,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure,
                std::optional<ModelGroupSource> frame_source = std::nullopt,
                const asset::AssetRef *material_source = nullptr,
                std::optional<PlacementMaterialSource> placement_source = std::nullopt,
                std::optional<std::uint32_t> bundle_variation = std::nullopt,
                bool apply_equipment_pose = false,
                const asset::SceneTransform *skinned_placement = nullptr,
                const CharacterBindPose *reference_bind = nullptr,
                const ClothModelPart *cloth = nullptr,
                MeshSkinSource bind_source = MeshSkinSource::character_bind,
                std::span<const std::uint16_t> inactive_joints = {},
                TrackMaterialPhase *track_phase = nullptr) {
                const auto section_scope = frame_source ? &frame_source->document.body.ref
                    : material_source                   ? material_source
                    : appearance && placement_source    ? &placement_source->group
                                                        : nullptr;
                const auto key = std::tuple{document.body.ref.asset_id,
                    object,
                    section_scope ? section_scope->asset_id : std::string{},
                    frame_source ? frame_source->object : 0,
                    appearance && placement_source ? placement_source->selector : bundle_variation,
                    appearance && placement_source && placement_source->selector == 0 ? partition : 0,
                    apply_equipment_pose,
                    reference_bind,
                    reference_bind ? bind_source : MeshSkinSource::model_group,
                    cloth ? cloth->field : std::size_t{0},
                    std::vector<std::uint16_t>(inactive_joints.begin(), inactive_joints.end()),
                    track_phase ? std::optional{track_phase->value} : std::nullopt};
                auto found = mesh_indices.find(key);
                if (found == mesh_indices.end()) {
                    if (object != document.ebx.object(0) || !model_type(document.body.ref.type_id)) {
                        unhandled_object(document, object);
                        return true;
                    }
                    Body resource;
                    asset::ModelGeometry geometry;
                    diagnostics::Failure issue;
                    std::vector<MeshSectionSource> section_sources;
                    MeshReferenceTransforms frames;
                    if (frame_source && !model_group_frames(*frame_source, frames, failure)) {
                        return false;
                    }
                    std::optional<MeshSkinPose> skin;
                    std::vector<asset::SceneTransform> render_bones;
                    std::vector<std::uint16_t> state_joints(inactive_joints.begin(), inactive_joints.end());
                    if (apply_equipment_pose) {
                        skin.emplace(equipment_frames, MeshSkinSource::equipment_pose);
                    } else if (reference_bind) {
                        const auto &ebx = document.ebx;
                        const auto render_bones_field = object + 224;
                        if (!cloth && ebx.type(object) == "ece52a9517fd5861e538557f91e125b7" &&
                            ebx.signature(object) == "2f99af0c" &&
                            ebx.registered(ebx.import_offsets, render_bones_field)) {
                            const Document *bones;
                            std::size_t bones_object;
                            diagnostics::Failure bones_failure;
                            if (!follow(document, render_bones_field, bones, bones_object, bones_failure) ||
                                !render_bones_bind_pose(bones->ebx,
                                    bones_object,
                                    *reference_bind,
                                    render_bones,
                                    state_joints,
                                    bones_failure,
                                    content.stop())) {
                                if (bones_failure.code != "unsupported_content" &&
                                    bones_failure.code != "missing_dependency") {
                                    failure = std::move(bones_failure);
                                    return false;
                                }
                                scene.diagnostics.push_back(
                                    {bind_source == MeshSkinSource::vehicle_bind ? "vehicle_render_bones_unavailable"
                                                                                 : "character_render_bones_unavailable",
                                        std::move(bones_failure.message)});
                            }
                        }
                        skin.emplace(reference_bind->palette, bind_source, render_bones, state_joints);
                    } else if (!frames.empty()) {
                        skin.emplace(frames, MeshSkinSource::model_group);
                    }
                    const auto read_geometry = [&](const ClothReference *cloth_reference_pose) {
                        return mesh_geometry(content,
                            resource,
                            0,
                            geometry,
                            issue,
                            true,
                            skin ? &*skin : nullptr,
                            prefab_reference_geometry || placement_source || cloth_reference_pose ||
                                    !state_joints.empty()
                                ? &section_sources
                                : nullptr,
                            appearance != nullptr,
                            cloth_reference_pose);
                    };
                    const bool has_resource = payload_resource(content, document.body, mesh_set_type, resource, issue);
                    auto prepared = has_resource && read_geometry(cloth ? &cloth->reference : nullptr);
                    if (!prepared && has_resource && cloth && issue.code == "unsupported_content") {
                        scene.diagnostics.push_back({"character_cloth_unresolved", std::move(issue.message)});
                        issue = {};
                        prepared = read_geometry(nullptr);
                    }
                    if (!prepared) {
                        if (issue.code != "unsupported_content") {
                            failure = std::move(issue);
                            return false;
                        }
                        found = mesh_indices.emplace(key, SceneMesh{{}, std::move(issue)}).first;
                    } else {
                        std::optional<TrackMaterialPhase> material_phase;
                        if (track_phase) {
                            material_phase.emplace(track_phase->value);
                        }
                        std::vector<std::uint32_t> indices;
                        std::size_t inactive_triangles = 0;
                        std::size_t mixed_state_triangles = 0;
                        for (auto &section : geometry.meshes) {
                            const auto *source =
                                section_sources.empty() ? nullptr : &section_sources[section.surface_index];
                            const bool depth_section = source && !source->surface;
                            if (depth_section && (!appearance || !source->depth)) {
                                continue;
                            }
                            if (depth_section && !source->software_half_position && !source->software_float_position) {
                                auto &unresolved = unresolved_depth_sections["unsupported_vertex_layout"];
                                if (!unresolved.count) {
                                    unresolved.sample_asset = document.body.ref.asset_id;
                                    unresolved.cause.message =
                                        "The section has no verified original software position stream.";
                                }
                                ++unresolved.count;
                                continue;
                            }
                            if (source && !source->inactive_joint_weights.empty()) {
                                const auto &weights = source->inactive_joint_weights;
                                inactive_triangles += std::erase_if(section.triangles, [&](const auto &triangle) {
                                    if (std::ranges::all_of(triangle, [&](auto vertex) {
                                        return weights[vertex] == 255;
                                    })) {
                                        return true;
                                    }
                                    if (std::ranges::any_of(triangle, [&](auto vertex) {
                                        return weights[vertex] != 0;
                                    })) {
                                        ++mixed_state_triangles;
                                    }
                                    return false;
                                });
                                if (section.triangles.empty()) {
                                    continue;
                                }
                            }
                            const auto index = static_cast<std::uint32_t>(scene.meshes.size());
                            const auto original_slot = section.material_slot;
                            const auto slot = static_cast<std::uint32_t>(scene.material_keys.size());
                            section.material_slot = slot;
                            diagnostics::Failure section_failure;
                            if (appearance && source &&
                                !bind_section(document,
                                    *source,
                                    index,
                                    section,
                                    material_source,
                                    placement_source,
                                    bundle_variation,
                                    section_failure,
                                    material_phase ? &*material_phase : nullptr)) {
                                if (depth_section &&
                                    (section_failure.code == "unsupported_content" ||
                                        section_failure.code == "missing_dependency" ||
                                        section_failure.code == "ambiguous_dependency")) {
                                    auto &unresolved = unresolved_depth_sections[section_failure.code];
                                    if (!unresolved.count) {
                                        unresolved.sample_asset = document.body.ref.asset_id;
                                        unresolved.cause = std::move(section_failure);
                                    }
                                    ++unresolved.count;
                                    continue;
                                }
                                failure = std::move(section_failure);
                                return false;
                            }
                            indices.push_back(index);
                            scene.material_keys.push_back(std::move(geometry.material_keys.at(original_slot)));
                            scene.meshes.push_back(std::move(section));
                        }
                        if (inactive_triangles) {
                            scene.diagnostics.push_back({"vehicle_inactive_reference_triangles",
                                std::format("{} source triangles are fully weighted to inactive vehicle joints.",
                                    inactive_triangles)});
                        }
                        if (mixed_state_triangles) {
                            scene.diagnostics.push_back({"vehicle_mixed_state_geometry_unresolved",
                                std::format("{} source triangles have mixed active and inactive vehicle joint weights.",
                                    mixed_state_triangles)});
                        }
                        const auto &diagnostic = geometry.skeleton_diagnostic;
                        if (diagnostic && diagnostic->code == "cloth_reference_pose") {
                            scene.diagnostics.push_back({"character_cloth_reference_pose", diagnostic->message});
                        }
                        if (diagnostic &&
                            (diagnostic->code == "character_render_bones_reference_pose" ||
                                diagnostic->code == "vehicle_render_bones_reference_pose")) {
                            scene.diagnostics.push_back({diagnostic->code, diagnostic->message});
                        }
                        found = mesh_indices
                                    .emplace(key,
                                        SceneMesh{std::move(indices),
                                            {},
                                            diagnostic && diagnostic->code == "skin_palette_unresolved",
                                            diagnostic && diagnostic->code == "part_selection_unresolved",
                                            diagnostic && diagnostic->code == "equipment_reference_pose",
                                            diagnostic && diagnostic->code == "character_reference_pose",
                                            diagnostic && diagnostic->code == "vehicle_reference_pose",
                                            material_phase && material_phase->applied})
                                    .first;
                    }
                }
                if (found->second.unavailable) {
                    ++unavailable;
                    const auto &cause = *found->second.unavailable;
                    auto record = std::ranges::find_if(unavailable_causes, [&](const auto &entry) {
                        return cause.code == entry.cause.code && cause.message == entry.cause.message;
                    });
                    if (record == unavailable_causes.end()) {
                        unavailable_causes.push_back({cause, document.body.ref.asset_id, 1});
                    } else {
                        ++record->count;
                    }
                    return true;
                }
                source_space_placements += found->second.source_space;
                reference_part_placements += found->second.part_reference;
                character_bind_placements += found->second.used_character_bind;
                vehicle_bind_placements += found->second.used_vehicle_bind;
                const auto &world =
                    skinned_placement && found->second.used_equipment_pose ? *skinned_placement : placement;
                if (track_phase && found->second.used_track_phase) {
                    track_phase->applied = true;
                }
                for (const auto index : found->second.indices) {
                    scene.instances.push_back({index, partition, world});
                }
                return true;
            }

            bool bind_section(const Document &document,
                const MeshSectionSource &source,
                std::uint32_t index,
                const asset::MeshData &mesh,
                const asset::AssetRef *material_source,
                std::optional<PlacementMaterialSource> placement_source,
                std::optional<std::uint32_t> bundle_variation,
                diagnostics::Failure &failure,
                TrackMaterialPhase *track_phase) {
                diagnostics::Failure issue;
                bool ready;
                if (!placement_source) {
                    if (bundle_variation && !source.additive_variation) {
                        ready = unavailable_content(
                            issue, "Frostbite bundle variation has no verified additive section key");
                    } else {
                        ready = bundle_materials.bind(material_source ? *material_source : root_asset,
                            document.body.ref,
                            source.compiled_key + bundle_variation.value_or(0),
                            source,
                            index,
                            mesh,
                            *appearance,
                            issue,
                            track_phase);
                    }
                } else if (placement_source->selector) {
                    ready = bundle_materials.bind_placement(placement_source->group,
                        material_ancestors,
                        document.ebx,
                        *placement_source->selector,
                        placement_source->selector_asset,
                        source,
                        index,
                        mesh,
                        *appearance,
                        issue);
                } else if (placement_source->selector_failure) {
                    issue = *placement_source->selector_failure;
                    ready = false;
                } else {
                    ready =
                        unavailable_content(issue, "Frostbite static placement has no verified variation selection");
                }
                if (source.depth && source.surface) {
                    const bool depth_prepared = ready &&
                        std::ranges::any_of(appearance->model_slots.back().vertex_candidates, [](const auto &v) {
                        return v.selected && v.camera_depth_prepass.has_value();
                    });
                    if (!depth_prepared) {
                        auto &unresolved = unresolved_depth_sections[ready ? "unverified_shared_prepass" : issue.code];
                        if (!unresolved.count) {
                            unresolved.sample_asset = document.body.ref.asset_id;
                            unresolved.cause.message = ready
                                ? localization::Text(
                                      "The original surface section also declares camera depth, but its shared prepass is unverified.")
                                : issue.message;
                        }
                        ++unresolved.count;
                    }
                }
                if (ready) {
                    return true;
                }
                if (source.depth && !source.surface) {
                    failure = std::move(issue);
                    return false;
                }
                const auto selected = bundle_variation && source.additive_variation
                    ? std::optional{source.compiled_key + *bundle_variation}
                    : std::nullopt;
                return record_section_material_failure(mesh,
                    document.body.name.empty() ? document.body.ref.asset_id : document.body.name,
                    source.compiled_key,
                    selected,
                    *appearance,
                    std::move(issue),
                    failure);
            }

            ContentRead &content;
            const asset::SceneReadOptions &options;
            const asset::AssetRef &root_asset;
            asset::SceneGeometry &scene;
            asset::AppearanceData *appearance;
            BundleMaterials bundle_materials;
            MeshReferenceTransforms equipment_frames;
            std::map<std::size_t, EquipmentAttachment> equipment_attachments;
            std::map<std::tuple<std::string, std::size_t, std::string, std::size_t, std::size_t>, CharacterBindPose>
                character_frames;
            std::size_t last_vehicle_pose_id = 0;
            const Document *equipment_skeleton = nullptr;
            std::size_t equipment_skeleton_root = 0;
            std::map<std::tuple<std::filesystem::path, std::optional<std::string>, std::string>, Document> documents;
            std::map<std::tuple<std::string,
                         std::size_t,
                         std::string,
                         std::size_t,
                         std::optional<std::uint32_t>,
                         std::uint32_t,
                         bool,
                         const CharacterBindPose *,
                         MeshSkinSource,
                         std::size_t,
                         std::vector<std::uint16_t>,
                         std::optional<float>>,
                SceneMesh>
                mesh_indices;
            std::vector<const asset::AssetRef *> material_ancestors;
            std::map<std::string, std::size_t> unhandled_layouts;
            std::map<std::uint32_t, ReflectionVolumeSources> reflection_sources;
            std::optional<diagnostics::Failure> area_lighting_issue;
            std::vector<UnresolvedPlacement> unavailable_causes;
            // 只统计本次实际读取中不同的网格及外观区段，实例复用不会增加候选数量。
            std::map<std::string, UnresolvedPlacement> unresolved_depth_sections;
            std::vector<std::pair<std::string, std::size_t>> ancestry;
            std::vector<DeferredTerrain> deferred_terrain;
            std::vector<TerrainDecalPlacement> terrain_decal_placements;
            const Document *world_document = nullptr;
            std::optional<float> sky_fade_transmission;
            std::optional<std::uint32_t> mode_ordinal;
            std::optional<std::string> selected_mode;
            bool prefab_reference_geometry = false;
            std::uint32_t partition = 0;
            std::size_t reported_placements = 0;
            std::size_t unhandled = 0, unavailable = 0, filtered_layers = 0, source_space_placements = 0,
                        reference_part_placements = 0, character_bind_placements = 0, vehicle_bind_placements = 0,
                        character_bind_override_parts = 0, disabled_reference_defaults = 0,
                        empty_reference_factories = 0, deferred_reference_factories = 0,
                        unresolved_decal_placements = 0;
        };
    }

    bool read_scene(ContentRead &read,
        const asset::AssetRef &ref,
        const asset::SceneReadOptions &options,
        asset::SourceScene &output,
        diagnostics::Failure &failure) {
        asset::SourceScene result;
        result.asset = ref;
        result.map_scene = ref.type_id == world_type || ref.type_id == layer_type || ref.type_id == level_layer_type ||
            ref.type_id == terrain_data_type;
        auto *appearance = options.images ? &result.appearance.emplace() : nullptr;
        if (!SceneRead(read, options, ref, result.scene, appearance).root(failure) ||
            !read.seal(ref, result, failure)) {
            return false;
        }
        if (appearance && appearance->materials.empty()) {
            result.appearance.reset();
        }
        output = std::move(result);
        return true;
    }
}
