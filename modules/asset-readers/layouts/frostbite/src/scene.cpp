#include "ebx.hpp"
#include "cloth.hpp"
#include "depot.hpp"
#include "local_lighting.hpp"
#include "enlighten.hpp"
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
        /// @brief 这些独立组装件可由调用方明确指定环境，地图仍从选定的天空预设读取。
        bool reference_assembly(const asset::AssetRef &ref) {
            return ref.type_id == prefab_type || ref.type_id == object_blueprint_type ||
                ref.type_id == character_asset_type || ref.type_id == equipment_asset_type ||
                ref.type_id == vehicle_blueprint_type;
        }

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

        /// @brief 同一预深度问题按实际选中的表面算法与输入诊断分组，避免首个样本掩盖其他程序。
        struct DepthIssue {
            std::string code;
            std::string algorithm;
            std::string binding_issue;
            auto operator<=>(const DepthIssue &) const = default;
        };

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
            std::optional<FixtureEmission> emission;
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
            std::optional<FixtureEmission> emission;
            std::shared_ptr<const DisplayConnection> display_connection;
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
                  bundle_materials(content, options.image_options, root_asset, root_asset.type_id == world_type) {}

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
                prefab_reference_geometry = reference_assembly(ref);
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
                if (options.shadow_sampling && (!world_document || !appearance || !options.images)) {
                    return unavailable_content(failure, "Explicit PCSS requires a BF world with shaded surfaces");
                }
                if (options.visual_environment && options.visual_environment->type_id == world_type) {
                    // 仅借用原世界的环境成员。角色仍由自身蓝图装配，不遍历世界几何或接入地图分区。
                    Document lighting_world;
                    if (!content.root(*options.visual_environment, lighting_world.body, failure) ||
                        !parse(lighting_world, failure) || !world_sky(lighting_world, failure)) {
                        return false;
                    }
                    scene.diagnostics.push_back({"bf_world_environment",
                        std::format("Standalone assembly uses the authored environment of world {} without placements.",
                            hex_bytes(lighting_world.ebx.file_guid))});
                } else if (options.environment_member) {
                    if (!world_document || !options.images) {
                        failure = {"scene_environment_unavailable",
                            "An explicit Frostbite environment requires a world with image preparation enabled"};
                        return false;
                    }
                    if (!world_sky(document, failure)) {
                        return false;
                    }
                }
                if (options.character_eye_channels && options.character_eye_target) {
                    return unavailable_content(failure, "Conflicting Frostbite eye inputs");
                }
                if ((options.character_eye_channels || options.character_eye_target) &&
                    ref.type_id != character_asset_type) {
                    return unavailable_content(failure, "Eye channels require a Frostbite character scene");
                }
                if (!options.character_surface_scalars.empty()) {
                    if (ref.type_id != character_asset_type || !appearance || !options.images) {
                        return unavailable_content(
                            failure, "BF surface scalar input requires a character scene with material images");
                    }
                    for (const auto &[field_identity, value] : options.character_surface_scalars) {
                        if (!bundle_materials.add_character_scalar(field_identity, value, failure)) {
                            return false;
                        }
                    }
                }
                if (!options.character_patch_bundles.empty()) {
                    if (ref.type_id != character_asset_type || !appearance || !options.images) {
                        failure = {"scene_variant_unavailable",
                            "Frostbite patch bundles require a character scene with image preparation enabled"};
                        return false;
                    }
                    for (const auto &uri : options.character_patch_bundles) {
                        Body patch;
                        if (!content.named_body(root_asset, {model_bundle_type}, uri, patch, failure) ||
                            !bundle_materials.add_character_patch(std::move(patch), failure)) {
                            return false;
                        }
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
                if (!bundle_materials.validate_character_scalars(failure)) {
                    return false;
                }
                for (const auto &[field_identity, value] : options.character_surface_scalars) {
                    scene.diagnostics.push_back({"bf_character_surface_scalars",
                        std::format(
                            "Character surface scalar set2 field {} uses preview value {}.", field_identity, value)});
                }
                if ((options.character_eye_channels || options.character_eye_target) && !eye_motion_applied) {
                    return unavailable_content(failure, "The selected character has no bound eye controller");
                }
                if (!ocean_colour) {
                    std::erase_if(scene.effect_sources, [](const auto &source) {
                        return source.format == "bf.ocean_colour";
                    });
                }
                if (std::ranges::count_if(scene.effect_sources, [](const auto &source) {
                    return source.format == "bf.ocean_tree";
                }) == 1) {
                    Body streaming;
                    diagnostics::Failure issue;
                    const auto report_missing = [&](bool coarse) {
                        if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                            issue.code != "ambiguous_dependency") {
                            failure = std::move(issue);
                            return false;
                        }
                        scene.diagnostics.push_back(
                            {coarse ? "bf_ocean_wave_mask_unavailable" : "bf_ocean_height_unavailable",
                                std::move(issue.message)});
                        issue = {};
                        return true;
                    };
                    if (ocean_terrain(document, streaming, issue)) {
                        // 1a4e653f 分别采样粗遮罩和地形高度，水深不能从遮罩反推。
                        const auto append = [&](bool coarse) {
                            asset::ProviderPayload source;
                            if (!ocean_shore_source(content, streaming, coarse, source, issue)) {
                                return report_missing(coarse);
                            }
                            scene.effect_sources.push_back(std::move(source));
                            return true;
                        };
                        if ((coarse_wave_mask && !append(true)) || (ocean_height && !append(false))) {
                            return false;
                        }
                    } else if (!report_missing(coarse_wave_mask)) {
                        return false;
                    }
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
                        if (options.shadow_sampling || shadow_sampling_required) {
                            failure = std::move(environment_failure);
                            return false;
                        }
                        scene.sky_issue = asset::DataDiagnostic{environment_failure.code, environment_failure.message};
                    }
                }
                if (scene_exposure && scene.local_lighting) {
                    auto &local = *scene.local_lighting;
                    for (auto &light : local.point_lights) {
                        light.preview_radiance_scale = *scene_exposure;
                    }
                    if (local.area) {
                        for (auto &light : local.area->spot_lights) {
                            light.preview_radiance_scale = *scene_exposure;
                        }
                        for (auto &light : local.area->rectangular_lights) {
                            light.preview_radiance_scale = *scene_exposure;
                        }
                    }
                }
                if (!report_enlighten(failure)) {
                    return false;
                }
                if (!aftermath_counts.empty()) {
                    bind_aftermath_parts();
                }
                std::size_t prepared_terrain = 0;
                if (options.terrain_focus_xz &&
                    (!world_document || !appearance || !options.images || deferred_terrain.size() != 1)) {
                    return unavailable_content(
                        failure, "Terrain focus requires one world terrain with material images");
                }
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
                if (world_document && appearance) {
                    for (auto &data : appearance->materials) {
                        if (!data.adaptation) {
                            continue;
                        }
                        for (auto &resolution : data.adaptation->candidates) {
                            if (!resolution.instance) {
                                continue;
                            }
                            const auto &instance = *resolution.instance;
                            const bool missing_height = requires_ground_height_only(instance.algorithm) &&
                                (!instance.textures.contains("height_indirection") ||
                                    !instance.textures.contains("height_atlas"));
                            const bool missing_surface =
                                requires_ground_surface(instance.algorithm) && !instance.textures.contains("t81");
                            const bool missing_colour =
                                requires_terrain_colour(instance.algorithm) && !instance.textures.contains("t70");
                            if (missing_height || missing_surface || missing_colour) {
                                const auto missing = missing_height ? "primary terrain height (t89,t90)"
                                    : missing_surface ? (missing_colour ? "composed surface (t81) and ColorMap (t70)"
                                                                        : "composed surface (t81)")
                                                      : "ColorMap (t70)";
                                resolution.diagnostic =
                                    asset::DataDiagnostic{missing_height ? "bf_ground_height_required"
                                            : missing_surface            ? "bf_ground_required"
                                                                         : "bf_terrain_colour_required",
                                        std::format("BF material {} for key {} is missing world {}",
                                            instance.algorithm,
                                            instance.label,
                                            missing)};
                                resolution.instance.reset();
                                resolution.source_preparation = asset::MaterialSourcePreparation::unavailable;
                                resolution.support = {true, material::SupportLevel::partial_blocked, {}};
                            }
                        }
                    }
                }
                if (scene.meshes.empty()) {
                    if (ocean_issue && !unavailable) {
                        failure = std::move(*ocean_issue);
                        return false;
                    }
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
                if (!reflection_boxes.empty()) {
                    scene.illumination_fields.push_back({"native", "bf.iblbox", 6, std::move(reflection_boxes)});
                }
                for (const auto &[key, result] : reflection_sources) {
                    const auto [kind, mode] = key;
                    const auto scope = kind == ReflectionVolumeKind::distant ? "distant"
                        : kind == ReflectionVolumeKind::sphere               ? "local sphere"
                                                                             : "local box";
                    scene.diagnostics.push_back({"frostbite_reflection_volume_sources",
                        std::format(
                            "Original {} reflection mode {} ({}): {} placed components; {} of {} cubemap inputs and {} of {} rveg inputs resolved. "
                            "Local probe selection, filtering and lighting remain unresolved.",
                            scope,
                            mode,
                            reflection_mode_name(mode),
                            result.placements,
                            result.cubes_resolved,
                            result.cubes_declared,
                            result.data_resolved,
                            result.data_declared)});
                }
                if (effect_sources.placements) {
                    if (!effect_sources.clocks.empty()) {
                        const auto *wind = reinterpret_cast<const std::uint8_t *>(effect_sources.wind.data());
                        effect_sources.clocks.insert(
                            effect_sources.clocks.end(), wind, wind + sizeof(effect_sources.wind));
                        scene.diagnostics.push_back({"bf_world_static_wind",
                            std::format(
                                "Static global wind placements {}, active mask {}. Dynamic fields and exclusion volumes are unresolved.",
                                effect_sources.wind_count,
                                std::bit_cast<std::uint32_t>(effect_sources.wind[0]))});
                        scene.effect_sources.push_back(
                            {"native", "bf.world_emitter_clock", 2, std::move(effect_sources.clocks)});
                    }
                    asset::ProviderPayload volumes{"native", "bf.world_volume", 2, {}};
                    const auto append = [&](const auto &values) {
                        const auto bytes = std::as_bytes(std::span(values));
                        const auto at = volumes.bytes.size();
                        volumes.bytes.resize(at + bytes.size());
                        std::memcpy(volumes.bytes.data() + at, bytes.data(), bytes.size());
                    };
                    std::size_t groups = 0, placements = 0;
                    for (const auto &[member, materials] : effect_sources.volumes) {
                        for (const auto &volume : materials) {
                            if (volume.rows.empty()) {
                                continue;
                            }
                            append(std::array{volume.key});
                            append(std::array{static_cast<std::uint32_t>(volume.positions.size()),
                                static_cast<std::uint32_t>(volume.triangles.size()),
                                static_cast<std::uint32_t>(volume.rows.size())});
                            append(volume.images);
                            for (const auto index : volume.images) {
                                if (!std::ranges::contains(scene.effect_images, index)) {
                                    scene.effect_images.push_back(index);
                                }
                            }
                            auto constants = volume.constants;
                            if (effects_tint) {
                                // cb1 共两组，每组 64 字节。集合第三项位于 cb2[1].xyz，w 仍由独立标量提供。
                                std::memcpy(constants.data() + 144, effects_tint->data(), 12);
                            }
                            append(constants);
                            append(volume.positions);
                            append(volume.triangles);
                            append(volume.rows);
                            ++groups;
                            placements += volume.rows.size();
                        }
                    }
                    if (!volumes.bytes.empty()) {
                        scene.effect_sources.push_back(std::move(volumes));
                        scene.diagnostics.push_back({"bf_scene_volume_sources",
                            std::format(
                                "{} volume decal sections with paired cb1, geometry and textures reference {} world clock rows.",
                                groups,
                                placements)});
                    }
                    scene.diagnostics.push_back({"bf_scene_emitter_mesh_sources",
                        std::format(
                            "{} mesh exports selected by {} entity and {} graph references. {} entity and {} graph parameter tables. {} of {} sections resolved to {} depot fields ({} distinct mesh and parameter key pairs, {} empty keys).",
                            effect_sources.section_tables.size(),
                            effect_sources.selected_entity,
                            effect_sources.selected_graph,
                            effect_sources.entity_tables,
                            effect_sources.graph_tables,
                            effect_sources.resolved_groups,
                            effect_sources.sections,
                            effect_sources.fields,
                            effect_sources.binding_pairs.size(),
                            effect_sources.empty_keys)});
                    scene.diagnostics.push_back({"bf_scene_emitter_programs",
                        std::format(
                            "{} sections without a depot group have verified empty set0. {} of {} techniques selected a leaf. {} of {} declared material arguments have source values. {} non-surface depth sections have no ShaderState entry, including {} shared with shadows.",
                            effect_sources.without_group,
                            effect_sources.leaves,
                            effect_sources.techniques,
                            effect_sources.bound,
                            effect_sources.arguments,
                            effect_sources.absent_depth,
                            effect_sources.absent_shadow)});
                    scene.diagnostics.push_back({"bf_scene_world_clocks",
                        std::format(
                            "{} of {} default-start emitter instances have CPU clock sources. Event edges are not replayed.",
                            effect_sources.started,
                            effect_sources.eligible)});
                    scene.diagnostics.push_back({"bf_scene_effect_sources",
                        std::format(
                            "{} of {} FX placements resolved to {} EffectBase exports. {} emitter members, {} with mesh references. "
                            "{} of {} graph exports have verified simulation and spawn programs ({} distinct shader pairs). "
                            "{} members packed {} t4 parameters ({} normalized vectors), {} matched ({} cross-type) and {} unmatched overrides. "
                            "{} members have four timing profiles ({} with negative duration). "
                            "{} emitter instances, {} distinct default world transforms, {} FX placements with additional inputs. "
                            "AutoStart defaults on/off {}/{}, linked {}, unknown root {}. Transform-linked placements {}. "
                            "Local Start/Stop/Reset edges {}/{}/{}. Runtime activation, particle state and draws remain unverified.",
                            effect_sources.resolved,
                            effect_sources.placements,
                            effect_sources.effects.size(),
                            effect_sources.emitters,
                            effect_sources.mesh_emitters,
                            effect_sources.verified,
                            effect_sources.graphs.size(),
                            effect_sources.programs.size(),
                            effect_sources.prepared,
                            effect_sources.parameters,
                            effect_sources.normalized,
                            effect_sources.matched,
                            effect_sources.cross_type,
                            effect_sources.unmatched,
                            effect_sources.timed,
                            effect_sources.negative_duration,
                            effect_sources.instances,
                            effect_sources.transforms.size(),
                            effect_sources.input_placements,
                            effect_sources.default_start,
                            effect_sources.default_off,
                            effect_sources.linked_start,
                            effect_sources.unknown_activation,
                            effect_sources.linked_transform,
                            effect_sources.start_edges,
                            effect_sources.stop_edges,
                            effect_sources.reset_edges)});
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
                for (const auto &[group, unresolved] : unresolved_depth_sections) {
                    scene.diagnostics.push_back({"frostbite_camera_depth_unresolved",
                        localization::Text(
                            std::format("{} candidate depth sections remain unverified ({}). Source asset {}. ",
                                unresolved.count,
                                group.code,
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

            /// @brief 038B96FB..038B97A3 先将父平移加到 x 项，再累计 y、z，保留指令的舍入顺序。
            static bool effect_transform(const asset::SceneTransform &parent,
                const Ebx &source,
                std::size_t object,
                asset::SceneTransform &world,
                diagnostics::Failure &failure) {
                asset::SceneTransform local;
                if (!transform(source.bytes.first(source.data_end), object + 32, local, failure)) {
                    return false;
                }
                world = identity;
                for (std::size_t col = 0; col < 4; ++col) {
                    for (std::size_t row = 0; row < 3; ++row) {
                        float v = parent[row] * local[4 * col];
                        if (col == 3) {
                            v += parent[12 + row];
                        }
                        v += parent[4 + row] * local[4 * col + 1];
                        v += parent[8 + row] * local[4 * col + 2];
                        if (!std::isfinite(v)) {
                            return invalid_content(failure, "Non-finite BF emitter world transform");
                        }
                        world[4 * col + row] = v;
                    }
                }
                return true;
            }

            /** @brief 只沿本文件蓝图内指向该对象的入边核对初始属性与事件，事件接线不代表已经触发。
             * @note 03C72738..03C727D2 使用 +217 作为 AutoStart 的回退值。
             * 038B8250..038B82EC 分派 Start、Stop、Reset，Start 与自动启动共用 038B7A20。
             */
            bool effect_activation(
                const Ebx &ebx, std::size_t object, bool &auto_start, diagnostics::Failure &failure) {
                auto_start = false;
                if (!contains(ebx.bytes.first(ebx.data_end), object, 218)) {
                    return invalid_content(failure, "Truncated BF effect activation fields");
                }
                const auto root = ebx.object(0);
                const auto type = ebx.type(root);
                const auto signature = ebx.signature(root);
                if (!((type == "134919fc829d1166507c3345a01b1a05" && signature == "7d804702") ||
                        (type == "a10ebe0fa1e907ab9b8084e6e894a792" && signature == "3c6cd1d3"))) {
                    ++effect_sources.unknown_activation;
                    return true;
                }
                bool linked = false, transform_linked = false;
                for (const auto offset : {48u, 64u}) {
                    View edges;
                    if (!ebx.array(root + offset, 32, edges, failure)) {
                        return false;
                    }
                    for (std::size_t i = 0; i < edges.size(); i += 32) {
                        const auto key = little<std::uint32_t>(edges, i + 16);
                        const bool property = offset == 48;
                        if (property ? (key != 0x2f3e5bca && key != 0x87525469 && key != 0xe790f446)
                                     : (key != 0x0dc0efa5 && key != 0x7c89bb7d && key != 0x0db4b330)) {
                            continue;
                        }
                        const auto field = static_cast<std::size_t>(edges.data() - ebx.bytes.data()) + i + 8;
                        if (!little<std::uint64_t>(edges, i + 8) || ebx.registered(ebx.import_offsets, field)) {
                            continue;
                        }
                        std::size_t target = 0;
                        if (!ebx.internal(field, target, failure)) {
                            return false;
                        }
                        if (target != object) {
                            continue;
                        }
                        if (property) {
                            linked |= key == 0x2f3e5bca;
                            transform_linked |= key != 0x2f3e5bca;
                        } else if (key == 0x0dc0efa5) {
                            ++effect_sources.start_edges;
                        } else if (key == 0x7c89bb7d) {
                            ++effect_sources.stop_edges;
                        } else {
                            ++effect_sources.reset_edges;
                        }
                    }
                }
                if (transform_linked) {
                    ++effect_sources.linked_transform;
                }
                if (linked) {
                    ++effect_sources.linked_start;
                } else if (ebx.bytes[object + 217]) {
                    ++effect_sources.default_start;
                    auto_start = !transform_linked;
                } else {
                    ++effect_sources.default_off;
                }
                return true;
            }

            /// @brief 两条贴花技术共享位置流和一张纹理，保留独立的 cb1 和原始贴图顺序。
            bool volume_material(const Document &effect,
                std::size_t entity,
                const Document &mesh_asset,
                const asset::AssetRef &scope,
                std::uint64_t key,
                std::size_t section,
                const std::vector<ShaderSelection> &programs,
                diagnostics::Failure &failure) {
                if (!appearance || programs.size() != 2) {
                    return true;
                }
                const auto stage =
                    [&](std::uint64_t technique, std::string_view vs, std::string_view ps) -> const ShaderSelection * {
                    for (const auto &p : programs) {
                        if (p.technique == technique && p.leaf && !p.compute && p.shader.shared.size() >= 48 &&
                            little<std::uint64_t>(p.shader.shared, 32) == 12727719123297204080ull &&
                            !little<std::uint64_t>(p.shader.shared, 40) && p.shader.stage_digests[0] == vs &&
                            p.shader.stage_digests[1] == ps) {
                            return &p;
                        }
                    }
                    return nullptr;
                };
                const auto *surface = stage(0x22e9bcaf4a01760bull,
                    "ee6f1faf1d6ee4938df6136d3b56e23197e638fbe1722832539e63bedabaeed9",
                    "9d235168f0afb5703ae7faf258d577cf71f2647a892b5aa5868443ee0021be2d");
                const auto *additive = stage(0x43afd4c16b9b902dull,
                    "c7bebcd0b1bfd3f48d908a37f7680062c81148f8e7292aea012fabcc331ab805",
                    "768b0a53a87d18e9518a1a1c05c070b72113dea9a08c386fa8413dffe7390451");
                if (!surface || !additive) {
                    return true;
                }
                const auto constants = [](const ShaderSelection &p) -> View {
                    for (const auto &binding : p.material_bindings) {
                        const auto &t = binding.table;
                        if (t.category == 2 && !t.space && t.register_base == 1) {
                            return binding.constants;
                        }
                    }
                    return {};
                };
                if (!surface->shader.raster || !additive->shader.raster ||
                    hex_bytes(surface->shader.raster->samplers) != "c098f041000000001202f04000000000" ||
                    hex_bytes(additive->shader.raster->samplers) !=
                        "c098f04100000000c298f041000000001202f04000000000") {
                    return unavailable_content(failure, "Unverified BF volume decal sampler table");
                }
                // 768b0a53 %184..190 只读 cb2[1].w，保留基础集合，不从截帧复制世界覆盖。
                const auto &collections = additive->shader.collections;
                const auto effects =
                    std::ranges::find(collections, 0xfd81291dc4db2707ull, &ExpressionShader::Collection::key);
                if (effects == collections.end() || effects->table.space || effects->table.register_base != 2 ||
                    effects->table.range || effects->base.size() != 64) {
                    return unavailable_content(failure, "Incomplete BF volume decal cb2 collection");
                }
                const auto first = constants(*surface);
                const auto second = constants(*additive);
                if (first.size() != 64 || second.size() != 64) {
                    return unavailable_content(failure, "Incomplete BF volume decal cb1");
                }
                Body resource;
                asset::ModelGeometry geometry;
                std::vector<MeshSectionSource> sources;
                if (!payload_resource(content, mesh_asset.body, mesh_set_type, resource, failure) ||
                    !mesh_geometry(content,
                        resource,
                        0,
                        geometry,
                        failure,
                        true,
                        nullptr,
                        &sources,
                        true,
                        nullptr,
                        &mesh_asset.body)) {
                    return false;
                }
                const auto mesh = std::ranges::find(geometry.meshes, section, &asset::MeshData::surface_index);
                if (mesh == geometry.meshes.end() || section >= sources.size() ||
                    !sources[section].software_half_position || mesh->positions.empty() || mesh->triangles.empty()) {
                    return unavailable_content(failure, "BF volume decal requires an indexed half position stream");
                }
                std::array<std::uint32_t, 5> images{};
                std::array<std::uint32_t, 1> mask{};
                if (!bundle_materials.map_surface_images(scope, key, *surface, *appearance, mask, failure) ||
                    !bundle_materials.map_surface_images(scope, key, *additive, *appearance, images, failure)) {
                    return false;
                }
                if (mask[0] != images[4]) {
                    return unavailable_content(failure, "BF volume decal t32 and additive t36 differ");
                }
                auto &material = effect_sources.volumes[{effect.body.ref.asset_id, entity}].emplace_back();
                material.key = key;
                material.images = images;
                material.constants.append_range(first);
                material.constants.append_range(second);
                material.constants.append_range(effects->base);
                material.positions = std::move(mesh->positions);
                material.triangles = std::move(mesh->triangles);
                return true;
            }

            /// @brief 按实体和图的选择结果核对网格区段及其同包参数组，不把形体作为静态实例绘制。
            bool effect_mesh(const Document &effect,
                std::size_t entity,
                const Document &graph,
                std::size_t node,
                diagnostics::Failure &failure) {
                EmitterMesh selected;
                if (!emitter_mesh(effect.ebx, entity, graph.ebx, node, selected, failure)) {
                    return false;
                }
                if (selected.target.empty()) {
                    return true;
                }
                const auto &owner = selected.entity_mesh ? effect : graph;
                const Document *asset = nullptr;
                std::size_t object = 0;
                if (!follow(owner, selected.entity_mesh ? entity + 440 : node + 336, asset, object, failure)) {
                    return false;
                }
                if (!asset->ebx.mesh_layout(object) || object != asset->ebx.object(0)) {
                    return unavailable_content(failure, "Unsupported BF emitter mesh export");
                }
                auto &stats = effect_sources;
                auto entry = stats.section_tables.find(asset->body.ref.asset_id);
                if (entry == stats.section_tables.end()) {
                    Body resource;
                    EmitterSections layout;
                    if (!payload_resource(content, asset->body, mesh_set_type, resource, failure) ||
                        !emitter_mesh_sections(resource, layout, failure)) {
                        return false;
                    }
                    entry = stats.section_tables.emplace(asset->body.ref.asset_id, std::move(layout)).first;
                }
                const auto &sections = entry->second.sections;
                if (selected.entity_mesh) {
                    ++stats.selected_entity;
                } else {
                    ++stats.selected_graph;
                }
                if (sections.empty() || selected.keys.size() / 8 != sections.size()) {
                    return unavailable_content(failure,
                        std::format("BF emitter has {} parameter keys for {} mesh sections",
                            selected.keys.size() / 8,
                            sections.size()));
                }
                const auto &scope = selected.entity_keys ? effect.body.ref : graph.body.ref;
                if (selected.entity_keys) {
                    ++stats.entity_tables;
                } else {
                    ++stats.graph_tables;
                }
                for (std::size_t i = 0; i < sections.size(); ++i) {
                    const auto key = little<std::uint64_t>(selected.keys, i * 8);
                    ++stats.sections;
                    if (!key || !sections[i].compiled_key) {
                        ++stats.empty_keys;
                        continue;
                    }
                    std::vector<ShaderSelection> programs;
                    std::optional<std::size_t> fields;
                    diagnostics::Failure issue;
                    bool absent = false;
                    stats.binding_pairs.emplace(sections[i].compiled_key, key);
                    const bool selected_programs = bundle_materials.emitter_programs(
                        scope, key, sections[i].conditions, programs, fields, absent, issue);
                    if (fields) {
                        ++stats.resolved_groups;
                        stats.fields += *fields;
                    }
                    if (!selected_programs) {
                        if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                            issue.code != "ambiguous_dependency") {
                            failure = std::move(issue);
                            return false;
                        }
                        if (absent && !sections[i].surface && sections[i].depth) {
                            ++stats.absent_depth;
                            stats.absent_shadow += sections[i].shadow;
                        }
                        scene.diagnostics.push_back(
                            {absent ? "bf_scene_emitter_state_absent" : "bf_scene_emitter_depot",
                                localization::Text(std::format("Source {} section {} mesh {:016x} emitter {:016x}. ",
                                    scope.asset_id,
                                    i,
                                    sections[i].compiled_key,
                                    key)) +
                                    issue.message});
                        continue;
                    }
                    if (sections[i].surface && sections[i].conditions.lod_index == std::array<std::uint8_t, 4>{} &&
                        !volume_material(effect, entity, *asset, scope, key, i, programs, issue)) {
                        if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                            issue.code != "ambiguous_dependency") {
                            failure = std::move(issue);
                            return false;
                        }
                        scene.diagnostics.push_back({"bf_scene_volume_material",
                            localization::Text(std::format(
                                "Effect {} member {} key {:016x}. ", effect.body.ref.asset_id, entity, key)) +
                                issue.message});
                    }
                    if (!fields) {
                        ++stats.without_group;
                    }
                    for (const auto &program : programs) {
                        ++stats.techniques;
                        if (!program.leaf) {
                            continue;
                        }
                        ++stats.leaves;
                        for (const auto &table : program.material_bindings) {
                            for (const auto &input : table.arguments) {
                                ++stats.arguments;
                                if (input.present) {
                                    ++stats.bound;
                                }
                            }
                        }
                    }
                }
                return true;
            }

            /// @brief 27309814 的 0B5236E0 继承 0B510DE0，字段表 0B87F4E0 的 +112 引用效果导出对象。
            bool effect_source(const Document &document,
                std::size_t object,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure) {
                ++effect_sources.placements;
                bool auto_start = false;
                if (!effect_activation(document.ebx, object, auto_start, failure)) {
                    return false;
                }
                const Document *effect = nullptr;
                std::size_t root = 0;
                View members;
                if (!follow(document, object + 112, effect, root, failure) ||
                    !effect_members(effect->ebx, root, members, failure)) {
                    return false;
                }
                ++effect_sources.resolved;
                asset::SceneTransform world;
                View inputs;
                if (!effect_transform(placement, document.ebx, object, world, failure) ||
                    !document.ebx.array(object + 208, 8, inputs, failure)) {
                    return false;
                }
                if (!inputs.empty()) {
                    ++effect_sources.input_placements;
                }
                auto [entry, new_effect] =
                    effect_sources.effects.try_emplace(std::pair{effect->body.ref.asset_id, root});
                const bool start = auto_start && inputs.empty();
                const auto &source = effect->ebx;
                for (std::size_t i = 0; i < members.size(); i += 8) {
                    const auto field = static_cast<std::size_t>(members.data() - source.bytes.data()) + i;
                    if (!little<std::uint64_t>(members, i) || source.registered(source.import_offsets, field)) {
                        continue;
                    }
                    std::size_t entity = 0;
                    if (!source.internal(field, entity, failure)) {
                        return false;
                    }
                    if (source.type(entity) != "82f7c36d22ade27592de846a1ebbbf8c" ||
                        source.signature(entity) != "87be4135") {
                        continue;
                    }
                    asset::SceneTransform member_world;
                    if (!effect_transform(world, source, entity, member_world, failure)) {
                        return false;
                    }
                    ++effect_sources.instances;
                    effect_sources.transforms.insert(member_world);
                    if (start) {
                        ++effect_sources.eligible;
                    }
                    const auto append_clock = [&](const Bytes &record) {
                        auto &clocks = effect_sources.clocks;
                        const auto at = clocks.size();
                        clocks.insert(clocks.end(), record.begin(), record.end());
                        for (std::size_t row = 0; row < 3; ++row) {
                            for (std::size_t col = 0; col < 4; ++col) {
                                std::memcpy(clocks.data() + at + 4 * (4 * row + col), &member_world[4 * col + row], 4);
                            }
                        }
                        const auto found = effect_sources.volumes.find({effect->body.ref.asset_id, entity});
                        if (found != effect_sources.volumes.end()) {
                            for (auto &volume : found->second) {
                                volume.rows.push_back(static_cast<std::uint32_t>(effect_sources.started));
                            }
                        }
                        ++effect_sources.started;
                    };
                    if (!new_effect) {
                        if (start) {
                            const auto it = entry->second.find(i);
                            if (it != entry->second.end()) {
                                append_clock(it->second);
                            }
                        }
                        continue;
                    }
                    ++effect_sources.emitters;
                    if (source.registered(source.import_offsets, entity + 440)) {
                        View mesh;
                        if (!source.external(entity + 440, mesh, failure)) {
                            return false;
                        }
                        ++effect_sources.mesh_emitters;
                    }
                    const Document *graph = nullptr;
                    std::size_t node = 0;
                    diagnostics::Failure issue;
                    if (!follow(*effect, entity + 456, graph, node, issue)) {
                        if (issue.code != "missing_dependency" && issue.code != "ambiguous_dependency" &&
                            issue.code != "unsupported_content") {
                            failure = std::move(issue);
                            return false;
                        }
                        scene.diagnostics.push_back({issue.code, issue.message});
                        continue;
                    }
                    auto [program, new_graph] =
                        effect_sources.graphs.try_emplace(std::pair{graph->body.ref.asset_id, node});
                    const auto &ebx = graph->ebx;
                    if (ebx.type(node) != "47c78066adeb0361611e394758591325" || ebx.signature(node) != "8fa1ee27") {
                        if (new_graph) {
                            scene.diagnostics.push_back(
                                {"bf_scene_effect_graph", "Unsupported BF effect graph layout"});
                        }
                        continue;
                    }
                    if (!effect_mesh(*effect, entity, *graph, node, issue)) {
                        if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                            issue.code != "ambiguous_dependency") {
                            failure = std::move(issue);
                            return false;
                        }
                        scene.diagnostics.push_back({"bf_scene_emitter_mesh",
                            localization::Text(
                                std::format("Effect {} member {}. ", effect->body.ref.asset_id, entity)) +
                                issue.message});
                        issue = {};
                    }
                    // 同图不同成员的 +512 覆盖可以不同，不能按图跳过参数准备。
                    EmitterTiming timing;
                    const bool timed = emitter_timing(ebx, node, source, entity, timing, issue);
                    if (timed) {
                        ++effect_sources.timed;
                        if (std::ranges::any_of(timing.duration, [](float seconds) {
                            return seconds < 0;
                        })) {
                            ++effect_sources.negative_duration;
                        }
                    } else if (issue.code == "unsupported_content") {
                        scene.diagnostics.push_back({"bf_scene_emitter_timing",
                            localization::Text(
                                std::format("Effect {} member {}. ", effect->body.ref.asset_id, entity)) +
                                issue.message});
                        issue = {};
                    } else {
                        failure = std::move(issue);
                        return false;
                    }
                    EmitterParameters params;
                    const bool prepared = emitter_parameters(source, entity, ebx, node, params, issue);
                    if (prepared) {
                        ++effect_sources.prepared;
                        effect_sources.parameters += params.count;
                        effect_sources.normalized += params.normalized;
                        effect_sources.matched += params.matched;
                        effect_sources.cross_type += params.cross_type;
                        effect_sources.unmatched += params.unmatched;
                    } else if (issue.code == "unsupported_content") {
                        scene.diagnostics.push_back({"bf_scene_emitter_parameters",
                            localization::Text(
                                std::format("Effect {} member {}. ", effect->body.ref.asset_id, entity)) +
                                issue.message});
                        issue = {};
                    } else {
                        failure = std::move(issue);
                        return false;
                    }
                    if (new_graph) {
                        EmitterProgram simulation, spawn;
                        if (!emitter_stage(content, graph->body.ref, ebx, node, false, simulation, issue) ||
                            !emitter_stage(content, graph->body.ref, ebx, node, true, spawn, issue)) {
                            if (issue.code != "missing_dependency" && issue.code != "ambiguous_dependency" &&
                                issue.code != "unsupported_content") {
                                failure = std::move(issue);
                                return false;
                            }
                            scene.diagnostics.push_back({"bf_scene_emitter_program",
                                localization::Text(std::format("Graph {}. ", graph->body.ref.asset_id)) +
                                    issue.message});
                            continue;
                        }
                        ++effect_sources.verified;
                        program->second = {simulation.stage_sha256, spawn.stage_sha256};
                        effect_sources.programs.insert(program->second);
                    }
                    if (!timed || !prepared || program->second.first.empty()) {
                        continue;
                    }
                    Bytes record;
                    if (!world_emitter_clock(ebx,
                            node,
                            source,
                            entity,
                            static_cast<std::uint32_t>(i / 8),
                            params,
                            program->second,
                            record,
                            issue)) {
                        if (issue.code != "unsupported_content") {
                            failure = std::move(issue);
                            return false;
                        }
                        scene.diagnostics.push_back({"bf_scene_emitter_clock",
                            localization::Text(
                                std::format("Effect {} member {}. ", effect->body.ref.asset_id, entity)) +
                                issue.message});
                        continue;
                    }
                    if (start) {
                        append_clock(record);
                    }
                    entry->second.emplace(i, std::move(record));
                }
                return true;
            }

            /** @brief 核验本次场景放置的两处原始反射引用。 */
            bool reflection_volume_sources(const Document &document,
                std::size_t object,
                const ReflectionVolumeLayout &layout,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure) {
                const auto bytes = document.ebx.bytes.first(document.ebx.data_end);
                if (!contains(bytes, object, layout.mode_offset + 4)) {
                    unhandled_object(document, object);
                    return true;
                }
                auto &row =
                    reflection_sources[{layout.kind, little<std::uint32_t>(bytes, object + layout.mode_offset)}];
                ++row.placements;
                if (layout.kind == ReflectionVolumeKind::box) {
                    if (!contains(bytes, object, 0xe2)) {
                        return invalid_content(failure, "Truncated BF box reflection controls");
                    }
                    asset::SceneTransform world;
                    if (!creation_transform(bytes, object + 32, placement, world, failure)) {
                        return false;
                    }
                    // 84f5510、84f5526 → 5f6bc8e、5f7efff。保留原始外扩和渐变距离，由 BF 准备着色输入。
                    const auto scalar = [&](std::size_t at) {
                        return std::bit_cast<float>(little<std::uint32_t>(bytes, object + at));
                    };
                    world[3] = scalar(0xa0);
                    world[7] = scalar(0xcc);
                    const auto mode = little<std::uint32_t>(bytes, object + layout.mode_offset);
                    // 5f7f1ac..1d4。只对明确空引用采用静态模式，解析失败不等价于空引用。
                    const bool missing_cube = !little<std::uint32_t>(bytes, object + layout.texture_offset);
                    world[11] = static_cast<float>(mode == 2 && missing_cube ? 0 : mode);
                    world[15] = scalar(0xc8);
                    // 84f5496、84f54b8、84f54c8 和 5f6bc49..b2。保留局部眼点、两组三轴距离和独立控制位。
                    const std::array<float, 20> capture{scalar(0x70),
                        scalar(0x74),
                        scalar(0x78),
                        scalar(0xa4),
                        scalar(0x80),
                        scalar(0x84),
                        scalar(0x88),
                        scalar(0xc4),
                        scalar(0x60),
                        scalar(0x64),
                        scalar(0x68),
                        // 84f559b → 5f7efdb → 60d466b、60d48d4。原始 +df 决定盒面相交和视差修正。
                        static_cast<float>((bytes[object + 0xd6] != 0 ? 1 : 0) | (bytes[object + 0xdf] != 0 ? 2 : 0) |
                            (bytes[object + 0xe1] != 0 ? 4 : 0) | (bytes[object + 0xd7] != 0 ? 8 : 0) |
                            (bytes[object + 0xdb] != 0 ? 16 : 0) | (mode == 0 && bytes[object + 0xd8] != 0 ? 32 : 0)),
                        // 84f57ce..5ac3，屏幕覆盖和距离渐变的原始属性。
                        scalar(0xac),
                        scalar(0xbc),
                        scalar(0xb8),
                        scalar(0xa8),
                        // 84f5575..5598、84f55d4、84f571c..57c1。按原始属性分别保留天空、覆盖、视图位和强度。
                        bytes[object + 0xd9] ? 1.f : 0.f,
                        bytes[object + 0xd4] ? 1.f : 0.f,
                        bytes[object + 0xd5] ? 1.f : 0.f,
                        scalar(0xc0)};
                    const auto start = reflection_boxes.size();
                    // 84f5563 → 5f7f039 → 60d0c81。着色顺序独立于捕获偏置。
                    const auto priority = little<std::uint32_t>(bytes, object + layout.field_159eebcb);
                    reflection_boxes.resize(start + sizeof(world) + sizeof(capture) + sizeof(priority));
                    std::memcpy(
                        reflection_boxes.data() + start + sizeof(world) + sizeof(capture), &priority, sizeof(priority));
                    std::memcpy(reflection_boxes.data() + start, world.data(), sizeof(world));
                    std::memcpy(reflection_boxes.data() + start + sizeof(world), capture.data(), sizeof(capture));
                }
                for (const auto &[offset, expected, declared, resolved] :
                    {std::tuple{layout.texture_offset,
                         reflection_volume_texture_asset_type,
                         &ReflectionVolumeSources::cubes_declared,
                         &ReflectionVolumeSources::cubes_resolved},
                        std::tuple{layout.data_offset,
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
                const bool container = object == document.ebx.object(0);
                if (container) {
                    containers.push_back(&document);
                }
                const auto ok = node(document, object, placement, failure, material);
                if (container) {
                    containers.pop_back();
                }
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
                if (level.ebx.objects.empty() ||
                    level.ebx.type(level.ebx.object(0)) != "f41c06cbfa33d81c914158775a0185ef" ||
                    level.ebx.signature(level.ebx.object(0)) != "0d03ab37") {
                    return unavailable_content(failure, "BF lighting world layout is unverified");
                }
                View members;
                if (!level.ebx.array(level.ebx.object(0) + 80, 8, members, failure)) {
                    return false;
                }
                std::vector<std::pair<const Document *, std::size_t>> sky_components;
                std::vector<std::pair<const Document *, std::size_t>> light_components;
                std::vector<std::pair<const Document *, std::size_t>> gi_components, exposure_components,
                    grading_components;
                std::vector<std::size_t> candidate_members;
                VisualEnvironmentInputs environment_inputs;
                VisualEnvironmentInputs sky_inputs;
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
                    VisualEnvironmentInputs member_inputs;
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
                        environment_inputs.collect(profile->ebx, component, n / 8);
                        member_inputs.collect(profile->ebx, component, n / 8);
                        const auto type = profile->ebx.type(component);
                        const auto signature = profile->ebx.signature(component);
                        if (type == "f82fb55f7e6ad3013bce84056a2882a8" && signature == "a7b12ab1") {
                            sky_components.emplace_back(profile, component);
                            candidate_members.push_back(n / 8);
                        } else if (type == "1af6b3f8ef7364f2482b6552a2b0d81f" && signature == "a1a0085a") {
                            light_components.emplace_back(profile, component);
                        } else if (type == "ae62eac474e7f2dca3b671cf789d5b89" && signature == "418ff92d") {
                            gi_components.emplace_back(profile, component);
                        } else if (type == "ccbc6b5b01971900f89c993d5959dd50" && signature == "ee41b2cc") {
                            exposure_components.emplace_back(profile, component);
                        } else if (type == "57ec4eef8a3b94bd8af18f24922f5fe3" && signature == "04f0ee0f") {
                            grading_components.emplace_back(profile, component);
                        }
                    }
                    if (!candidate_members.empty() && candidate_members.back() == n / 8) {
                        sky_inputs = member_inputs;
                    }
                }
                if (appearance && sky_components.size() == 1) {
                    // 着色参数集合只取当前天空所在预设，其他成员可能属于独立的夜视或局部环境。
                    environment_inputs.character = sky_inputs.character;
                    environment_inputs.global_color = sky_inputs.global_color;
                    environment_inputs.effects = sky_inputs.effects;
                    diagnostics::Failure transmission_issue;
                    asset::ProviderPayload profiles;
                    if (environment_inputs.prepare(profiles, transmission_issue)) {
                        if (little<std::uint32_t>(profiles.bytes, 155 * 4) == 7) {
                            auto &tint = effects_tint.emplace();
                            std::memcpy(tint.data(), profiles.bytes.data() + 152 * 4, 12);
                            scene.diagnostics.push_back({"bf_effects_collection_rgb",
                                std::format("World member {} supplies cb2[1].rgb ({}, {}, {}).",
                                    sky_inputs.effects.member,
                                    tint[0],
                                    tint[1],
                                    tint[2])});
                        }
                        appearance->shading_environment = std::move(profiles);
                        const auto report_member = [&](const VisualEnvironmentInputs::Component &input,
                                                       const char *kind) {
                            if (input.ebx) {
                                scene.diagnostics.push_back({"bf_environment_component",
                                    std::format("World member {} supplies {} at EBX offset {} in {}.",
                                        input.member,
                                        kind,
                                        input.offset,
                                        hex_bytes(input.ebx->file_guid))});
                            }
                        };
                        report_member(environment_inputs.scattering, "scattering");
                        report_member(environment_inputs.wind, "wind");
                        report_member(environment_inputs.character, "character collection");
                        report_member(environment_inputs.global_color, "global color collection");
                        report_member(environment_inputs.effects, "effects collection");
                    } else if (transmission_issue.code == "unsupported_content") {
                        scene.diagnostics.push_back(
                            {"bf_scattering_unavailable", std::move(transmission_issue.message)});
                    } else {
                        failure = std::move(transmission_issue);
                        return false;
                    }
                }
                diagnostics::Failure light_failure;
                std::optional<std::size_t> outdoor;
                if (!sky_components.empty() && !world_sun(sky_components, light_components, outdoor, light_failure)) {
                    scene.diagnostics.push_back({light_failure.code, light_failure.message});
                }
                if (outdoor && scene.directional_light) {
                    const auto *profile = sky_components.front().first;
                    const auto matching = [&](const auto &item) {
                        return item.first == profile;
                    };
                    const auto gi = std::ranges::find_if(gi_components, matching);
                    // 603f74d..603f77c 的大气模式 2 改走 5e21620，不能用普通日光的静态公式。
                    const auto sky = sky_components.front().second;
                    const auto profile_bytes = profile->ebx.bytes.first(profile->ebx.data_end);
                    if (contains(profile_bytes, sky, 0x2e0) &&
                        (!profile_bytes[sky + 0x2cf] || little<std::uint32_t>(profile_bytes, sky + 0x24c) != 2) &&
                        gi != gi_components.end() &&
                        std::ranges::find_if(std::next(gi), gi_components.end(), matching) == gi_components.end()) {
                        EnlightenEnvironment settings;
                        if (gi->second > profile_bytes.size()) {
                            return invalid_content(failure, "Frostbite Gi component exceeds its source");
                        }
                        if (!enlighten_environment(profile_bytes.subspan(*outdoor),
                                profile_bytes.subspan(gi->second),
                                profile_bytes.subspan(sky),
                                *scene.directional_light,
                                settings,
                                failure)) {
                            return false;
                        }
                        gi_environment = settings;
                    }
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
                if (!outdoor || !scene.directional_light) {
                    return unavailable_content(
                        failure, "The sky scattering inputs require a unique authored OutdoorLight.");
                }
                const auto same_profile = [profile](const auto &item) {
                    return item.first == profile;
                };
                const auto exposure = std::ranges::find_if(exposure_components, same_profile);
                if (exposure != exposure_components.end() &&
                    std::ranges::find_if(std::next(exposure), exposure_components.end(), same_profile) ==
                        exposure_components.end()) {
                    if (!initial_exposure(*profile, exposure->second, failure)) {
                        return false;
                    }
                }
                if (!scene_exposure) {
                    scene.diagnostics.push_back({"bf_exposure_unresolved",
                        "No unique verified static exposure. The reference light scale is retained and surface lightmaps are unavailable."});
                }
                const auto grading = std::ranges::find_if(grading_components, same_profile);
                if (scene_exposure && grading != grading_components.end()) {
                    if (std::ranges::find_if(std::next(grading), grading_components.end(), same_profile) !=
                        grading_components.end()) {
                        scene.diagnostics.push_back({"bf_grade_unsupported",
                            "Multiple color correction components in one profile require runtime blending."});
                    } else {
                        diagnostics::Failure grade_issue;
                        if (!color_correction(*profile, grading->second, grade_issue)) {
                            if (grade_issue.code != "unsupported_content" && grade_issue.code != "missing_dependency") {
                                failure = std::move(grade_issue);
                                return false;
                            }
                            scene.diagnostics.push_back({grade_issue.code, grade_issue.message});
                        }
                    }
                }
                if (!panorama_sky(*profile, component, *outdoor, failure)) {
                    return false;
                }
                if (world_document && !shadow_sampling(*profile, *outdoor, failure)) {
                    return false;
                }
                scene.diagnostics.push_back({"frostbite_selected_environment_member",
                    std::format(
                        "Original world member {} supplies the panorama reference.", candidate_members.front())});
                return true;
            }

            /** @brief 读取 OutdoorLight 的室外阴影采样参数与全局双通道噪声数组。 */
            bool shadow_sampling(const Document &profile, std::size_t outdoor, diagnostics::Failure &failure) {
                // 060D983C、060D9C7F。只在来源选择 PCSS 时引入其纹理依赖。
                const auto mode = little<std::uint32_t>(profile.ebx.bytes, outdoor + 0x12c);
                if (mode == 0 && !options.shadow_sampling) {
                    scene.diagnostics.push_back({"bf_shadow_filter", "OutdoorLight selects PCF."});
                    return true;
                }
                shadow_sampling_required = true;
                if (mode > 1) {
                    return unavailable_content(failure, "Unverified BF outdoor shadow filter mode");
                }
                // 27309814 RVA 0939AD90，t9 使用 64 层 RG16_UNORM，按帧号低六位选层。
                constexpr auto name = "systems/render/textures/noise/fastnoise_uniform_rg_128_64";
                Body source;
                asset::ImageData noise;
                asset::ImageReadOptions settings;
                settings.mip = 0;
                settings.rgba = false;
                settings.native_mips = false;
                if (!content.named_body(profile.body.ref, {texture_type}, name, source, failure) ||
                    !texture_image(content, source, settings, noise, failure)) {
                    return false;
                }
                if (noise.dimension != asset::ImageDimension::d2_array || noise.width != 128 || noise.height != 128 ||
                    noise.array_layers != 64 || noise.dxgi_format != 35 || noise.srgb ||
                    noise.native_payload().size() != 128 * 128 * 64 * 4) {
                    return unavailable_content(failure, "BF outdoor shadow noise requires a 128x128x64 RG16 array");
                }
                // 039F1160 复制属性，060D9BE9..9D4F 和 060DA62D..A6EB 写入着色常量。
                // 按 b8f8520 / b8f8ba0 的相同字段键从 EBX 取值，保留样本数的整数位型。
                const auto bytes = profile.ebx.bytes.subspan(outdoor);
                std::array words{little<std::uint32_t>(bytes, 0x124),
                    little<std::uint32_t>(bytes, 0x19c),
                    little<std::uint32_t>(bytes, 0x144),
                    little<std::uint32_t>(bytes, 0x150),
                    little<std::uint32_t>(bytes, 0x164),
                    std::bit_cast<std::uint32_t>(0.05f),
                    0u};
                if (options.shadow_sampling) {
                    const auto &v = *options.shadow_sampling;
                    if (!(v[0] >= 1 && v[0] <= 36 && v[1] >= 1 && v[1] <= 36 && v[6] >= 0 && v[6] <= 63) ||
                        std::floor(v[0]) != v[0] || std::floor(v[1]) != v[1] || std::floor(v[6]) != v[6] ||
                        !std::ranges::all_of(v,
                            [](float value) {
                        return std::isfinite(value) && value >= 0;
                    }) ||
                        v[4] < 1 || v[4] >= 180) {
                        return unavailable_content(failure, "Invalid BF shadow sampling parameters");
                    }
                    words = {std::uint32_t(v[0]),
                        std::uint32_t(v[1]),
                        std::bit_cast<std::uint32_t>(v[2]),
                        std::bit_cast<std::uint32_t>(v[3]),
                        std::bit_cast<std::uint32_t>(v[4]),
                        std::bit_cast<std::uint32_t>(v[5]),
                        std::uint32_t(v[6])};
                }
                asset::ProviderPayload sampling{"native", "bf.shadow_sampling", 1, {}};
                sampling.bytes.resize(sizeof(words));
                std::memcpy(sampling.bytes.data(), words.data(), sizeof(words));
                sampling.bytes.append_range(noise.native_payload());
                scene.illumination_fields.push_back(std::move(sampling));
                scene.diagnostics.push_back({"bf_shadow_sampling",
                    std::format(
                        "{} PCSS (OutdoorLight mode {}): filter {}, search {}, scale {}, limit {}, angle {} degrees, near scale {}, initial slice {}. Noise {}.",
                        options.shadow_sampling ? "Explicit" : "Authored",
                        mode,
                        words[0],
                        words[1],
                        std::bit_cast<float>(words[2]),
                        std::bit_cast<float>(words[3]),
                        std::bit_cast<float>(words[4]),
                        std::bit_cast<float>(words[5]),
                        words[6],
                        source.ref.asset_id)});
                return true;
            }

            /** @brief 原始天空候选的方向光均相同时可独立准备静态太阳，图片预设仍由天空选择。 */
            bool world_sun(std::span<const std::pair<const Document *, std::size_t>> skies,
                std::span<const std::pair<const Document *, std::size_t>> lights,
                std::optional<std::size_t> &outdoor,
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
                    if (skies.size() == 1) {
                        outdoor = source->second;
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
                        ? "Original sun direction, color and intensity are prepared as a static reference. Dynamic exposure, cloud shadows and layered light overrides remain unresolved."
                        : "The original panorama profiles share identical sun direction, color and intensity. The common static sun is prepared. Panorama selection, dynamic exposure, cloud shadows and layered light overrides remain unresolved."});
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

            /** @brief 从已核验边界的曝光组件读取当前辉光模式所需的字段，保留原始浮点编码。 */
            bool prepare_bloom(View bytes, diagnostics::Failure &failure) {
                const auto value = [&](std::size_t offset) {
                    return std::bit_cast<float>(little<std::uint32_t>(bytes, offset));
                };
                // 27309814 b8f0d90 与 b8fc890 按字段哈希对应。仅取同一完整静态预设的启用分支。
                const auto bloom_mode = little<std::uint32_t>(bytes, 0x134);
                const std::array tint{value(0xe0), value(0xe4), value(0xe8)};
                if (!std::ranges::all_of(tint, [](float x) {
                    return std::isfinite(x);
                })) {
                    return invalid_content(failure, "Nonfinite Frostbite bloom tint");
                }
                if (tint == std::array<float, 3>{}) {
                    return true;
                }
                if (bloom_mode > 1) {
                    scene.diagnostics.push_back({"bf_bloom_unsupported",
                        std::format("Bloom mode {} requires a separate runtime selection.", bloom_mode)});
                    return true;
                }
                asset::ProviderPayload bloom{"native", "bf.gaussian_bloom", 1, {}};
                bloom.bytes.push_back(static_cast<std::uint8_t>(bloom_mode));
                const auto append = [&](std::size_t offset) {
                    bloom.bytes.insert(bloom.bytes.end(), bytes.begin() + offset, bytes.begin() + offset + 4);
                    return std::isfinite(value(offset));
                };
                for (auto offset : {0xe0, 0xe4, 0xe8}) {
                    append(offset);
                }
                if (bloom_mode == 0) {
                    if (!append(0x13c)) {
                        return invalid_content(failure, "Nonfinite Frostbite bloom falloff");
                    }
                } else {
                    // 6117daf..6117e1d 的五个插值点按运行时顺序排列。
                    constexpr std::array colors{0xa0, 0x80, 0xf0, 0xd0, 0x90};
                    constexpr std::array weights{0x1ac, 0x150, 0x160, 0x19c, 0x144};
                    for (std::size_t i = 0; i < colors.size(); ++i) {
                        const auto color = colors[i];
                        if (!append(color) || !append(color + 4) || !append(color + 8) || !append(weights[i])) {
                            return invalid_content(failure, "Nonfinite Frostbite bloom control point");
                        }
                    }
                }
                scene.effect_sources.push_back(std::move(bloom));
                scene.diagnostics.push_back({"bf_gaussian_bloom",
                    std::format(
                        "Static profile bloom mode {} with RGB ({}, {}, {}). Runtime blending and lens modulation are excluded.",
                        bloom_mode,
                        tint[0],
                        tint[1],
                        tint[2])});

                return true;
            }

            /** @brief 计算无历史、无相机覆盖和无测光输入的首帧场景曝光，不推进时间适应。 */
            bool initial_exposure(const Document &profile, std::size_t component, diagnostics::Failure &failure) {
                const auto bytes = profile.ebx.bytes.first(profile.ebx.data_end);
                if (!contains(bytes, component, 0x1da)) {
                    return invalid_content(failure, "Frostbite exposure component exceeds its source");
                }
                const auto value = [&](std::size_t offset) {
                    return std::bit_cast<float>(little<std::uint32_t>(bytes, component + offset));
                };
                // 27309814 b8fc5c0 的运行时字段按哈希匹配 ee41b2cc。+15d 启用补偿曲线时须另解曲线。
                const auto mode = bytes[component + 0x1d6] ? little<std::uint32_t>(bytes, component + 0x1a8) : 0u;
                if (mode > 3 || bytes[component + 0x1d8]) {
                    return true;
                }

                const auto compensation = value(0x174);
                float ev = value(0x1a0);
                if (mode) {
                    // 606c740 无前帧时倍率为 1。81b5bed、81b5dab、81b5dd3 取构造设置。
                    // 5144334..514451b 无测光样本时限制前值，超过死区才更新。
                    const bool limits = bytes[component + 0x1d9] != 0;
                    const float low = limits ? value(0x1bc) : -10.f, high = limits ? value(0x1b8) : 25.f;
                    const float down = value(0x154), up = value(0x140);
                    if (!std::isfinite(low) || !std::isfinite(high) || low > high || !std::isfinite(down) ||
                        !std::isfinite(up)) {
                        return invalid_content(failure, "Invalid Frostbite exposure bounds");
                    }
                    const auto previous = std::log2(0.83333331f);
                    ev = std::clamp(previous, low, high);
                    if (ev >= previous - down && ev <= previous + up) {
                        ev = previous;
                    }
                }
                // 51442ec、5144738..5144765。新视图 +b4 非零，未进入跨帧插值。
                const auto scale = 0.83333331f * std::exp2(compensation - ev);
                if (!std::isfinite(scale) || scale <= 0) {
                    return invalid_content(failure, "Invalid Frostbite initial scene exposure");
                }
                if (!prepare_bloom(bytes.subspan(component, 0x1da), failure)) {
                    return false;
                }
                scene_exposure = scale;
                scene.directional_light->preview_radiance_scale = scale;
                scene.diagnostics.push_back({"bf_initial_exposure",
                    std::format(
                        "Initial scene exposure {} from mode {}, EV {}, compensation {}. Original profile, default renderer settings, no camera overrides, metering history or adaptation.",
                        scale,
                        mode,
                        ev,
                        compensation)});
                return true;
            }

            /** @brief 按单一环境全权重路径冻结调色参数和原生三维纹理，独立于预览贴图分辨率。 */
            bool color_correction(const Document &profile, std::size_t component, diagnostics::Failure &failure) {
                const auto bytes = profile.ebx.bytes.first(profile.ebx.data_end);
                if (!contains(bytes, component, 0x105)) {
                    return invalid_content(failure, "Frostbite color correction exceeds its component");
                }
                // 8533d90..8534523 映射为属性 +8c、+8e、+70。5df305a..5df3113 只处理启用的非空纹理。
                if (!bytes[component + 0x102] || !bytes[component + 0x103] ||
                    !little<std::uint64_t>(bytes, component + 0xf0)) {
                    return true;
                }
                View ids;
                const Document *texture;
                std::size_t object;
                if (!profile.ebx.external(component + 0xf0, ids, failure) ||
                    !follow(profile, component + 0xf0, texture, object, failure)) {
                    return false;
                }
                const auto &ebx = texture->ebx;
                if (object != ebx.object(0) || ebx.type(object) != "69c3a1ca0aea24094ff61e7367ee4d08" ||
                    ebx.signature(object) != "41f02375" || !std::ranges::equal(ebx.file_guid, ids.first(16))) {
                    return unavailable_content(failure, "Unverified BF color cube asset identity or layout");
                }
                // 5df31e9..5df31f6 写入取样标志，6047097..60470c3 映射为 +1 或 −1。
                if (!contains(ebx.bytes.first(ebx.data_end), object, 0x3c) ||
                    little<std::uint32_t>(ebx.bytes, object + 0x38) != 1) {
                    return unavailable_content(failure, "BF color cube requires the curved resampling permutation");
                }
                Body source;
                asset::ImageData cube;
                asset::ImageReadOptions settings;
                settings.rgba = false;
                settings.mip = 0;
                settings.native_mips = false;
                if (!payload_resource(content, texture->body, texture_type, source, failure) ||
                    !texture_image(content, source, settings, cube, failure)) {
                    return false;
                }
                const auto &pixels = cube.native_payload();
                if (cube.dimension != asset::ImageDimension::d3 || cube.width != 33 || cube.height != 33 ||
                    cube.depth != 33 || cube.dxgi_format != 24 || cube.srgb || pixels.size() != 33 * 33 * 33 * 4) {
                    return unavailable_content(
                        failure, "BF color correction requires an original 33-cubed RGB10A2 volume");
                }
                // 60479a8..60479c8 取四组颜色。开关未开时 604794f..604797e 取单位向量。
                asset::ProviderPayload payload{"native", "bf.color_correction", 1, {}};
                auto &data = payload.bytes;
                data.reserve(96 + pixels.size());
                for (const auto row : {0x80, 0x90, 0xd0, 0xe0}) {
                    for (int channel = 0; channel < 4; ++channel) {
                        const auto offset = channel == 3 && row == 0x80 ? 0xfc : row + channel * 4;
                        const auto value =
                            bytes[component + 0x104] ? little<std::uint32_t>(bytes, component + offset) : 0x3f800000u;
                        if (!std::isfinite(std::bit_cast<float>(value))) {
                            return invalid_content(failure, "Nonfinite BF color correction parameter");
                        }
                        for (unsigned shift = 0; shift < 32; shift += 8) {
                            data.push_back(static_cast<std::uint8_t>(value >> shift));
                        }
                    }
                }
                data.insert(data.end(), ids.begin(), ids.end());
                data.insert(data.end(), pixels.begin(), pixels.end());
                scene.effect_sources.push_back(std::move(payload));
                scene.diagnostics.push_back({"bf_color_correction",
                    std::format(
                        "Prepared original color cube {} for a single full-weight profile, direct Y-flipped lookup, neutral white balance and linear LUT filter. Runtime blending, HDR display mapping and metering are not included.",
                        hex_bytes(ids))});
                return true;
            }

            /** @brief 准备 ProceduralSky 原始 t1/t4/t5 与不含动态位移的球面 UV。 */
            bool panorama_sky(
                const Document &profile, std::size_t component, std::size_t outdoor, diagnostics::Failure &failure) {
                const auto bytes = profile.ebx.bytes.first(profile.ebx.data_end);
                if (!contains(bytes, component, 736)) {
                    return invalid_content(failure, "Frostbite procedural sky component exceeds its source");
                }
                // 27309814 RVA b441540 的 b90a5e0 字段表，850c4ac 初始化 +24c 为 0。
                // b9124d0 的同名字段 520241af 在运行时 +10+29d。5e23e62 的半高渐变分支要求值为 1。
                if (little<std::uint32_t>(bytes, component + 0x24c) != 0 || bytes[component + 0x2cf] != 1 ||
                    bytes[component + 0x2d2] > 1) {
                    return unavailable_content(
                        failure, "Frostbite sky uses an unverified program or gradient projection");
                }
                const auto value = [&](std::size_t offset) {
                    return std::bit_cast<float>(little<std::uint32_t>(bytes, component + offset));
                };
                const auto u_min = value(0x1b0);
                const auto u_extent = value(0x264) - u_min;
                const auto v_min = value(0x1d4);
                const auto v_extent = (1.0f - value(0x1a8)) - (1.0f - v_min);
                if (!(u_extent > 0) || !(v_extent < 0)) {
                    return invalid_content(failure, "Frostbite sky has invalid original panoramic bounds");
                }
                asset::ScenePanoramaSky prepared;
                prepared.profile = profile.body.ref;
                // 5e23dcd..5e23e5b 先取倒数再相乘，c4 的偏移也沿用这个舍入结果。
                const auto inverse_u = 1.0f / u_extent;
                const auto inverse_v = 1.0f / v_extent;
                prepared.panorama_uv = {
                    inverse_u, -2.0f * inverse_v, -u_min * inverse_u, 1.0f - (v_min - 1.0f) * inverse_v};
                prepared.gradient_uv = bytes[component + 0x2d2]
                    ? std::array{inverse_u, -inverse_v, -u_min * inverse_u, 0.5f - (v_min - 1.0f) * inverse_v * 0.5f}
                    : std::array{1.0f, 1.0f, 0.0f, 0.0f};
                prepared.rotation_blend = {value(0x240), value(0x204), value(0x1cc), value(0x258)};

                // 6045478..60458a9。天空入射方向允许单独覆盖，两个原始角度均为度。
                const auto &light = *scene.directional_light;
                auto direction = light.direction;
                if (bytes[outdoor + 0x1b8]) {
                    const auto radians = [&](std::size_t offset) {
                        return std::bit_cast<float>(little<std::uint32_t>(bytes, outdoor + offset)) *
                            (std::numbers::pi_v<float> / 180.0f);
                    };
                    const auto azimuth = radians(0x11c);
                    const auto elevation = radians(0x128);
                    if (!std::isfinite(azimuth) || !std::isfinite(elevation)) {
                        return invalid_content(failure, "Nonfinite sky direction override");
                    }
                    const auto horizontal = std::cos(elevation);
                    direction = {std::sin(azimuth) * horizontal, std::sin(elevation), std::cos(azimuth) * horizontal};
                }
                // 6045910、604594e -> 5e24ddd..5e24df5 的 c1.w。5e24e57..5e24e7e 写普通视图 c0。
                const auto gain = value(0x1e4);
                if (!std::isfinite(gain) || !std::isfinite(value(0x1f4)) || !std::isfinite(value(0x254))) {
                    return invalid_content(failure, "Nonfinite sky luminance or scattering parameter");
                }
                prepared.solar_scattering = {std::max(0.0f, gain * light.linear_rgb[0]),
                    std::max(0.0f, gain * light.linear_rgb[1]),
                    std::max(0.0f, gain * light.linear_rgb[2]),
                    value(0x1f4)};
                prepared.direction_luminance = {-direction[0], -direction[1], -direction[2], value(0x254)};
                if (gi_environment) {
                    prepared.distant_lighting = gi_environment->distant;
                }
                prepared.preview_radiance_scale = light.preview_radiance_scale;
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
                // 5e2d7df、5e2d82a 把两路相位都乘以运行时 +1f0（EBX +1c0）。
                // 非零周期和零增益下，cbf4d307 的两组纹理坐标重合。
                const auto cycle = value(0x2c0);
                const bool stationary = std::isfinite(cycle) && cycle > 0 && value(0x1c0) == 0.0f;
                // 604103d..60410d8 依属性 88624a3c、85383cb7 写入两层引用。
                // 5e23814..5e23885 还要求增益非零。两层均关闭时 c10.zw 为零，PS 487 不混入查表颜色。
                const bool lookup = (little<std::uint64_t>(bytes, component + 0x1a0) && value(0x200) != 0.0f) ||
                    (little<std::uint64_t>(bytes, component + 0x160) && value(0x2b0) != 0.0f);
                std::string details = stationary
                    ? "The original gradient, panorama and mask have zero displacement gain."
                    : "The original gradient, panorama and mask are prepared without dynamic displacement.";
                details += lookup ? " Active sky lookup layers are unresolved."
                                  : " Both lookup layers are inactive in the selected static profile.";
                details +=
                    " BF applies FP16 dithering using the preview submission count. Dynamic exposure, shared dither counter, runtime settings and layered environment changes remain unresolved.";
                scene.diagnostics.push_back({"frostbite_sky_partial", std::move(details)});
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

            /** @brief 只解析地图实际访问的照明组件，按完整导入身份读取同一来源的数据库。 */
            bool enlighten(const Document &document, std::size_t object, diagnostics::Failure &failure) {
                const auto data = document.ebx.bytes.first(document.ebx.data_end);
                if (!contains(data, object, 52)) {
                    return invalid_content(failure, "Frostbite Enlighten component is truncated");
                }
                const Document *owner;
                std::size_t root;
                if (!follow(document, object + 32, owner, root, failure)) {
                    return false;
                }
                if (owner->ebx.type(root) != "9e36ed46b4cded79b73ec0be2e1808ea" ||
                    owner->ebx.signature(root) != "b3702cd5" ||
                    !contains(owner->ebx.bytes.first(owner->ebx.data_end), root, 96)) {
                    return unavailable_content(
                        failure, "Frostbite Enlighten component has an unsupported database owner");
                }
                EnlightenLayer layer;
                // 634c504..634c50d、634c5b1..634c5b9。登记数据和初始状态分别传递。
                layer.priority = std::bit_cast<std::int32_t>(little<std::uint32_t>(data, object + 40));
                layer.initially_enabled = data[object + 50] != 0;
                layer.owner = owner->body.ref;
                if (!owner->ebx.resource(root + 88, layer.database, failure)) {
                    return false;
                }
                enlighten_layers.push_back(std::move(layer));
                return true;
            }

            /** @brief 仅使用当前世界直接引用的着色库，按导入对象和 RES 元数据双重校验。 */
            bool world_enlighten_shaders(EnlightenShaders &shaders, diagnostics::Failure &failure) {
                const auto &ebx = world_document->ebx;
                const auto root = ebx.object(0);
                if (ebx.signature(root) != "0d03ab37" || !contains(ebx.bytes.first(ebx.data_end), root, 268) ||
                    !little<std::uint32_t>(ebx.bytes, root + 264)) {
                    return unavailable_content(
                        failure, "Frostbite world has no verified Enlighten shader database reference");
                }
                const Document *owner;
                std::size_t object;
                std::string key;
                std::uint32_t count;
                Body body;
                if (!follow(*world_document, root + 264, owner, object, failure) ||
                    !enlighten_shader_reference(owner->ebx, object, key, count, failure) ||
                    !content.body(owner->body.ref, enlighten_shader_database_type, key, body, failure) ||
                    !enlighten_shaders(body, body.bytes, shaders, failure, content.stop())) {
                    return false;
                }
                if (shaders.size() != count) {
                    return invalid_content(failure, "Frostbite Enlighten shader count differs from its owner");
                }
                return true;
            }

            /** @brief 分层统计原始键的 lower_bound 命中。多分层可重叠，不跨层累加或代替运行时选择。 */
            bool report_enlighten(diagnostics::Failure &failure) {
                if (!enlighten_layers.empty() && gi_environment && scene.directional_light) {
                    const auto &gi = *gi_environment;
                    scene.diagnostics.push_back({"frostbite_enlighten_environment",
                        std::format(
                            "GI profile {}: corrected incident direction [{}, {}, {}], original gain {}, static directional RGB [{}, {}, {}], special albedo [{}, {}, {}]. Static targets before temporal and volume overrides.",
                            scene.directional_light->source.asset_id,
                            gi.incident[0],
                            gi.incident[1],
                            gi.incident[2],
                            gi.gain,
                            gi.radiance[0],
                            gi.radiance[1],
                            gi.radiance[2],
                            gi.special_albedo[0],
                            gi.special_albedo[1],
                            gi.special_albedo[2])});
                }
                EnlightenShaders shaders;
                if (world_document && !enlighten_layers.empty()) {
                    diagnostics::Failure issue;
                    if (!world_enlighten_shaders(shaders, issue)) {
                        if (issue.code != "missing_dependency" && issue.code != "unsupported_content") {
                            failure = std::move(issue);
                            return false;
                        }
                        scene.diagnostics.push_back({issue.code, issue.message});
                    }
                }
                // 61f38d2..61f3904 按有符号整数降序。61f61f0..61f620f 在命中后停止，
                // 即使变换为零也不继续寻找有 UV 的层。相同优先级的运行时登记顺序未知。
                std::ranges::stable_sort(enlighten_layers, std::greater<>{}, &EnlightenLayer::priority);
                struct Candidate {
                    const EnlightenLayer *first;
                    const EnlightenLayer::Entry *entry;
                    bool tied = false;
                };
                std::map<std::uint32_t, Candidate> candidates;
                using Mapping = std::array<float, 8>;
                std::map<const EnlightenLayer *, std::array<float, 3>> atlases;
                const auto first_enabled =
                    std::ranges::find(enlighten_layers, true, &EnlightenLayer::initially_enabled);
                std::uint64_t atlas_y = 0;
                std::size_t grid_slice = 0;
                for (auto &layer : enlighten_layers) {
                    diagnostics::Failure issue;
                    if (!read_enlighten_layer(content, shaders, gi_environment, probe_grids, layer, issue)) {
                        if (issue.code != "missing_dependency" && issue.code != "unsupported_content") {
                            failure = std::move(issue);
                            return false;
                        }
                        scene.diagnostics.push_back({issue.code, issue.message});
                        continue;
                    }
                    if (layer.grid_cells) {
                        scene.diagnostics.push_back({"bf_enlighten_grid",
                            std::format(
                                "Database {} links {} grid cells in {} chunks to {} of {} streamed volumes and {} positions. Verified PIPC and PBPC input only, without runtime residency or filtering.",
                                layer.database,
                                layer.grid_cells,
                                layer.grid_blocks,
                                layer.grid_volumes,
                                layer.streamed_volumes,
                                layer.grid_rows)});
                    }
                    if (layer.probe_positions) {
                        scene.diagnostics.push_back({"bf_enlighten_probes",
                            std::format(
                                "Database {}: verified {} embedded and {} streamed probe sets with {} positions (GESH and GEPI). GESH groups {}, matrix terms {}, environment columns {}, empty rows {}, GEPI rows requiring external coefficients {}. Static sun bounce resolved {} rows, {} positive, peak absolute coefficients ({}, {}, {}, {}). Excludes environment lighting and deferred application.",
                                layer.database,
                                layer.inline_volumes,
                                layer.streamed_volumes,
                                layer.probe_positions,
                                layer.probe_groups,
                                layer.probe_terms,
                                layer.probe_environment_columns,
                                layer.empty_probe_rows,
                                layer.external_probe_rows,
                                layer.resolved_probe_rows,
                                layer.positive_probe_rows,
                                layer.probe_peak[0],
                                layer.probe_peak[1],
                                layer.probe_peak[2],
                                layer.probe_peak[3])});
                    }
                    if (scene.panorama_sky && !layer.probe_transfer.empty()) {
                        scene.illumination_fields.push_back({"native", "bf.gesh", 3, std::move(layer.probe_transfer)});
                        for (auto &packet : layer.grid_transfers) {
                            scene.diagnostics.push_back({"bf_probe_grid_source",
                                std::format(
                                    "Grid slice {} uses world component {} grid {} layer {} with initial grid {} in database {}.",
                                    grid_slice++,
                                    little<std::uint32_t>(packet, 0),
                                    little<std::uint32_t>(packet, 4),
                                    little<std::uint32_t>(packet, 8),
                                    little<std::uint32_t>(packet, 12),
                                    layer.database)});
                            scene.illumination_fields.push_back({"native", "bf.gigrid", 2, std::move(packet)});
                        }
                    }
                    if (scene.panorama_sky && layer.texels && layer.initially_enabled) {
                        if (layer.transfer) {
                            const auto width = little<std::uint32_t>(*layer.transfer, 0);
                            const auto height = little<std::uint32_t>(*layer.transfer, 4);
                            scene.illumination_fields.push_back({"native", "bf.gesg", 2, std::move(*layer.transfer)});
                            scene.diagnostics.push_back({"bf_static_transfer",
                                std::format(
                                    "Static GESG atlas {} (database {}, {} texels, {}x{} at y={}) has complete ordinary columns and deferred environment slots.",
                                    atlases.size(),
                                    layer.database,
                                    layer.texels,
                                    width,
                                    height,
                                    atlas_y)});
                            atlases.emplace(&layer, std::array{float(width), float(height), float(atlas_y)});
                            atlas_y += height;
                        } else {
                            scene.diagnostics.push_back({"bf_static_transfer_unavailable",
                                std::format(
                                    "Database {} lacks complete static GESG inputs or a supported matrix layout.",
                                    layer.database)});
                        }
                    }
                    if (!layer.shader_keys.empty()) {
                        auto &keys = layer.shader_keys;
                        const auto references = keys.size();
                        std::ranges::sort(keys);
                        keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
                        std::size_t missing = 0, special = 0;
                        std::string first;
                        for (const auto &key : keys) {
                            if (key == enlighten_special_key) {
                                ++special;
                            } else if (!shaders.contains(key)) {
                                if (!missing) {
                                    first = hex_bytes(key);
                                }
                                ++missing;
                            }
                        }
                        scene.diagnostics.push_back({"frostbite_enlighten_shaders",
                            std::format(
                                "Enlighten database {}: {} workspace references, {} of {} ordinary distinct keys resolved in {} shader records. {} special keys, {} unresolved{}. {} cluster material slots ({} special), {} samples. {} clusters with static albedo before runtime overrides.",
                                layer.database,
                                references,
                                keys.size() - missing - special,
                                keys.size() - special,
                                shaders.size(),
                                special,
                                missing,
                                missing ? ", first key " + first : "",
                                layer.material_slots,
                                layer.special_slots,
                                layer.material_samples,
                                layer.albedo.size())});
                    }
                    std::size_t hits = 0, instances = 0, atlas = 0, linked = 0;
                    std::array<std::size_t, 4> mesh_types{};
                    for (const auto &[key, placements] : enlighten_placements) {
                        const auto count = placements.count;
                        const auto entry =
                            std::ranges::lower_bound(layer.entries, key, {}, &EnlightenLayer::Entry::key);
                        if (entry == layer.entries.end() || entry->key != key) {
                            continue;
                        }
                        ++hits;
                        instances += count;
                        if (layer.initially_enabled) {
                            const auto [selected, inserted] = candidates.try_emplace(key, Candidate{&layer, &*entry});
                            if (!inserted && selected->second.first->priority == layer.priority) {
                                selected->second.tied = true;
                            }
                        }
                        const auto mappings = std::span(layer.mappings).subspan(entry->first, entry->count);
                        if (std::ranges::any_of(mappings, [&](std::uint32_t index) {
                            // c8790461 与 a5f79f24 的最高位处理不同。无所选 VS 时只统计直接索引。
                            return !(index & 0x80000000u) && layer.transforms[index][0] != 0 &&
                                layer.transforms[index][1] != 0;
                        })) {
                            atlas += count;
                            if (entry->region_count == 1) {
                                linked += count;
                                for (std::size_t type = 0; type < mesh_types.size(); ++type) {
                                    mesh_types[type] += placements.types[type];
                                }
                            }
                        }
                    }
                    if (linked) {
                        const auto known = mesh_types[0] + mesh_types[1] + mesh_types[2] + mesh_types[3];
                        scene.diagnostics.push_back({"frostbite_enlighten_mesh_types",
                            std::format(
                                "Database {}: {} single-region placements with direct nonzero UV scales. Original EnlightenType before instance overrides: {} Dynamic, {} LightProbe, {} Static, {} Proxy, {} unknown. Proxy registration requires a separate service flag and excludes primary material lighting.",
                                layer.database,
                                linked,
                                mesh_types[0],
                                mesh_types[1],
                                mesh_types[2],
                                mesh_types[3],
                                linked - known)});
                    }
                    scene.diagnostics.push_back({"frostbite_enlighten_layer",
                        std::format(
                            "Enlighten database {} (priority {}, initially enabled {}): {} of {} grouped placement keys match {} entries, {} matching placements, {} with directly indexed nonzero UV scales, {} of those linked to exactly one decoded region. {} GESG regions ({} texels, {} weights including {} environment terms and {} sentinel slots), {} unresolved regions. {} texels have nonzero environment weights, {} require cubemap readback after static lower hemisphere settings. Runtime layer selection and GI shading unresolved.",
                            layer.database,
                            layer.priority,
                            layer.initially_enabled,
                            hits,
                            enlighten_placements.size(),
                            layer.entries.size(),
                            instances,
                            atlas,
                            linked,
                            layer.regions,
                            layer.texels,
                            layer.terms,
                            layer.environment_terms,
                            layer.sentinels,
                            layer.unresolved,
                            layer.environment_coverage.affected,
                            layer.environment_coverage.readback)});
                    if (gi_environment && layer.clusters) {
                        scene.diagnostics.push_back({"frostbite_enlighten_visibility",
                            std::format(
                                "Enlighten database {}: corrected static sun direction sampled {} of {} clusters, {} nonzero visibility values. Unit sun response after GEIW normals and visibility is positive in {} clusters (sum {:.5f}). "
                                "Static solar bounce through albedo and GEDG resolves {} of {} output texels, {} positive, RGB peaks ({:.5f}, {:.5f}, {:.5f}). "
                                "FP16 gain {}, {} packed texels, {} positive, {} clipped, stored RGB peaks ({:.6f}, {:.6f}, {:.6f}). "
                                "Compressed single-direction solve resolves {} reduced texels, {} with energy (unclamped normal response sum {:.5f} over those texels). "
                                "{} denominators clamped, encoded RGBA sums ({:.5f}, {:.5f}, {:.5f}, {:.5f}). "
                                "Expanded {} RGBA8 texels, byte sums ({}, {}, {}, {}), {} irradiance texels outside expanded blocks. "
                                "Excludes environment, dynamic gains and emission. No runtime irradiance applied.",
                                layer.database,
                                layer.sampled,
                                layer.clusters,
                                layer.exposed,
                                layer.lit_clusters,
                                layer.response_sum,
                                layer.resolved_texels,
                                layer.texels,
                                layer.positive_texels,
                                layer.peak_reflected[0],
                                layer.peak_reflected[1],
                                layer.peak_reflected[2],
                                layer.fp16_gain ? std::format("{}", *layer.fp16_gain) : "unavailable",
                                layer.irradiance.packed,
                                layer.irradiance.positive,
                                layer.irradiance.clipped,
                                layer.irradiance.peak[0],
                                layer.irradiance.peak[1],
                                layer.irradiance.peak[2],
                                layer.directions.resolved,
                                layer.directions.positive,
                                layer.directions.response_sum,
                                layer.directions.clamped,
                                layer.directions.encoded_sum[0],
                                layer.directions.encoded_sum[1],
                                layer.directions.encoded_sum[2],
                                layer.directions.encoded_sum[3],
                                layer.directions.expanded,
                                layer.directions.packed_sum[0],
                                layer.directions.packed_sum[1],
                                layer.directions.packed_sum[2],
                                layer.directions.packed_sum[3],
                                layer.directions.uncovered)});
                    }
                }
                if (!candidates.empty()) {
                    std::map<const EnlightenLayer *, std::size_t> leaders;
                    std::size_t tied = 0;
                    std::set<std::uint32_t> mapped_meshes;
                    std::map<std::size_t, Mapping> by_placement;
                    // 6070f07..6070f31 取活动列表首项。优先级相同且登记顺序不可知时不猜。
                    const bool exposure_known = scene_exposure && first_enabled != enlighten_layers.end() &&
                        first_enabled->lightmap_exposure && atlases.contains(&*first_enabled) &&
                        std::ranges::count_if(enlighten_layers, [&](const auto &other) {
                        return other.initially_enabled && other.priority == first_enabled->priority;
                    }) == 1;
                    for (const auto &[key, candidate] : candidates) {
                        if (candidate.tied) {
                            ++tied;
                        } else {
                            ++leaders[candidate.first];
                            const auto &layer = *candidate.first;
                            const auto &entry = *candidate.entry;
                            if (!layer.single_direction_pair || !layer.fp16_gain || entry.count != 1 ||
                                entry.region_count != 1) {
                                continue;
                            }
                            const auto index = layer.mappings[entry.first];
                            if ((index & 0x80000000u) || !layer.transforms[index][0] || !layer.transforms[index][1]) {
                                continue;
                            }
                            const auto atlas = atlases.find(&layer);
                            const auto &uv = layer.transforms[index];
                            for (const auto &[first, end] : enlighten_placements.at(key).static_ranges) {
                                for (auto i = first; i < end; ++i) {
                                    mapped_meshes.insert(scene.instances[i].mesh_index);
                                    if (exposure_known && atlas != atlases.end()) {
                                        const auto &region = atlas->second;
                                        by_placement.emplace(i,
                                            Mapping{uv[0],
                                                uv[1],
                                                uv[2],
                                                uv[3],
                                                region[0],
                                                region[1],
                                                region[2],
                                                1.f / *first_enabled->lightmap_exposure});
                                    }
                                }
                            }
                        }
                    }
                    std::string counts;
                    for (const auto &layer : enlighten_layers) {
                        if (layer.initially_enabled) {
                            counts += std::format(" {}={}", layer.database, leaders[&layer]);
                        }
                    }
                    scene.diagnostics.push_back({"frostbite_enlighten_priority",
                        std::format(
                            "Among decoded initially enabled primary databases, {} distinct keys matched, {} tied for highest priority. Unique leaders by database:{}."
                            " Excludes runtime readiness, hierarchy masks, secondary lookups and mesh eligibility.",
                            candidates.size(),
                            tied,
                            counts)});
                    std::set<std::uint32_t> supported;
                    if (appearance && !mapped_meshes.empty() &&
                        !bundle_materials.lightmap_programs(mapped_meshes, *appearance, scene, supported, failure)) {
                        return false;
                    }
                    if (!supported.empty() && !by_placement.empty()) {
                        // scene_placements 按原场景顺序分发到网格。未命中的实例保留无光照图的原生叶。
                        std::map<std::uint32_t, std::vector<Mapping>> tables;
                        std::size_t receivers = 0;
                        for (std::size_t i = 0; i < scene.instances.size(); ++i) {
                            const auto index = scene.instances[i].mesh_index;
                            if (!supported.contains(index)) {
                                continue;
                            }
                            auto &row = tables[index].emplace_back();
                            if (const auto mapping = by_placement.find(i); mapping != by_placement.end()) {
                                row = mapping->second;
                                ++receivers;
                            }
                        }
                        std::size_t published = 0;
                        for (const auto &[index, rows] : tables) {
                            if (std::ranges::none_of(rows, [](const Mapping &row) {
                                return row[7] > 0;
                            })) {
                                continue;
                            }
                            auto &payload = scene.illumination_fields.emplace_back(
                                asset::ProviderPayload{"native", "bf.lightmap", 1, {}});
                            const auto header = std::bit_cast<std::array<std::uint8_t, 4>>(index);
                            const auto *bytes = reinterpret_cast<const std::uint8_t *>(rows.data());
                            payload.bytes.reserve(4 + rows.size() * sizeof(Mapping));
                            payload.bytes.insert(payload.bytes.end(), header.begin(), header.end());
                            payload.bytes.insert(payload.bytes.end(), bytes, bytes + rows.size() * sizeof(Mapping));
                            ++published;
                        }
                        scene.diagnostics.push_back({"bf_lightmap_receivers",
                            std::format(
                                "Prepared {} surface section placements on {} meshes for static single-direction lighting with the original panorama. No instance overrides or runtime database changes.",
                                receivers,
                                published)});
                    }
                }
                return true;
            }

            /** @brief 沿当前实例的容器路径查找级联，外部引用按文件和导出对象双重身份核对。 */
            bool ocean_cascades(const Document &document,
                std::size_t object,
                std::uint32_t &mask,
                std::uint32_t &enabled,
                float &largest_tile,
                std::vector<asset::ProviderPayload> &spectra,
                diagnostics::Failure &failure) {
                for (const auto *owner : containers) {
                    std::vector<OceanCascadeLink> links;
                    if (!ocean_cascade_links(owner->ebx, links, failure)) {
                        return false;
                    }
                    for (const auto &link : links) {
                        const auto &ebx = owner->ebx;
                        if (ebx.registered(ebx.import_offsets, link.field)) {
                            View ids;
                            if (!ebx.external(link.field, ids, failure)) {
                                return false;
                            }
                            if (!std::ranges::equal(ids.first(16), document.ebx.file_guid)) {
                                continue;
                            }
                            std::size_t source;
                            if (!document.ebx.export_object(ids.last(16), source, failure)) {
                                return false;
                            }
                            if (source != object) {
                                continue;
                            }
                        } else {
                            if (owner != &document) {
                                continue;
                            }
                            std::size_t source;
                            if (!ebx.internal(link.field, source, failure)) {
                                return false;
                            }
                            if (source != object) {
                                continue;
                            }
                        }
                        const auto bit = 1u << link.slot;
                        if (mask & bit) {
                            failure = {"ambiguous_dependency", "Multiple connections select the same BF ocean cascade"};
                            return false;
                        }
                        const Document *target;
                        std::size_t cascade;
                        if (!follow(*owner, link.field + 8, target, cascade, failure)) {
                            return false;
                        }
                        OceanCascadeSource source;
                        if (!ocean_cascade_source(target->ebx, cascade, source, failure)) {
                            return false;
                        }
                        largest_tile = std::max(largest_tile, source.tile_size);
                        if (source.enabled) {
                            enabled |= bit;
                            if (source.resolution == source.cpu_resolution && source.resolution <= 512) {
                                OceanSpectrumSummary summary;
                                std::vector<std::array<float, 2>> amplitudes;
                                if (!ocean_initial_spectrum(source, content.stop(), summary, failure, &amplitudes)) {
                                    return false;
                                }
                                // 5c98d49..e23 初始图只使用 H0，每行 8N 字节。保留槽号，不能按遍历次序选择。
                                const std::array<std::uint32_t, 9> header{static_cast<std::uint32_t>(link.slot),
                                    source.resolution,
                                    std::bit_cast<std::uint32_t>(source.tile_size),
                                    static_cast<std::uint32_t>(source.wave_thickness),
                                    std::bit_cast<std::uint32_t>(source.foam_half_life),
                                    std::bit_cast<std::uint32_t>(source.foam_threshold),
                                    std::bit_cast<std::uint32_t>(source.foam_divisor),
                                    std::bit_cast<std::uint32_t>(source.thickness_scale),
                                    std::bit_cast<std::uint32_t>(source.horizontal_amplitude)};
                                asset::ProviderPayload payload{"native", "bf.ocean_spectrum", 2, {}};
                                const auto data = std::as_bytes(std::span(amplitudes));
                                payload.bytes.resize(sizeof(header) + data.size());
                                std::memcpy(payload.bytes.data(), header.data(), sizeof(header));
                                std::memcpy(payload.bytes.data() + sizeof(header), data.data(), data.size());
                                spectra.push_back(std::move(payload));
                            }
                        }
                        mask |= bit;
                    }
                }
                return true;
            }

            /** @brief 从水体所属包选择构造视图的程序，保留没有执行的水体及其原因。 */
            bool ocean(const Document &document,
                std::size_t object,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure) {
                OceanSource source;
                std::uint32_t cascade_mask = 0, authored_enabled = 0;
                float largest_tile = 0;
                std::vector<asset::ProviderPayload> spectra;
                if (!ocean_source(document.ebx, object, source, failure) ||
                    !ocean_cascades(document, object, cascade_mask, authored_enabled, largest_tile, spectra, failure)) {
                    return false;
                }
                std::vector<ShaderSelection> programs;
                if (!bundle_materials.map_programs(document.body.ref, source.key, programs, failure)) {
                    return false;
                }
                // 5cd23bd..2485 先按父变换构造，再单独取原始上轴。5caa100..11d 只加半个上轴的 Y 分量。
                asset::SceneTransform world;
                const auto bytes = document.ebx.bytes.first(document.ebx.data_end);
                if (!creation_transform(bytes, object + 32, placement, world, failure)) {
                    return false;
                }
                const auto center_y =
                    world[13] + 0.5f * std::bit_cast<float>(little<std::uint32_t>(bytes, object + 52));
                const auto technique = ocean_techniques[ocean_construction_index];
                const auto program = std::ranges::find(programs, technique, &ShaderSelection::technique);
                if (program == programs.end() || !program->leaf) {
                    return unavailable_content(failure,
                        std::format("BF ocean {:016x} has no resolved leaf for construction technique {:016x}.",
                            source.key,
                            technique));
                }
                // 5c9a7c0、5c70f70。初始平面仅在模式 0 且没有额外裁剪平面和排除盒时可直接遍历。
                View exclusions;
                if (!document.ebx.array(object + 320, 32, exclusions, failure)) {
                    return false;
                }
                const auto selected = [&](std::size_t offset) {
                    return std::bit_cast<float>(
                        little<std::uint32_t>(bytes, object + offset + 4 * OceanSource::settings_index));
                };
                // 共享体 +4c/+50 为采样器表。两类程序复用 s2 波浪采样，整数页表另行判定。
                const auto shared = program->shader.shared;
                const auto sampler_offset = shared.size() >= 88 ? little<std::uint64_t>(shared, 80) : 0;
                const auto sampler_matches = [&](unsigned slot, std::uint64_t expected) {
                    return sampler_offset && sampler_offset <= shared.size() &&
                        shared.size() - sampler_offset >= (slot + 1) * 8 && little<std::uint32_t>(shared, 76) > slot &&
                        little<std::uint64_t>(shared, sampler_offset + slot * 8) == expected;
                };
                const auto &vertex = program->shader.stage_digests[0];
                float vertex_layout = 0;
                if (sampler_matches(2, 0x41f000c0)) {
                    if (vertex == "286d5a1299f46f65ed7a8f03aae744070ff9ce89c62316d16e138e0530d09191" &&
                        sampler_matches(0, 0x40f00000) && sampler_matches(5, 0x41f00252)) {
                        vertex_layout = 1;
                    } else if (vertex == "d19a01faf6aedb99d8bbe1ac79b096251049ddec654ac70b727a2a6dc049a16a" ||
                        vertex == "8fd40b6b702be137c178bde58208dbb46fb927a532bf384b4bff606156ae2bc4") {
                        vertex_layout = sampler_matches(6, 0x41f00252) ? 2.f : 0.f;
                        coarse_wave_mask = vertex_layout == 2;
                    }
                }
                const auto authored = [&](std::size_t offset) {
                    return std::bit_cast<float>(little<std::uint32_t>(bytes, object + offset));
                };
                // 1a4e653f 的 TEXCOORD1 和 fdcdb71f 的 t24..27 由同一个叶位提供。
                const bool cascade_slopes = vertex_layout == 2.f &&
                    vertex == "d19a01faf6aedb99d8bbe1ac79b096251049ddec654ac70b727a2a6dc049a16a" &&
                    program->shader.stage_digests[1] ==
                        "252d9a93b683b0702b5c6b5d750733a487e54343fa84974481534d82c4d46db1" &&
                    sampler_matches(3, 0x41f020c0);
                ocean_colour = cascade_slopes && little<std::uint64_t>(shared, 32) == 2968608673342174371ull &&
                    sampler_matches(5, 0x40f00212) && sampler_matches(7, 0x41f002d2);
                ocean_height = vertex_layout == 1.f || (cascade_slopes && sampler_matches(0, 0x40f00000));
                const std::array<float, 27> tree{world[12],
                    center_y,
                    world[14],
                    selected(404),
                    selected(420),
                    selected(452),
                    selected(436),
                    largest_tile,
                    source.subdivision_mode == 0 && !bytes[object + 613] && exclusions.empty() ? 1.f : 0.f,
                    world[12] + authored(176),
                    world[14] + authored(184),
                    authored(580),
                    vertex_layout,
                    authored(588),
                    authored(160),
                    authored(164),
                    authored(168),
                    authored(172),
                    static_cast<float>(authored_enabled),
                    cascade_slopes ? 1.f : 0.f,
                    bytes[object + OceanSource::overlap_offset] ? 1.f : 0.f,
                    authored(OceanSource::overlap_scale),
                    authored(OceanSource::overlap_scale + 4),
                    authored(OceanSource::overlap_scale + 8),
                    authored(OceanSource::overlap_shear),
                    authored(OceanSource::overlap_shear + 4),
                    authored(OceanSource::overlap_angle)};
                // set0 按完整参数身份绑定，仅附加该叶已全部解析的 cb1。
                View material_constants;
                if (cascade_slopes && little<std::uint64_t>(shared, 24) == 7252317856347261097ull) {
                    for (const auto &binding : program->material_bindings) {
                        const auto &table = binding.table;
                        if (table.source == 2 && table.category == 2 && !table.space && table.register_base == 1 &&
                            binding.constants.size() == 400) {
                            material_constants = binding.constants;
                            break;
                        }
                    }
                }
                asset::ProviderPayload tree_input{"native", "bf.ocean_tree", 8, {}};
                tree_input.bytes.resize(sizeof(tree) + material_constants.size());
                std::memcpy(tree_input.bytes.data(), tree.data(), sizeof(tree));
                if (!material_constants.empty()) {
                    std::memcpy(
                        tree_input.bytes.data() + sizeof(tree), material_constants.data(), material_constants.size());
                }
                bool surface_images = false;
                if (!material_constants.empty() && sampler_matches(4, 0x41f098c0)) {
                    std::array<std::uint32_t, 5> indices{};
                    diagnostics::Failure issue;
                    if (bundle_materials.map_surface_images(
                            document.body.ref, source.key, *program, *appearance, indices, issue)) {
                        surface_images = true;
                        const auto start = tree_input.bytes.size();
                        tree_input.bytes.resize(start + sizeof(indices));
                        std::memcpy(tree_input.bytes.data() + start, indices.data(), sizeof(indices));
                        for (const auto index : indices) {
                            if (!std::ranges::contains(scene.effect_images, index)) {
                                scene.effect_images.push_back(index);
                            }
                        }
                    } else if (issue.code == "unsupported_content" || issue.code == "missing_dependency" ||
                        issue.code == "ambiguous_dependency") {
                        scene.diagnostics.push_back({issue.code, issue.message});
                    } else {
                        failure = std::move(issue);
                        return false;
                    }
                }
                scene.effect_sources.push_back(std::move(tree_input));
                // G+28、30 为所有水面共用，实例选择另按视图计算。
                if (!std::ranges::any_of(scene.effect_sources, [](const auto &effect) {
                    return effect.format == "bf.ocean_patch";
                })) {
                    const auto &patch = ocean_patch();
                    asset::ProviderPayload payload{"native", "bf.ocean_patch", 1, {}};
                    const auto vertices = std::as_bytes(std::span(patch.vertices));
                    const auto indices = std::as_bytes(std::span(patch.indices));
                    payload.bytes.resize(vertices.size() + indices.size());
                    std::memcpy(payload.bytes.data(), vertices.data(), vertices.size());
                    std::memcpy(payload.bytes.data() + vertices.size(), indices.data(), indices.size());
                    scene.effect_sources.push_back(std::move(payload));
                }
                for (auto &spectrum : spectra) {
                    scene.effect_sources.push_back(std::move(spectrum));
                }
                const auto description = std::format(
                    "BF ocean {:016x} construction record {} leaf {} (static Y {}, cascade links {:#x}, authored enabled {:#x}, subdivision {}, simulation {}, "
                    "advection {})",
                    source.key,
                    program->record,
                    *program->leaf,
                    center_y,
                    cascade_mask,
                    authored_enabled,
                    source.subdivision_mode,
                    source.simulation_requested,
                    source.advection_requested);
                if (!surface_images || !ocean_height || !ocean_colour || tree[8] != 1.f || !authored_enabled) {
                    return unavailable_content(failure, description + " lacks a complete static ocean surface.");
                }
                scene.diagnostics.push_back({"bf_ocean_static_partial",
                    description +
                        " supports static above-water composition with a panorama, active probes and resolved terrain pages. "
                        "Interaction waves, underwater shading and screen-space reflection are unavailable."});
                return true;
            }

            /** @brief 读取静态轴对齐全局风场。27309814 的 05CE0020 组装向量、曲线和扰动系数。 */
            bool global_wind(const Ebx &ebx,
                std::size_t object,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure) {
                const auto data = ebx.bytes.first(ebx.data_end);
                if (!contains(data, object, 108)) {
                    return invalid_content(failure, "Truncated BF vector field placement");
                }
                if (!little<std::uint64_t>(data, object + 96) || ebx.registered(ebx.import_offsets, object + 96)) {
                    return true;
                }
                std::size_t field = 0;
                if (!ebx.internal(object + 96, field, failure)) {
                    return false;
                }
                if (ebx.type(field) != "408fe1eb69c2fbc7872fd716ee132938" || ebx.signature(field) != "6ef07db3") {
                    return true;
                }
                if (!contains(data, field, 188)) {
                    return invalid_content(failure, "Truncated BF global wind field");
                }
                asset::SceneTransform local;
                if (!transform(data, object + 32, local, failure)) {
                    return false;
                }
                const auto world = compose(placement, local);
                ++effect_sources.wind_count;
                auto &wind = effect_sources.wind;
                wind.fill(0);
                if (effect_sources.wind_count != 1 || little<std::uint32_t>(data, field + 184) != 16 ||
                    !data[field + 72] || little<std::uint32_t>(data, object + 104) != 0x3f800000u) {
                    return true;
                }
                const auto read = [&](std::size_t offset) {
                    return std::bit_cast<float>(little<std::uint32_t>(data, field + offset));
                };
                constexpr auto pi = std::bit_cast<float>(0x40490fdbu);
                if (!(read(64) > 0)) {
                    return true;
                }
                for (std::size_t i = 0; i < 3; ++i) {
                    if (world[4 * i + (i + 1) % 3] != 0 || world[4 * i + (i + 2) % 3] != 0 || !(world[5 * i] > 0) ||
                        !(read(48 + 4 * i) > 0)) {
                        return true;
                    }
                    wind[1 + i] = -world[12 + i];
                    wind[4 + i] = 1.f / world[5 * i];
                    wind[32 + i] = read(32 + 4 * i);
                    wind[36 + i] = pi / read(48 + 4 * i);
                    for (std::size_t j = 0; j < 3; ++j) {
                        wind[20 + i * 4 + j] = read(std::array{80u, 96u, 128u}[i] + 4 * j);
                    }
                    wind[23 + i * 4] = read(112 + 4 * i);
                }
                for (std::size_t i = 0; i < 4; ++i) {
                    wind[12 + i] = read(160 + 4 * i);
                    wind[16 + i] = read(144 + 4 * i);
                }
                wind[35] = pi / read(64);
                wind[40] = read(180);
                wind[39] = read(68) * read(68) * 0.0001f * wind[40] * 2.f;
                if (!std::ranges::all_of(wind, [](float v) {
                    return std::isfinite(v);
                })) {
                    return invalid_content(failure, "Non-finite BF global wind field");
                }
                wind[0] = std::bit_cast<float>(16u);
                return true;
            }

            bool node(const Document &document,
                std::size_t object,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure,
                std::optional<PlacementMaterialSource> material) {
                const auto type = document.ebx.type(object);
                const auto signature = document.ebx.signature(object);
                if (world_document && type == "9dd988cc85dee8135d3b854a255a13e1" && signature == "6181b626") {
                    return global_wind(document.ebx, object, placement, failure);
                }
                if (world_document && appearance && type == "21842510a0c6e7e75a7690a3d3e998ed" &&
                    signature == "57b143e1") {
                    diagnostics::Failure issue;
                    if (!effect_source(document, object, placement, issue)) {
                        if (issue.code != "missing_dependency" && issue.code != "ambiguous_dependency" &&
                            issue.code != "unsupported_content") {
                            failure = std::move(issue);
                            return false;
                        }
                        scene.diagnostics.push_back({issue.code, issue.message});
                    }
                    // 引用可读不代表效果已被激活，仍保留未绘制的放置统计。
                    unhandled_object(document, object);
                    return true;
                }
                if (world_document && appearance && type == "d6b9588f8672ca412cf6f85c0a5d0b27" &&
                    signature == "890c8f81") {
                    const Document *database = nullptr;
                    std::size_t root = 0;
                    ++scatter_references;
                    ScatterSources sources;
                    diagnostics::Failure issue;
                    if (!follow(document, object + 32, database, root, issue) ||
                        !scatter_sources(
                            content, bundle_materials, database->body.ref, database->ebx, root, sources, issue)) {
                        if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                            issue.code != "ambiguous_dependency") {
                            failure = std::move(issue);
                            return false;
                        }
                        scene.diagnostics.push_back({"terrain_scatter_unavailable", std::move(issue.message)});
                        return true;
                    }
                    std::size_t sections = 0, selected = 0;
                    for (const auto &mesh : sources.meshes) {
                        sections += mesh.sections.size();
                    }
                    for (const auto &[key, programs] : sources.programs) {
                        selected += std::ranges::count_if(programs, [](const auto &item) {
                            return item.leaf.has_value();
                        });
                    }
                    scene.diagnostics.push_back({"terrain_scatter_sources",
                        std::format(
                            "{} original scattering types, {} LOD sections, {} material keys and {} selected technique leaves. Tile records and draw readiness are reported separately.",
                            sources.meshes.size(),
                            sections,
                            sources.programs.size(),
                            selected)});
                    if (scatter_references == 1) {
                        terrain_scatter = std::move(sources);
                    }
                    return true;
                }
                if (world_document && appearance && type == "890fe1069a70ca0544d50d0dc9674636" &&
                    signature == "84e1dc48") {
                    return collect_probe_grids(document.ebx, document.body.ref, object, probe_grids, failure);
                }
                if (world_document && appearance && type == "58395353e702ba22326fa35df27bd82a" &&
                    signature == "d2b26259") {
                    diagnostics::Failure issue;
                    if (!enlighten(document, object, issue)) {
                        if (issue.code != "missing_dependency" && issue.code != "unsupported_content") {
                            failure = std::move(issue);
                            return false;
                        }
                        scene.diagnostics.push_back({issue.code, issue.message});
                    }
                    return true;
                }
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
                    if (appearance && options.images && ocean_layout(type, signature)) {
                        diagnostics::Failure issue;
                        if (!ocean(document, object, placement, issue)) {
                            if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                                issue.code != "ambiguous_dependency") {
                                failure = std::move(issue);
                                return false;
                            }
                            scene.diagnostics.push_back({issue.code, issue.message});
                            if (!ocean_issue) {
                                ocean_issue = std::move(issue);
                            }
                        }
                        return true;
                    }
                    if (const auto *layout = reflection_volume_layout(type, signature)) {
                        return reflection_volume_sources(document, object, *layout, placement, failure);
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
                if (type == "f92cc87dc016c8d0df74e4897c796b3f" && signature == "6f076865") {
                    // 27309814 RVA 0B443010、0B74D790。空间实体的 +120 直接引用网格，
                    // +96 的内嵌结构与 +128 的标志目前只核验了构造器 062C27F0 的默认状态。
                    const auto data = document.ebx.bytes.first(document.ebx.data_end);
                    if (!contains(data, object, 144)) {
                        return invalid_content(failure, "Truncated BF spatial mesh component");
                    }
                    EbxArrayExtent first, second;
                    if (!document.ebx.array_extent(object + 96, first, failure) ||
                        !document.ebx.array_extent(object + 104, second, failure)) {
                        return false;
                    }
                    if (first.count || second.count || little<std::uint32_t>(data, object + 112) != 0 ||
                        data[object + 128] != 1) {
                        unhandled_object(document, object);
                        return true;
                    }
                    asset::SceneTransform world;
                    const Document *target;
                    std::size_t model;
                    if (!creation_transform(data, object + 32, placement, world, failure) ||
                        !follow(document, object + 120, target, model, failure)) {
                        return false;
                    }
                    if (!target->ebx.mesh_layout(model)) {
                        unhandled_object(document, object);
                        return true;
                    }
                    return mesh(*target, model, world, failure, std::nullopt, nullptr, material);
                }
                // 只在蓝图参考视图读取原始部件，地图内的破坏状态尚不能从组的存在判定。
                if ((root_asset.type_id == object_blueprint_type || root_asset.type_id == prefab_type) &&
                    matrix_part_group(type, signature)) {
                    asset::SceneTransform world;
                    const Document *target;
                    std::size_t mesh_object;
                    if (!creation_transform(
                            document.ebx.bytes.first(document.ebx.data_end), object + 32, placement, world, failure) ||
                        !follow(document, object + 136, target, mesh_object, failure)) {
                        return false;
                    }
                    return mesh(*target,
                        mesh_object,
                        world,
                        failure,
                        ModelGroupSource{document, object, {}},
                        nullptr,
                        material);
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

            /** @brief 核验 EBX 影片唯一视频轨的时间索引和 VP8 包边界，不把归档帧当作正在播放的画面。 */
            bool display_movie(
                const Document &movie, std::size_t root, DisplayMovie &result, diagnostics::Failure &failure) {
                const auto &ebx = movie.ebx;
                const auto data = ebx.bytes.first(ebx.data_end);
                if (root != ebx.object(0) || ebx.type(root) != "9a45b63e1ef36afcc50c80bff09d6014" ||
                    ebx.signature(root) != "e2093ece" || !contains(data, root, 108)) {
                    return unavailable_content(failure, "BF display movie has an unverified root");
                }
                View track, frames;
                if (!ebx.array(root + 48, 48, track, failure)) {
                    return false;
                }
                if (track.size() != 48 || little<std::uint32_t>(track, 8) != 1) {
                    return unavailable_content(failure, "BF display movie requires one verified video track");
                }
                if (!ebx.array(static_cast<std::size_t>(track.data() - data.data()), 12, frames, failure)) {
                    return false;
                }
                result.asset = movie.body.ref.asset_id;
                result.frames = little<std::uint32_t>(track, 28);
                result.width = little<std::uint32_t>(track, 40);
                result.height = little<std::uint32_t>(track, 32);
                result.duration = std::bit_cast<float>(little<std::uint32_t>(track, 12));
                if (!result.width || !result.height || !result.frames || frames.size() / 12 != result.frames ||
                    !std::isfinite(result.duration) || result.duration <= 0) {
                    return invalid_content(failure, "BF display movie track does not match its index");
                }
                Body stream;
                const auto length = little<std::uint32_t>(data, root + 104);
                if (!content.body(
                        movie.body.ref, chunk_type, hex_bytes(data.subspan(root + 72, 16)), stream, failure, length)) {
                    return false;
                }
                const View bytes = stream.bytes;
                if (bytes.size() != length || length < 4 || little<std::uint32_t>(bytes, 0) != 0xa3df451a) {
                    return invalid_content(failure, "BF display movie has no matching EBML stream");
                }
                result.chunk = stream.ref.asset_id;
                std::size_t end = 0;
                float last = -1;
                for (std::size_t i = 0; i < frames.size(); i += 12) {
                    if (content.stop().stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto time = std::bit_cast<float>(little<std::uint32_t>(frames, i));
                    const auto start = little<std::uint32_t>(frames, i + 4);
                    const auto size = little<std::uint32_t>(frames, i + 8);
                    if (!std::isfinite(time) || time < 0 || time <= last || time >= result.duration || start < end ||
                        size < 3 || !contains(bytes, start, size)) {
                        return invalid_content(failure, "BF display movie has an invalid frame span or timestamp");
                    }
                    const auto packet = bytes.subspan(start, size);
                    if (!(packet[0] & 1)) {
                        if (size < 10 || packet[3] != 0x9d || packet[4] != 1 || packet[5] != 0x2a ||
                            (little<std::uint16_t>(packet, 6) & 0x3fffu) != result.width ||
                            (little<std::uint16_t>(packet, 8) & 0x3fffu) != result.height) {
                            return unavailable_content(
                                failure, "BF display movie does not match its VP8 keyframe layout");
                        }
                        ++result.keyframes;
                    } else if (!i) {
                        return unavailable_content(failure, "BF display movie has no initial keyframe");
                    }
                    end = static_cast<std::size_t>(start) + size;
                    last = time;
                }
                return true;
            }

            /** @brief 解析屏幕根组件的有序容器。静态图像与属性输入分别记录，不预判当前帧的图层显隐。 */
            bool display_layers(const Document &screen,
                std::size_t view,
                View edges,
                std::vector<std::size_t> &movie_layers,
                DisplayConnection &connection,
                diagnostics::Failure &failure) {
                const auto &ebx = screen.ebx;
                const auto data = ebx.bytes.first(ebx.data_end);
                std::size_t canvas = 0;
                if (!ebx.internal(view + 104, canvas, failure)) {
                    return false;
                }
                if (ebx.type(canvas) != "3a342d70195060b86bffc7e83481b5e6" || ebx.signature(canvas) != "b6f8a97a") {
                    return true;
                }
                // 27309814 的三层指针数组。每一级只跟随所属类型的声明，不按对象表顺序推定父节点。
                std::vector<std::size_t> parents{canvas};
                const auto children = [&](std::size_t offset, std::string_view type, std::string_view signature) {
                    std::vector<std::size_t> next;
                    for (const auto parent : parents) {
                        View members;
                        if (!ebx.array(parent + offset, 8, members, failure)) {
                            return false;
                        }
                        for (std::size_t i = 0; i < members.size(); i += 8) {
                            std::size_t child = 0;
                            const auto at = static_cast<std::size_t>(members.data() - data.data()) + i;
                            if (!ebx.internal(at, child, failure)) {
                                return false;
                            }
                            if (offset == 64 && ebx.type(child) == "98bfb1732b03a34b117b07486dcfd9ac" &&
                                ebx.signature(child) == "830d6b2b") {
                                movie_layers.push_back(child);
                            }
                            if (ebx.type(child) == type && ebx.signature(child) == signature) {
                                next.push_back(child);
                            }
                        }
                    }
                    parents = std::move(next);
                    return true;
                };
                if (!children(40, "36328e9eb2d0382a064fa926c08678cc", "74573937") ||
                    !children(64, "7ab9c9421cd2d225db478ed292bfc0d6", "17931355") ||
                    !children(320, "7f5c096930452a2a9d276bb0c7afebf0", "f6ece678")) {
                    return false;
                }
                for (const auto object : parents) {
                    if (!contains(data, object, 376)) {
                        return invalid_content(failure, "BF screen image layer is truncated");
                    }
                    auto &layer = connection.layers.emplace_back();
                    layer.object = object;
                    layer.field_308 = little<std::uint32_t>(data, object + 308);
                    if (little<std::uint64_t>(data, object + 368)) {
                        const Document *texture = nullptr;
                        std::size_t root = 0;
                        if (!follow(screen, object + 368, texture, root, failure)) {
                            return false;
                        }
                        if (root != texture->ebx.object(0)) {
                            return unavailable_content(failure, "BF screen image does not reference a texture root");
                        }
                        Body header;
                        asset::ImageReadOptions image_options;
                        image_options.metadata_only = true;
                        asset::ImageData image;
                        if (!payload_resource(content, texture->body, texture_type, header, failure) ||
                            !texture_image(content, header, image_options, image, failure)) {
                            return false;
                        }
                        layer.image = DisplayDescriptor{header.ref.asset_id, image.width, image.height};
                    }
                    for (std::size_t i = 0; i < edges.size(); i += 32) {
                        const auto destination = static_cast<std::size_t>(edges.data() - data.data()) + i + 8;
                        if (!ebx.registered(ebx.pointers, destination)) {
                            continue;
                        }
                        std::size_t receiver = 0;
                        if (!ebx.internal(destination, receiver, failure)) {
                            return false;
                        }
                        if (receiver == object) {
                            layer.input_keys.push_back(little<std::uint32_t>(edges, i + 16));
                        }
                    }
                }
                return true;
            }

            /** @brief 追踪画布属性到影片的 boxed 外部引用。只处理已核验的两条连接及声明，不按文件名绑定。 */
            bool display_movie_source(const Document &screen,
                std::size_t view,
                DisplayConnection &connection,
                diagnostics::Failure &failure) {
                const auto &ebx = screen.ebx;
                const auto data = ebx.bytes.first(ebx.data_end);
                View edges;
                std::vector<std::size_t> movie_layers;
                if (!ebx.array(view + 48, 32, edges, failure) ||
                    !display_layers(screen, view, edges, movie_layers, connection, failure)) {
                    return false;
                }
                for (std::size_t i = 0; i < edges.size(); i += 32) {
                    if (little<std::uint32_t>(edges, i + 16) != 0x054de877 ||
                        little<std::uint32_t>(edges, i + 20) != 2 ||
                        little<std::uint32_t>(edges, i + 24) != 0xd6452283) {
                        continue;
                    }
                    const auto field = static_cast<std::size_t>(edges.data() - data.data()) + i;
                    std::size_t interface_object = 0, node = 0;
                    if (!ebx.internal(field, interface_object, failure) || !ebx.internal(field + 8, node, failure)) {
                        return false;
                    }
                    if (ebx.type(interface_object) != "d3dfe1f2567bf1e629760bf6658c162e" ||
                        ebx.signature(interface_object) != "e52eb11a" ||
                        ebx.type(node) != "286325e05882fe8ac1d6dee7882820fd" || ebx.signature(node) != "576ff1bd") {
                        continue;
                    }
                    bool movie_layer = false;
                    for (std::size_t k = 0; k < edges.size(); k += 32) {
                        if (little<std::uint32_t>(edges, k + 16) != 0x0c84d03d ||
                            little<std::uint32_t>(edges, k + 20) != 2 ||
                            little<std::uint32_t>(edges, k + 24) != 0xac996e7a) {
                            continue;
                        }
                        const auto link = static_cast<std::size_t>(edges.data() - data.data()) + k;
                        std::size_t origin = 0, layer = 0;
                        if (!ebx.internal(link, origin, failure) || !ebx.internal(link + 8, layer, failure)) {
                            return false;
                        }
                        if (origin == node && std::ranges::find(movie_layers, layer) != movie_layers.end()) {
                            movie_layer = true;
                            break;
                        }
                    }
                    if (!movie_layer) {
                        continue;
                    }
                    View parameters;
                    if (!ebx.array(interface_object + 24, 48, parameters, failure)) {
                        return false;
                    }
                    for (std::size_t j = 0; j < parameters.size(); j += 48) {
                        if (little<std::uint32_t>(parameters, j + 32) != 0xd6452283 ||
                            little<std::uint64_t>(parameters, j) != 0x8a ||
                            little<std::uint64_t>(parameters, j + 16) != 0x8a) {
                            continue;
                        }
                        const auto from = static_cast<std::size_t>(parameters.data() - data.data()) + j + 8;
                        const auto relative = std::bit_cast<std::int64_t>(little<std::uint64_t>(data, from));
                        if (!ebx.registered(ebx.pointers, from) || relative < -static_cast<std::int64_t>(from) ||
                            relative > static_cast<std::int64_t>(data.size() - from)) {
                            return invalid_content(failure, "Invalid BF display movie parameter offset");
                        }
                        const auto target = static_cast<std::size_t>(static_cast<std::int64_t>(from) + relative);
                        bool declared = false;
                        for (std::size_t at = 0; at < ebx.boxes.size(); at += 16) {
                            if (little<std::uint32_t>(ebx.boxes, at) + 32ull == target &&
                                little<std::uint32_t>(ebx.boxes, at + 4) == 1 &&
                                little<std::uint32_t>(ebx.boxes, at + 8) == 0xb064b93b &&
                                little<std::uint32_t>(ebx.boxes, at + 12) == 0xffff0060) {
                                declared = true;
                                break;
                            }
                        }
                        if (!declared || !ebx.registered(ebx.import_offsets, target) || connection.movie) {
                            return unavailable_content(
                                failure, "BF display movie input is ambiguous or has an unverified box");
                        }
                        const Document *movie = nullptr;
                        std::size_t root = 0;
                        if (!follow(screen, target, movie, root, failure) ||
                            !display_movie(*movie, root, connection.movie.emplace(), failure)) {
                            return false;
                        }
                    }
                }
                return true;
            }

            /** @brief 从蓝图内指向同一 Reference 的连接回查 t1 上游。只核对静态关系，不推断运行时更新。 */
            bool screen_connection(const Document &document,
                std::size_t reference,
                std::shared_ptr<const DisplayConnection> &output,
                diagnostics::Failure &failure) {
                const auto &ebx = document.ebx;
                const auto root = ebx.object(0);
                if (ebx.type(root) != "134919fc829d1166507c3345a01b1a05" || ebx.signature(root) != "7d804702") {
                    return true;
                }
                View links;
                if (!ebx.array(root + 32, 24, links, failure)) {
                    return false;
                }
                const auto bytes = ebx.bytes.first(ebx.data_end);
                for (std::size_t n = 0; n < links.size(); n += 24) {
                    if (little<std::uint32_t>(links, n + 16) != 0xe08cd37f) {
                        continue;
                    }
                    const auto at = static_cast<std::size_t>(links.data() - bytes.data()) + n;
                    if (!ebx.registered(ebx.pointers, at) || !ebx.registered(ebx.pointers, at + 8)) {
                        continue;
                    }
                    std::size_t owner = 0, receiver = 0;
                    if (!ebx.internal(at, owner, failure) || !ebx.internal(at + 8, receiver, failure)) {
                        return false;
                    }
                    if (owner != reference || ebx.type(receiver) != "c5bc5726a5c2031444e070aa58c7b72c" ||
                        ebx.signature(receiver) != "d00f2908") {
                        continue;
                    }
                    View fields, edges;
                    if (!ebx.array(receiver + 40, 40, fields, failure) || !ebx.array(root + 48, 32, edges, failure)) {
                        return false;
                    }
                    // 27309814。+16 为参数身份，+32 与中间节点送入接收器的属性键一致。
                    bool matched = false;
                    for (std::size_t i = 0; i < fields.size(); i += 40) {
                        if (little<std::uint32_t>(fields, i) == 42 &&
                            little<std::uint32_t>(fields, i + 32) == 0x5e44051e &&
                            little<std::uint32_t>(fields, i + 36) == 1 &&
                            hex_bytes(fields.subspan(i + 16, 16)) == "050a500555ec3ed23dd584cc0100c072") {
                            matched = true;
                        }
                    }
                    if (!matched) {
                        continue;
                    }
                    const auto upstream =
                        [&](std::size_t destination, std::uint32_t from, std::uint32_t to, std::size_t &source) {
                        for (std::size_t j = 0; j < edges.size(); j += 32) {
                            if (little<std::uint32_t>(edges, j + 16) != from ||
                                little<std::uint32_t>(edges, j + 20) != 2 ||
                                little<std::uint32_t>(edges, j + 24) != to) {
                                continue;
                            }
                            const auto edge = static_cast<std::size_t>(edges.data() - bytes.data()) + j;
                            std::size_t end = 0;
                            if (!ebx.internal(edge + 8, end, failure)) {
                                return false;
                            }
                            if (end == destination) {
                                if (source) {
                                    return unavailable_content(failure, "BF screen property has multiple producers");
                                }
                                if (!ebx.internal(edge, source, failure)) {
                                    return false;
                                }
                            }
                        }
                        return true;
                    };
                    std::size_t relay = 0, producer = 0;
                    if (!upstream(receiver, 0x5e44051e, 0xc236e825, relay)) {
                        return false;
                    }
                    if (!relay || ebx.type(relay) != "8ccad65ead68c8f554724eff02fcbf0d" ||
                        ebx.signature(relay) != "9991ad64") {
                        continue;
                    }
                    if (!upstream(relay, 0x0c46f1f5, 0xe8296891, producer)) {
                        return false;
                    }
                    if (!producer || ebx.type(producer) != "89d6852517dda16e2278eba3a9da5d6d" ||
                        ebx.signature(producer) != "0468753e") {
                        continue;
                    }
                    const Document *screen = nullptr, *texture = nullptr;
                    std::size_t view = 0, target = 0;
                    if (!follow(document, producer + 112, screen, view, failure) ||
                        !follow(document, producer + 288, texture, target, failure)) {
                        return false;
                    }
                    if (output || screen->ebx.type(view) != "b2496c91a46a0bd6d99d4aee39944388" ||
                        screen->ebx.signature(view) != "4262e08b") {
                        return unavailable_content(failure, "BF screen producer is ambiguous or has an unknown layout");
                    }
                    auto connection = std::make_shared<DisplayConnection>();
                    connection->producer_asset = screen->body.ref.asset_id;
                    if (!display_movie_source(*screen, view, *connection, failure) ||
                        !display_descriptor(
                            content, texture->body.ref, texture->ebx, target, connection->target, failure)) {
                        return false;
                    }
                    output = std::move(connection);
                }
                return true;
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
                // 27309814，3a50328..348、3a505b9..5fb：工厂类型 1 先求属性 2d0b4d27。
                // 5648696、5648515 无运行时连接时读 +0xbd，非零直接返回空。
                if (!prefab_reference_geometry && bytes[object + 189] == 1 &&
                    !little<std::uint64_t>(bytes, object + 96) && !creation_mode && creation_filter == 255) {
                    View attachments;
                    if (!ebx.array(object + 104, 8, attachments, failure)) {
                        return false;
                    }
                    // 基类引用在创建前退出，不由 +104 的附加项启用。派生类型仍只处理空列表。
                    if (attachments.empty() || ebx.type(object) == "a9a6a6ad0d73a898e77c534f52b03d78") {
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
                // 独立 ObjectBlueprint 的显式 Reference 也携带 +120 ObjectVariation。
                // 参考姿态仍由模型组提供，空引用不引入额外的实例选择。
                const bool explicit_prefab_variation = root_asset.type_id == prefab_type &&
                    (little<std::uint64_t>(bytes, object + 120) || ebx.registered(ebx.pointers, object + 120) ||
                        ebx.registered(ebx.import_offsets, object + 120));
                std::shared_ptr<const DisplayConnection> connection;
                if (appearance && root_asset.type_id == prefab_type && ebx.signature(object) == "ec6b85c4" &&
                    !screen_connection(document, object, connection, failure)) {
                    return false;
                }
                if (!appearance || (prefab_reference_geometry && !explicit_prefab_variation && !connection) ||
                    target->ebx.type(blueprint) != "105645bf1fdd27373f1752f05b965a84" ||
                    (target->ebx.signature(blueprint) != "c16469d2" &&
                        target->ebx.signature(blueprint) != "39dfe98c")) {
                    return visit(*target, blueprint, world, failure);
                }
                // 第 738 阶段：6b831b88 → 9e113e77 → 68e09280 的直接路径使用此 Reference 的 4b8b8e51。
                PlacementMaterialSource material{document.body.ref, {}, {}};
                material.display_connection = std::move(connection);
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
                    if ((explicit_prefab_variation || !material.display_connection) &&
                        !placement_selector(document, object + 120, material, failure)) {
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

            /** @brief 在世界引用收集结束后按类型 GUID 关联散布网格，避免依赖图层访问次序。
             * @note 0054C916..945 按部件携带索引、48 字节行及 GUID 表。部件声明不能证明触发状态。
             */
            void bind_aftermath_parts() {
                if (scatter_references != 1 || !terrain_scatter) {
                    scene.diagnostics.push_back({"aftermath_binding_unavailable",
                        "Aftermath parts require a unique resolved world scattering database"});
                    return;
                }
                const auto &meshes = terrain_scatter->meshes;
                std::map<std::string_view, std::size_t> types;
                for (std::size_t index = 0; index < meshes.size(); ++index) {
                    auto [it, inserted] = types.emplace(meshes[index].type_guid, index);
                    if (!inserted) {
                        it->second = meshes.size();
                    }
                }
                std::size_t rows = 0;
                std::size_t sections = 0;
                std::set<std::uint64_t> keys;
                std::string bindings;
                for (const auto &[guid, count] : aftermath_counts) {
                    const auto found = types.find(guid);
                    if (found == types.end() || found->second == meshes.size()) {
                        scene.diagnostics.push_back({"aftermath_binding_unavailable",
                            std::format("Aftermath part {} has {} scattering type matches",
                                guid,
                                found == types.end() ? "no" : "multiple")});
                        return;
                    }
                    const auto &mesh = meshes[found->second];
                    rows += count;
                    sections += mesh.sections.size();
                    for (const auto &section : mesh.sections) {
                        if (section.compiled_key) {
                            keys.insert(section.compiled_key);
                        }
                    }
                    bindings += std::format("\n{} -> type {} ({} rows) {}", guid, found->second, count, mesh.path);
                }
                scene.diagnostics.push_back({"aftermath_scatter_bindings",
                    std::format(
                        "{} original Aftermath rows resolve to {} scattering types, {} LOD sections and {} material keys. Source bindings include inactive parts.{}",
                        rows,
                        aftermath_counts.size(),
                        sections,
                        keys.size(),
                        bindings)});
            }

            /** @brief 核对生成组中的 Aftermath 实体及部件表，按实际引用行累计类型。 */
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
                std::size_t initial_entities = 0, initial_rows = 0, initial_batches = 0;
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
                    const auto part_count = parts.indices.size() / 4;
                    rows += part_count;
                    // 0054EF63..7D 将 +64 传给 0054ED50。无部件时直接返回，零值只释放已有句柄。
                    // 0054C718、0054C8FE..912 每个实体分别按 512 行分批，不能跨实体合并。
                    if (part_count && data[entity + 64] != 0) {
                        ++initial_entities;
                        initial_rows += part_count;
                        initial_batches += 1 + (part_count - 1) / 512;
                    }
                    for (std::size_t pos = 0; pos < parts.indices.size(); pos += 4) {
                        const auto index = little<std::uint32_t>(parts.indices, pos);
                        const auto guid = hex_bytes(parts.guids.subspan(std::size_t{index} * 16, 16));
                        part_guids.insert(guid);
                        if (world_document && appearance) {
                            ++aftermath_counts[guid];
                        }
                    }
                }
                scene.diagnostics.push_back({"aftermath_sources",
                    std::format(
                        "Original Aftermath group: {} entity bindings, {} nonempty assets, {} part rows and {} indexed GUIDs",
                        entities.size(),
                        nonempty,
                        rows,
                        part_guids.size())});
                scene.diagnostics.push_back({"aftermath_initial_state",
                    std::format(
                        "{} nonempty Aftermath entities request initial registration, {} rows in {} batches. Subsequent trigger events are not evaluated.",
                        initial_entities,
                        initial_rows,
                        initial_batches)});
                if (initial_rows) {
                    scene.diagnostics.push_back({"aftermath_drawing_unavailable",
                        "Initially enabled Aftermath instances require scattering draw preparation"});
                    return unresolved();
                }
                return true;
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

            /** @brief 读取唯一灯具着色组件的静态属性。动态动画、玩法连接与灯体的光度换算不在此处求值。 */
            bool fixture_emission(const Ebx &ebx,
                std::size_t group,
                std::optional<FixtureEmission> &output,
                diagnostics::Failure &failure) {
                const bool plain_group =
                    ebx.type(group) == "a3c876cf7e91afd0d672c107f29e9340" && ebx.signature(group) == "8d93367f";
                View components;
                if (!ebx.array(group + 96, 8, components, failure)) {
                    return false;
                }
                const auto bytes = ebx.bytes.first(ebx.data_end);
                for (std::size_t offset = 0; offset < components.size(); offset += 8) {
                    const auto at = components.data() - ebx.bytes.data() + offset;
                    if (ebx.registered(ebx.import_offsets, at)) {
                        if (plain_group) {
                            return true;
                        }
                        continue;
                    }
                    if (!little<std::uint64_t>(components, offset)) {
                        continue;
                    }
                    std::size_t child;
                    if (!ebx.internal(at, child, failure)) {
                        return false;
                    }
                    if (ebx.type(child) != "850c92e317a1a06eeb7ef0261ed44c5c") {
                        continue;
                    }
                    if (plain_group || output || ebx.signature(child) != "4ddcae27") {
                        output.reset();
                        return true;
                    }
                    if (!contains(bytes, child, 152)) {
                        return invalid_content(failure, "BF light fixture shader component exceeds its source");
                    }
                    // 27309814：b4caa88、b8027d0，4089951..4089a69 的属性缺省地址和 408a48e..408a501。
                    const auto real = [&](std::size_t field) {
                        return std::bit_cast<float>(little<std::uint32_t>(bytes, child + field));
                    };
                    const std::array values{real(112), real(116), real(120), real(128) * real(140)};
                    if (!std::ranges::all_of(values, [](float value) {
                        return std::isfinite(value);
                    })) {
                        return invalid_content(failure, "BF light fixture color or intensity is not finite");
                    }
                    output = FixtureEmission{std::bit_cast<std::array<std::uint8_t, 16>>(values)};
                }
                // 50c0898..50c095d 枚举默认提供方，4085660..40856a9 写入零向量。
                // 缺失引用、未识别的实体和灯具组件缺失都不能推导出此默认值。
                if (plain_group) {
                    output = FixtureEmission{{}, true};
                }
                return true;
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
                std::optional<FixtureEmission> emission;
                if (appearance && verified_group && !fixture_emission(document.ebx, object, emission, failure)) {
                    return false;
                }
                if ((prefab_reference_geometry && verified_group) || material) {
                    const Document *target;
                    std::size_t mesh_object;
                    const auto frames = prefab_reference_geometry
                        ? std::optional{ModelGroupSource{document, object, emission}}
                        : std::nullopt;
                    if (material) {
                        material->emission = emission;
                    }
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
                if (ebx.type(root) != "eb8a8ed2b9016705dd720bed201f5a9a" ||
                    ebx.signature(root) != ModelDefinitionLayout::signature) {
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
                    if (ebx.type(slot) != "254683b22805a2cacf746081516fe298" ||
                        ebx.signature(slot) != ModelDefinitionLayout::slot_signature) {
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
                    if (!ebx.array(slot + ModelDefinitionLayout::variants, 8, variants, failure)) {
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
                    if (!ebx.string(*parent_variant + ModelDefinitionLayout::third_person, uri, failure)) {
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
                if (!ebx.array(variant + ModelDefinitionLayout::conditions, 16, conditions, failure) ||
                    !ebx.string(variant + ModelDefinitionLayout::third_person, uri, failure)) {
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
                        definition.signature(slot) != ModelDefinitionLayout::slot_signature) {
                        continue;
                    }
                    View variants;
                    if (!definition.array(slot + ModelDefinitionLayout::variants, 8, variants, failure)) {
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
                            definition.signature(variant) != ModelDefinitionLayout::variant_signature ||
                            !definition.registered(
                                definition.import_offsets, variant + ModelDefinitionLayout::unlock)) {
                            continue;
                        }
                        View ids;
                        if (!definition.external(variant + ModelDefinitionLayout::unlock, ids, failure)) {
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
                    definition->ebx.signature(root) != ModelDefinitionLayout::signature) {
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
                    if (ebx.type(slot) != "254683b22805a2cacf746081516fe298" ||
                        ebx.signature(slot) != ModelDefinitionLayout::slot_signature) {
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
                    if ((!context_choices.empty() || body || selected) &&
                        !ebx.array(slot + ModelDefinitionLayout::variants, 8, variants, failure)) {
                        return false;
                    }
                    if (!body && !selected && !context_choices.empty()) {
                        for (std::size_t ordinal = 0; ordinal < variants.size() / 8; ++ordinal) {
                            std::size_t variant;
                            if (!ebx.internal(variants.data() - ebx.bytes.data() + ordinal * 8, variant, failure)) {
                                return false;
                            }
                            if (ebx.type(variant) != "7d2e4292526e581b2a516899eb9e8a52" ||
                                ebx.signature(variant) != ModelDefinitionLayout::variant_signature ||
                                !ebx.registered(ebx.import_offsets, variant + ModelDefinitionLayout::unlock)) {
                                continue;
                            }
                            View ids;
                            if (!ebx.external(variant + ModelDefinitionLayout::unlock, ids, failure)) {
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
                        ebx.signature(variant) != ModelDefinitionLayout::variant_signature) {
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
                    if (!ebx.registered(ebx.import_offsets, variant + ModelDefinitionLayout::unlock)) {
                        continue;
                    }
                    View ids;
                    if (!ebx.external(variant + ModelDefinitionLayout::unlock, ids, failure)) {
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
                        if (!ebx.array(slot.object + ModelDefinitionLayout::variants, 8, variants, failure)) {
                            return false;
                        }
                        std::optional<std::size_t> related;
                        for (std::size_t index = 0; index < variants.size() / 8; ++index) {
                            std::size_t variant;
                            if (!ebx.internal(variants.data() - ebx.bytes.data() + index * 8, variant, failure)) {
                                return false;
                            }
                            if (ebx.type(variant) != "7d2e4292526e581b2a516899eb9e8a52" ||
                                ebx.signature(variant) != ModelDefinitionLayout::variant_signature ||
                                !ebx.registered(ebx.import_offsets, variant + ModelDefinitionLayout::unlock)) {
                                continue;
                            }
                            View candidate;
                            if (!ebx.external(variant + ModelDefinitionLayout::unlock, candidate, failure)) {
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
                        if (!follow(*definition,
                                choice.source_variant + ModelDefinitionLayout::unlock,
                                source,
                                unlock,
                                failure)) {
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
                    ebx.signature(definition_root) != ModelDefinitionLayout::signature) {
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
                    if (ebx.type(slot) != "254683b22805a2cacf746081516fe298" ||
                        ebx.signature(slot) != ModelDefinitionLayout::slot_signature) {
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
                        !ebx.array(slot + ModelDefinitionLayout::variants, 8, variants, failure)) {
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
                            if (!ebx.registered(ebx.import_offsets, variant + ModelDefinitionLayout::unlock)) {
                                continue;
                            }
                            View ids;
                            if (!ebx.external(variant + ModelDefinitionLayout::unlock, ids, failure)) {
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
                        ebx.signature(variant) != ModelDefinitionLayout::variant_signature) {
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

            /** @brief 按 27309814 面部图求值单帧 PA2 和 LookAt 的眼球分支，输出 Core 所读的 C[103..106]。 */
            static bool face_eye_target(const FaceEyeBinding &binding,
                const std::array<float, 14> &input,
                std::array<float, 4> &channels,
                diagnostics::Failure &failure) {
                const auto saturate = [](float x) {
                    return std::clamp(x, 0.f, 1.f);
                };
                // 03B64BA7..03B64CDF。仅原始眼部通道夹紧混合量，位置按未夹紧的 PA2Blend 插值。
                const float blend = input[13];
                const float raw = 1.f - saturate(blend);
                const auto translate = [&](unsigned axis) {
                    const float value = input[4 + axis];
                    return (value - blend * value) + (100.f * input[10 + axis]) * blend;
                };
                const float x = translate(0), y = translate(1) + 20.f, z = translate(2);
                const float half = (input[9] - input[8]) * saturate(input[7]) * 0.5f;
                const float planar = std::sqrt(y * y + x * x);
                const float left = z - half, right = z + half;
                const float left_length = std::sqrt(planar * planar + left * left);
                const float right_length = std::sqrt(planar * planar + right * right);
                if (!(planar > 0.f) || !std::isfinite(left_length) || !std::isfinite(right_length) ||
                    !(left_length > 0.f && right_length > 0.f)) {
                    return unavailable_content(failure, "Degenerate Frostbite eye target direction");
                }
                // 03B5D538、D6B8、D82F、D991。两眼共用平面的 X 轴夹角，分别计算会聚后的 Z 轴夹角。
                const auto angle = [](float dot) {
                    return std::acos(std::clamp(dot, -1.f, 1.f)) * 57.29578018f;
                };
                const float vertical = angle(x / planar);
                const float l = angle(left / left_length), r = angle(right / right_length);
                const auto &limit = binding.degrees;
                const auto weight = [&](float value, float span) {
                    return std::abs(span) > 0.0000152587890625f ? saturate(value / span) : 0.f;
                };
                // 03B5D270 先以角度构造区间，再对端点求差。保留左右眼不同的端点和加减顺序。
                const auto interval = [&](float value, float end) {
                    return weight(value - 90.f, end - 90.f);
                };
                const float first = weight(l - (90.f - limit[0]), limit[0]) - 1.f;
                channels = {input[1] * raw - (interval(l, 90.f - limit[2]) + first),
                    weight(vertical - 90.f, limit[4]) + (input[2] * raw - weight(vertical - 90.f, limit[6])),
                    (interval(r, 90.f - limit[3]) - interval(r, 90.f - limit[1])) + input[0] * raw,
                    (weight(vertical - 90.f, limit[5]) - interval(vertical, 90.f + limit[7])) + input[3] * raw};
                for (auto &value : channels) {
                    value = std::clamp(value, -1.f, 1.f);
                }
                return true;
            }

            /** @brief 27309814 的 BFFaceRigEyeLimits、PA2、LookAt 与 Core 从同一资源目录取得。
             * @note 仅验证两个已跟读的表达式排列及其连接。实际求值另需当帧输入。
             */
            static bool face_program(View program, bool high_definition) {
                if (!contains(program, 0, 448)) {
                    return false;
                }
                const auto words = little<std::uint32_t>(program, 44);
                const auto count = little<std::uint16_t>(program, 60);
                const auto table = 448 + std::size_t{words} * 4;
                if (words != (high_definition ? 399u : 370u) || count != (high_definition ? 28 : 25) ||
                    !contains(program, table, count * 8)) {
                    return false;
                }
                constexpr std::array standard{0x2993fe01u, 0x60f73d29u, 0xfd1082d3u, 0x1e04cfd3u};
                constexpr std::array high{0x2993fe01u, 0xc7756141u, 0xa48540fdu, 0x4557f480u};
                constexpr std::array offsets{496u, 672u, 708u, 744u};
                const auto &operations = high_definition ? high : standard;
                for (std::size_t i = 0; i < operations.size(); ++i) {
                    const auto at = table + (8 + i) * 8;
                    if (little<std::uint32_t>(program, at) != operations[i] ||
                        little<std::uint32_t>(program, at + 4) != offsets[i]) {
                        return false;
                    }
                }
                const auto slot = [&](std::size_t at, std::uint32_t value) {
                    return little<std::uint32_t>(program, at) == 2 && little<std::uint32_t>(program, at + 4) == value;
                };
                // PoseBlend、WritePoseA 和前两次 writesqt 必须依次接到左右眼。
                const auto blend = high_definition ? 1456u : 1384u;
                const auto first_write = high_definition ? 1676u : 1560u;
                const auto result = high_definition ? 848u : 816u;
                const auto operation = [&](unsigned index, unsigned key, unsigned offset) {
                    const auto entry = table + 8 * index;
                    return little<std::uint32_t>(program, entry) == key &&
                        little<std::uint32_t>(program, entry + 4) == offset - 448;
                };
                if (!operation(high_definition ? 16 : 14, 0xcbc25519u, blend) ||
                    !operation(high_definition ? 17 : 15, 0x37ccaaa7u, blend + 44) ||
                    !slot(blend + 20, high_definition ? 784 : 768) || !slot(blend + 36, result) ||
                    !slot(blend + 56, result) || !slot(blend + 80, 0)) {
                    return false;
                }
                for (unsigned side = 0; side < 2; ++side) {
                    const auto at = first_write + 52 * side;
                    if (!operation((high_definition ? 21 : 18) + side, 0x3de3a61bu, at) || !slot(at + 12, side * 48) ||
                        !slot(at + 20, side * 48 + 16) || !slot(at + 28, side * 48 + 32)) {
                        return false;
                    }
                }
                return slot(1020, 688) && slot(1132, 656) && slot(1140, 688) && slot(1148, 704) && slot(1168, 704) &&
                    slot(1176, 688) && slot(1184, 720) && slot(1204, 720);
            }

            /** @brief 读取角色包的面部图和姿态集覆盖，核对图输入与同包眼球部件的绑定。 */
            /// @brief 由网格计算图的 LOD0 图层键选择包内主 PSD，关联部件独立的顶点重排表。
            bool face_deformation(const Document &bundle,
                const ModelBundlePart &part,
                const Document &mesh,
                std::size_t object,
                const EyeSurfaceWeights &weights,
                std::vector<asset::Vec3> &offsets,
                diagnostics::Failure &failure) {
                View sources;
                if (!bundle.ebx.array(part.deformations_field, 16, sources, failure)) {
                    return false;
                }
                if (sources.empty()) {
                    return true;
                }
                const Document *graph, *node, *layers, *psd;
                std::size_t root, op, layout, asset;
                View operators, levels, ids;
                if (mesh.ebx.signature(object) != "2f99af0c") {
                    return unavailable_content(failure, "Unverified Frostbite facial deformation mesh");
                }
                if (!follow(mesh, object + 40, graph, root, failure)) {
                    return false;
                }
                if (graph->ebx.signature(root) != "45f5f9da" ||
                    graph->ebx.type(root) != "22f7ac6ff0a330a1bccdaccc45cdc0ca") {
                    return unavailable_content(failure, "Unverified Frostbite facial GPU graph");
                }
                if (!graph->ebx.array(root + 40, 8, operators, failure)) {
                    return false;
                }
                if (operators.empty()) {
                    return unavailable_content(failure, "Missing Frostbite facial GPU operators");
                }
                if (!follow(*graph, operators.data() - graph->ebx.bytes.data(), node, op, failure)) {
                    return false;
                }
                if (node->ebx.signature(op) != "1c65edf7" || node->ebx.type(op) != "edf7a4e4a2da1e122a98dda88d437157") {
                    return unavailable_content(failure, "Unverified Frostbite facial PSD operator");
                }
                if (!node->ebx.array(op + 40, 24, levels, failure)) {
                    return false;
                }
                if (levels.empty() || little<std::uint64_t>(levels, 16) != 0) {
                    return unavailable_content(failure, "Missing Frostbite PSD LOD0 binding");
                }
                const auto level = levels.data() - node->ebx.bytes.data();
                if (!follow(*node, level + 8, layers, layout, failure)) {
                    return false;
                }
                if (layers->ebx.signature(layout) != "c2299148" ||
                    layers->ebx.type(layout) != "e4816a7786fa6d1939f5a112994bb8c1") {
                    return unavailable_content(failure, "Unverified Frostbite PSD layer table");
                }
                if (!layers->ebx.array(layout + 32, 4, ids, failure)) {
                    return false;
                }
                if (ids.size() != 8) {
                    return unavailable_content(failure, "Unverified Frostbite primary and secondary PSD layers");
                }
                std::optional<std::size_t> primary;
                for (std::size_t i = 0; i < sources.size(); i += 16) {
                    const auto field = sources.data() - bundle.ebx.bytes.data() + i;
                    std::string_view name;
                    if (!bundle.ebx.string(field + 8, name, failure)) {
                        return false;
                    }
                    std::uint32_t hash = 5381;
                    for (unsigned char c : name) {
                        hash = hash * 33u ^ c;
                    }
                    if (hash == little<std::uint32_t>(ids, 0)) {
                        if (primary) {
                            return unavailable_content(failure, "Ambiguous Frostbite primary PSD layer");
                        }
                        primary = field;
                    }
                }
                if (!primary) {
                    return unavailable_content(failure, "Missing Frostbite primary PSD layer");
                }
                if (!follow(bundle, *primary, psd, asset, failure)) {
                    return false;
                }
                if (psd->ebx.signature(asset) != "fc87443b" ||
                    psd->ebx.type(asset) != "8bc2bd569738415e319050994bc60bc7") {
                    return unavailable_content(failure, "Unverified Frostbite PSD channel table");
                }
                std::string key, map_key;
                Body data, map;
                if (!psd->ebx.resource(asset + 32, key, failure) || !node->ebx.resource(level, map_key, failure) ||
                    !content.body(psd->body.ref, "native:frostbite:res:3b9d1688", key, data, failure) ||
                    !content.body(node->body.ref, "native:frostbite:res:1fc2a95b", map_key, map, failure) ||
                    !eye_surface_offsets(psd->ebx, asset, data.bytes, map.bytes, weights, offsets, failure)) {
                    return false;
                }
                scene.diagnostics.push_back({"character_eye_surface",
                    std::format(
                        "Member {} part {} uses primary PSD {} and mapping {} for {} LOD0 positions. Single-axis and paired eye corrections applied. Secondary shapes are unresolved.",
                        part.member,
                        part.part,
                        key,
                        map_key,
                        offsets.size())});
                return true;
            }

            bool face_binding(const Document &bundle,
                std::size_t controller,
                std::span<const ModelBundlePart> parts,
                FaceEyeBinding &eyes,
                diagnostics::Failure &failure) {
                const auto &ebx = bundle.ebx;
                View expressions, bindings, overrides;
                if (!ebx.array(controller + 32, 32, expressions, failure) ||
                    !ebx.array(controller + 40, 40, bindings, failure) ||
                    !ebx.array(controller + 64, 8, overrides, failure)) {
                    return false;
                }
                const bool high = bindings.size() == 5 * 40;
                if (expressions.size() != 32 || overrides.size() != 8 || (!high && bindings.size() != 4 * 40)) {
                    return unavailable_content(failure, "Unverified Frostbite face expression or pose set layout");
                }
                const Document *graph, *poses, *base;
                std::size_t root, set, rest;
                if (!follow(bundle, expressions.data() - ebx.bytes.data() + 16, graph, root, failure) ||
                    !follow(bundle, overrides.data() - ebx.bytes.data(), poses, set, failure)) {
                    return false;
                }
                const auto &expression = graph->ebx;
                if (expression.type(root) != "73d6d39e6e7e4d16f3f0e3b9fa411873" ||
                    expression.signature(root) != "2318d525" ||
                    poses->ebx.type(set) != "5dd4fa327933656b95c2d1ea80a8b79b" ||
                    poses->ebx.signature(set) != "40f2f3ed") {
                    return unavailable_content(failure, "Unverified Frostbite face graph or pose set type");
                }
                std::size_t node;
                View definitions;
                if (!expression.internal(root + 120, node, failure) ||
                    !expression.array(root + 256, 8, definitions, failure) ||
                    !follow(*poses, set + 40, base, rest, failure)) {
                    return false;
                }
                if (expression.type(node) != "68831f9ddd8458b473e7845f1473b61c" ||
                    expression.signature(node) != "48dfaad9" || definitions.size() / 8 != bindings.size() / 40 ||
                    base->ebx.type(rest) != "5af2287be3d4723409b32fda31419c33" ||
                    base->ebx.signature(rest) != "07f15adc") {
                    return unavailable_content(failure, "Unverified Frostbite face program, channels or base pose");
                }
                constexpr std::array channel_counts{108u, 29u, 484u, 156u, 40u};
                for (std::size_t i = 0; i < bindings.size() / 40; ++i) {
                    View keys;
                    if (!ebx.array(bindings.data() - ebx.bytes.data() + i * 40 + 24, 8, keys, failure)) {
                        return false;
                    }
                    if (keys.size() / 8 != channel_counts[!high && i == 3 ? 4 : i]) {
                        return unavailable_content(failure, "Frostbite face channel count differs from the graph");
                    }
                }
                std::string key;
                Body program;
                if (!expression.resource(node + 88, key, failure) ||
                    !content.body(graph->body.ref, "native:frostbite:res:7dd4cc89", key, program, failure)) {
                    return false;
                }
                if (!face_program(program.bytes, high)) {
                    return unavailable_content(failure, "Frostbite face eye operator chain is unverified");
                }
                if (!face_eye_binding(poses->ebx, set, base->ebx, rest, ebx, parts, eyes, failure)) {
                    return false;
                }
                eyes.high_definition = high;
                scene.diagnostics.push_back({"character_eye_binding",
                    std::format("Face graph {} ({}) binds pose set {} to part {} joints {} and {}. "
                                "Signed single-axis pose angles in degrees (61..64, left/right): {:.2f}/{:.2f}, "
                                "{:.2f}/{:.2f}, {:.2f}/{:.2f}, {:.2f}/{:.2f}. No live animation stream.",
                        key,
                        high ? "high definition" : "standard",
                        hex_bytes(poses->ebx.file_guid),
                        eyes.part,
                        eyes.joints[0],
                        eyes.joints[1],
                        eyes.degrees[0],
                        eyes.degrees[1],
                        eyes.degrees[2],
                        eyes.degrees[3],
                        eyes.degrees[4],
                        eyes.degrees[5],
                        eyes.degrees[6],
                        eyes.degrees[7])});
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
                if (ebx.type(variant) != "7d2e4292526e581b2a516899eb9e8a52" ||
                    ebx.signature(variant) != ModelDefinitionLayout::variant_signature) {
                    return unavailable_content(failure, "Frostbite model reference variant has an unverified layout");
                }
                View matrices, selection;
                std::string_view uri;
                const auto source = ebx.bytes.first(ebx.data_end);
                const auto third_person_field = variant + ModelDefinitionLayout::third_person;
                if (!contains(source, third_person_field, 8)) {
                    return invalid_content(failure, "Frostbite model variant URI field exceeds its source object");
                }
                if (!character_reference && !little<std::uint32_t>(source, third_person_field)) {
                    return true;
                }
                const auto uri_field =
                    character_reference ? variant + ModelDefinitionLayout::high_definition : third_person_field;
                if (!ebx.array(variant + ModelDefinitionLayout::conditions, 16, selection, failure) ||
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
                std::optional<FaceEyeBinding> eye_binding;
                MeshReferenceTransforms eye_motion;
                EyeSurfaceWeights eye_weights{};
                auto eye_channels = options.character_eye_channels;
                for (const auto &part : parts) {
                    if (!little<std::uint64_t>(bytes, part.mesh_field)) {
                        continue;
                    }
                    if (character_reference && bundle.ebx.registered(bundle.ebx.pointers, part.controller_field) &&
                        little<std::uint64_t>(bytes, part.controller_field)) {
                        std::size_t controller;
                        if (!bundle.ebx.internal(part.controller_field, controller, failure)) {
                            return false;
                        }
                        if (bundle.ebx.type(controller) == "7010b74ea853f4561754c082baee1c88" &&
                            bundle.ebx.signature(controller) == "7085164f") {
                            diagnostics::Failure issue;
                            FaceEyeBinding binding;
                            if (face_binding(bundle, controller, parts, binding, issue)) {
                                if (eye_channels || options.character_eye_target) {
                                    if (eye_binding || eye_motion_applied) {
                                        return unavailable_content(
                                            failure, "Ambiguous Frostbite character eye controller");
                                    }
                                    if (options.character_eye_target) {
                                        if (!face_eye_target(binding,
                                                *options.character_eye_target,
                                                eye_channels.emplace(),
                                                failure)) {
                                            return false;
                                        }
                                        scene.diagnostics.push_back({"character_eye_target",
                                            "Evaluated PA2 and LookAt eye channels from explicit frame inputs."});
                                    }
                                    if (!face_eye_motion(binding, *eye_channels, eye_motion, eye_weights, failure)) {
                                        return false;
                                    }
                                }
                                eye_binding = binding;
                            } else {
                                if (eye_channels || options.character_eye_target) {
                                    failure = std::move(issue);
                                    return false;
                                }
                                if (issue.code != "missing_dependency" && issue.code != "ambiguous_dependency" &&
                                    issue.code != "unsupported_content") {
                                    failure = std::move(issue);
                                    return false;
                                }
                                scene.diagnostics.push_back(
                                    {"character_eye_binding_unresolved", std::move(issue.message)});
                            }
                        }
                    }
                }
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
                    const bool eye_part =
                        eye_binding && part.member == eye_binding->member && part.part == eye_binding->part;
                    const bool eyes = eye_part && eye_channels.has_value();
                    const bool native_eyes = eye_part && eye_binding->high_definition;
                    if (eyes) {
                        local_motion = &eye_motion;
                    }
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
                                eyes               ? 1
                                    : local_motion ? wheel_pose->cache_id
                                                   : 0,
                                native_eyes ? std::span<const std::uint32_t>(eye_binding->joints)
                                            : std::span<const std::uint32_t>{})) {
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
                        !follow(bundle, part.mesh_field, target, mesh_object, failure)) {
                        return false;
                    }
                    std::vector<asset::Vec3> offsets;
                    if (eye_channels && eye_binding && eye_binding->high_definition && !eye_part &&
                        part.member == eye_binding->member &&
                        !face_deformation(bundle, part, *target, mesh_object, eye_weights, offsets, failure)) {
                        return false;
                    }
                    if (!mesh(*target,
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
                            track_phase,
                            offsets,
                            offsets.empty() ? 0 : part.deformations_field)) {
                        return false;
                    }
                    if (eyes) {
                        if (!reference_bind ||
                            !reference_bind->palette.contains(static_cast<std::uint16_t>(eye_binding->joints[0])) ||
                            !reference_bind->palette.contains(static_cast<std::uint16_t>(eye_binding->joints[1]))) {
                            return unavailable_content(failure, "Frostbite eye motion has no verified bind palette");
                        }
                        eye_motion_applied = true;
                        const auto &channels = *eye_channels;
                        scene.diagnostics.push_back({"character_eye_channels",
                            std::format(
                                "Explicit face channels 103..106 [{}, {}, {}, {}] applied to member {} part {}.",
                                channels[0],
                                channels[1],
                                channels[2],
                                channels[3],
                                part.member,
                                part.part)});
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
                std::size_t motion_id,
                std::span<const std::uint32_t> eye_joints) {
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
                    if (!skeleton_bind_pose(skeleton.ebx,
                            object,
                            overrides,
                            frames,
                            failure,
                            content.stop(),
                            local_motion,
                            eye_joints)) {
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
                // 27309814 03D79237..3E 复制 +144 引用，与 +152 的编译材质键分开保留。
                if (little<std::uint64_t>(bytes, object + 144) & 1u) {
                    View pair;
                    if (!target->ebx.external(object + 144, pair, failure)) {
                        return false;
                    }
                    std::ranges::copy(pair, value.height_decal.begin());
                }
                // 03D7903A..03D7927E 读取尺寸、缩放、幅值及扰动。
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

            /** @brief 在当前世界直接成员内核验水层归属和地形引用，独立图层只接受同一 TOC 的唯一世界。 */
            bool ocean_terrain(const Document &root, Body &streaming, diagnostics::Failure &failure) {
                Document parent;
                std::string layer_uri;
                if (!world_document) {
                    if (root.body.ref.type_id != layer_type) {
                        return unavailable_content(failure, "BF ocean has no enclosing world");
                    }
                    if (!content.layer_world(root.body.ref, parent.body, layer_uri, failure) ||
                        !parse(parent, failure)) {
                        return false;
                    }
                }
                const Document &world = world_document ? *world_document : parent;
                const auto &ebx = world.ebx;
                if (ebx.objects.empty() || ebx.type(ebx.object(0)) != "f41c06cbfa33d81c914158775a0185ef" ||
                    ebx.signature(ebx.object(0)) != "0d03ab37") {
                    return unavailable_content(failure, "BF ocean world layout is unverified");
                }
                View members;
                if (!ebx.array(ebx.object(0) + 80, 8, members, failure)) {
                    return false;
                }
                unsigned matches = 0;
                const Document *owner = nullptr;
                std::size_t entity = 0;
                for (std::size_t i = 0; i < members.size(); i += 8) {
                    if (!little<std::uint64_t>(members, i)) {
                        continue;
                    }
                    const Document *dep;
                    std::size_t item;
                    if (!follow(world, members.data() - ebx.bytes.data() + i, dep, item, failure)) {
                        return false;
                    }
                    const auto type = dep->ebx.type(item);
                    if (type == "75117daba2cf374e753d99e8ba3e9402" && dep->ebx.signature(item) == "80bd7f8e") {
                        if (owner) {
                            return unavailable_content(failure, "BF ocean world contains multiple terrain entities");
                        }
                        owner = dep;
                        entity = item;
                    } else if (!world_document && type == "b003a35396666555b2743a25591f19b5" &&
                        dep->ebx.signature(item) == "8ada28b1") {
                        std::string_view uri;
                        if (!dep->ebx.string(item + 200, uri, failure)) {
                            return false;
                        }
                        if (ascii_equal(uri, layer_uri)) {
                            asset::SceneTransform local;
                            if (!transform(dep->ebx.bytes.first(dep->ebx.data_end), item + 32, local, failure)) {
                                return false;
                            }
                            if (local != identity) {
                                return unavailable_content(
                                    failure, "BF ocean layer uses a nonidentity world placement");
                            }
                            ++matches;
                        }
                    }
                }
                if (!owner || (!world_document && matches != 1)) {
                    return unavailable_content(
                        failure, "BF ocean has no unique direct world layer and terrain reference");
                }
                asset::SceneTransform local;
                if (!transform(owner->ebx.bytes.first(owner->ebx.data_end), entity + 32, local, failure)) {
                    return false;
                }
                if (local != identity) {
                    return unavailable_content(failure, "BF ocean terrain requires identity placement");
                }
                const Document *data;
                std::size_t object;
                return follow(*owner, entity + 144, data, object, failure) &&
                    terrain_stream(*data, object, streaming, failure);
            }

            /// @brief 沿 TerrainData 的原始资产引用解析流送树。
            bool terrain_stream(
                const Document &document, std::size_t data, Body &streaming, diagnostics::Failure &failure) {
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
                if (!asset_document->ebx.resource(terrain_asset + 48, key, failure) ||
                    !content.body(asset_document->body.ref, terrain_streaming_type, key, streaming, failure)) {
                    return false;
                }
                return true;
            }

            /** @brief 在地图或独立地形文档中展开同一 TerrainData 源。 */
            bool terrain_data(const Document &document,
                std::size_t data,
                const asset::SceneTransform &placement,
                diagnostics::Failure &failure,
                TerrainDecalSource *decals = nullptr) {
                Body streaming;
                if (!terrain_stream(document, data, streaming, failure)) {
                    return false;
                }
                std::string key;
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
                    scatter_references == 1 && terrain_scatter ? &*terrain_scatter : nullptr,
                    deferred_terrain.size() == 1,
                    options.terrain_focus_xz,
                    placement,
                    partition,
                    scene,
                    appearance,
                    failure);
            }

            /** @brief 只接收静态组条目直接指向且引用同一 Mesh 的灯具着色组件。 */
            bool grouped_fixture(const Document &document,
                std::size_t entry,
                std::optional<FixtureEmission> &emission,
                diagnostics::Failure &failure) {
                const auto &owner = document.ebx;
                if (!owner.registered(owner.import_offsets, entry + 112) ||
                    !owner.registered(owner.import_offsets, entry + 160)) {
                    return true;
                }
                const Document *target;
                std::size_t group_object;
                if (!follow(document, entry + 112, target, group_object, failure)) {
                    if (failure.code != "missing_dependency" && failure.code != "ambiguous_dependency" &&
                        failure.code != "unsupported_content") {
                        return false;
                    }
                    failure = {};
                    return true;
                }
                // 27309814，8d440585 的 224 字节条目 +112 直接指向导出对象，+160 为实际网格。
                const auto &ebx = target->ebx;
                const bool plain_group = ebx.type(group_object) == "a3c876cf7e91afd0d672c107f29e9340" &&
                    ebx.signature(group_object) == "8d93367f";
                const bool light_fixture = ebx.type(group_object) == "23e792ac88cbc6d8945803251fefd759" &&
                    ebx.signature(group_object) == "70a45753";
                if ((!plain_group && !light_fixture) || !ebx.registered(ebx.import_offsets, group_object + 192)) {
                    return true;
                }
                View placed, linked;
                if (!owner.external(entry + 160, placed, failure) ||
                    !ebx.external(group_object + 192, linked, failure)) {
                    return false;
                }
                if (!std::ranges::equal(placed, linked)) {
                    return true;
                }
                return fixture_emission(ebx, group_object, emission, failure);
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
                    std::optional<FixtureEmission> emission;
                    if (appearance && !grouped_fixture(document, at, emission, failure)) {
                        return false;
                    }
                    const bool track_enlighten = world_document && appearance && target != &document && model >= 16;
                    // 27309814，b499ac0 的 ccc36c62 由 81a08c0..81a08fa 解释。
                    // 仅记录原始值。5f3e540 还需实例覆盖，不能凭非零 UV 推定静态光照。
                    const auto mesh_type = track_enlighten && target->ebx.mesh_layout(model) &&
                            contains(target->ebx.bytes.first(target->ebx.data_end), model, 156)
                        ? little<std::uint32_t>(target->ebx.bytes, model + 152)
                        : ~0u;
                    for (std::size_t matrix = 0; matrix < matrices.size(); matrix += 64) {
                        asset::SceneTransform local;
                        PlacementMaterialSource source{document.body.ref, {}, {}};
                        source.emission = emission;
                        if (appearance && !static_selector(document, variants, matrix / 64, source, failure)) {
                            return false;
                        }
                        if (!transform(matrices, matrix, local, failure)) {
                            return false;
                        }
                        const auto placed = compose(world, local);
                        const auto instance_start = scene.instances.size();
                        if (!mesh(*target, model, placed, failure, std::nullopt, nullptr, source)) {
                            return false;
                        }
                        if (track_enlighten) {
                            // follow 已按导入对核对导出对象。只取对象前 16 字节，不使用文件 GUID。
                            if (const auto key = enlighten_key(target->ebx.bytes.subspan(model - 16, 16), placed)) {
                                auto &placements = enlighten_placements[*key];
                                ++placements.count;
                                if (mesh_type < placements.types.size()) {
                                    ++placements.types[mesh_type];
                                    if (mesh_type == 2 && instance_start < scene.instances.size()) {
                                        placements.static_ranges.emplace_back(instance_start, scene.instances.size());
                                    }
                                }
                            }
                        }
                    }
                }
                return true;
            }

            /** @brief 读取与原始矩阵同序的变体表。尾部未存储的位置使用原始空选择值。 */
            bool static_selector(const Document &document,
                View variants,
                std::size_t index,
                PlacementMaterialSource &source,
                diagnostics::Failure &failure) {
                const auto stored = variants.size() / 8;
                // 27309814，RVA 3c28dbb..3c28ddc 和 3c293e1..3c29402 只按当前索引与 +0x20 数组长度判定。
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
            bool object_variation(const Document &document,
                std::size_t field,
                std::uint32_t &output,
                diagnostics::Failure &failure,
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
                TrackMaterialPhase *track_phase = nullptr,
                std::span<const asset::Vec3> offsets = {},
                std::size_t deformation_field = 0) {
                const auto section_scope = frame_source ? &frame_source->document.body.ref
                    : material_source                   ? material_source
                    : appearance && placement_source    ? &placement_source->group
                                                        : nullptr;
                const auto orientation = [&](const asset::SceneTransform &world) -> std::optional<bool> {
                    if (!appearance) {
                        return {};
                    }
                    const auto determinant = (world[1] * world[6] - world[2] * world[5]) * world[8] +
                        (world[2] * world[4] - world[0] * world[6]) * world[9] +
                        (world[0] * world[5] - world[1] * world[4]) * world[10];
                    if (!std::isfinite(determinant) || determinant == 0.0f) {
                        return {};
                    }
                    return determinant < 0;
                };
                const auto emission = frame_source ? frame_source->emission
                    : placement_source             ? placement_source->emission
                                                   : std::nullopt;
                const auto mirrored = orientation(placement);
                const auto equipment_mirrored = skinned_placement ? orientation(*skinned_placement) : mirrored;
                const auto key = std::tuple{document.body.ref.asset_id,
                    object,
                    section_scope ? section_scope->asset_id : std::string{},
                    frame_source ? frame_source->object : 0,
                    // 同一模型组的参考姿态可由不同蓝图和变体引用，材质归属不可复用。
                    appearance && placement_source ? placement_source->group.asset_id : std::string{},
                    appearance && placement_source ? placement_source->selector_asset : std::string{},
                    appearance && placement_source ? placement_source->selector : bundle_variation,
                    appearance && placement_source && placement_source->selector == 0 ? partition : 0,
                    apply_equipment_pose,
                    reference_bind,
                    reference_bind ? bind_source : MeshSkinSource::model_group,
                    cloth ? cloth->field : std::size_t{0},
                    deformation_field,
                    std::vector<std::uint16_t>(inactive_joints.begin(), inactive_joints.end()),
                    track_phase ? std::optional{track_phase->value} : std::nullopt,
                    mirrored,
                    equipment_mirrored,
                    emission,
                    placement_source ? placement_source->display_connection : nullptr};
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
                    // eba48ac6 的 +144/+152 不是骨骼映射。部件矩阵由 MeshSet 自身提供。
                    const bool matrix_group =
                        frame_source && frame_source->document.ebx.signature(frame_source->object) == "eba48ac6";
                    if (frame_source && !matrix_group && !model_group_frames(*frame_source, frames, failure)) {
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
                    if (!offsets.empty()) {
                        if (!skin || cloth) {
                            return unavailable_content(failure, "Frostbite face PSD has no reference palette");
                        }
                        skin->face_offsets = offsets;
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
                            cloth_reference_pose,
                            &document.body);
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
                        if (frame_source && appearance &&
                            (matrix_group ||
                                frame_source->document.ebx.signature(frame_source->object) == "8d93367f") &&
                            !wind_branch_sources(content,
                                frame_source->document.body.ref,
                                frame_source->document.ebx,
                                frame_source->object,
                                geometry,
                                section_sources,
                                failure)) {
                            return false;
                        }
                        const auto &pose = geometry.skeleton_diagnostic;
                        const bool equipment = pose && pose->code == "equipment_reference_pose";
                        for (auto &source : section_sources) {
                            source.conditions.mirrored_transform = equipment ? equipment_mirrored : mirrored;
                            if (source.surface) {
                                source.fixture_emission = emission;
                                if (placement_source) {
                                    source.display_connection = placement_source->display_connection;
                                }
                            }
                        }
                        std::optional<TrackMaterialPhase> material_phase;
                        if (track_phase) {
                            material_phase.emplace(track_phase->value);
                        }
                        std::vector<std::uint32_t> indices;
                        std::size_t inactive_triangles = 0;
                        std::size_t mixed_state_triangles = 0;
                        std::vector<const MeshSectionSource *> transparent_surfaces;
                        for (auto &section : geometry.meshes) {
                            auto *source = section_sources.empty() ? nullptr : &section_sources[section.surface_index];
                            const bool depth_section = source && !source->surface;
                            if (depth_section && (!appearance || !(source->depth || source->shadow))) {
                                continue;
                            }
                            if (depth_section && !source->software_half_position && !source->software_float_position) {
                                auto &unresolved = unresolved_depth_sections[{"unsupported_vertex_layout"}];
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
                            if (depth_section && !transparent_surfaces.empty()) {
                                const auto *peer = depth_surface_peer(*source, section_sources);
                                source->transparent_peer = std::ranges::contains(transparent_surfaces, peer);
                            }
                            diagnostics::Failure section_failure;
                            auto camera_depth = BundleMaterials::CameraDepth::unverified;
                            if (appearance && source &&
                                !bind_section(document,
                                    *source,
                                    index,
                                    section,
                                    material_source,
                                    placement_source,
                                    bundle_variation,
                                    camera_depth,
                                    section_failure,
                                    material_phase ? &*material_phase : nullptr)) {
                                if (depth_section &&
                                    (section_failure.code == "bf_transparent_depth_absent" ||
                                        section_failure.code == "unsupported_content" ||
                                        section_failure.code == "missing_dependency" ||
                                        section_failure.code == "ambiguous_dependency")) {
                                    auto &unresolved = unresolved_depth_sections[{section_failure.code}];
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
                            if (camera_depth == BundleMaterials::CameraDepth::transparent_only) {
                                transparent_surfaces.push_back(source);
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
                                            equipment,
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
                asset::MeshData &mesh,
                const asset::AssetRef *material_source,
                std::optional<PlacementMaterialSource> placement_source,
                std::optional<std::uint32_t> bundle_variation,
                BundleMaterials::CameraDepth &camera_depth,
                diagnostics::Failure &failure,
                TrackMaterialPhase *track_phase) {
                diagnostics::Failure issue;
                bool ready;
                if (!placement_source ||
                    (placement_source->display_connection && !placement_source->selector &&
                        !placement_source->selector_failure)) {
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
                            track_phase,
                            false,
                            &camera_depth);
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
                        issue,
                        &camera_depth);
                } else if (placement_source->selector_failure) {
                    issue = *placement_source->selector_failure;
                    ready = false;
                } else {
                    ready =
                        unavailable_content(issue, "Frostbite static placement has no verified variation selection");
                }
                if (source.depth && source.surface) {
                    if (!ready || camera_depth == BundleMaterials::CameraDepth::unverified) {
                        DepthIssue group{ready ? "unverified_shared_prepass" : issue.code};
                        if (ready) {
                            const auto &slot = appearance->model_slots.back();
                            const auto &candidates = slot.vertex_candidates;
                            const auto selected =
                                std::ranges::find(candidates, true, &asset::MaterialVertexPreparation::selected);
                            if (selected != candidates.end()) {
                                group.algorithm = selected->algorithm;
                                if (selected->diagnostic) {
                                    group.binding_issue = selected->diagnostic->code;
                                } else if (!selected->inputs) {
                                    group.binding_issue = "missing_vertex_inputs";
                                }
                            }
                            if (group.binding_issue.empty() && slot.diagnostic) {
                                group.binding_issue = slot.diagnostic->code;
                            }
                        }
                        auto &unresolved = unresolved_depth_sections[group];
                        if (!unresolved.count) {
                            unresolved.sample_asset = document.body.ref.asset_id;
                            if (ready) {
                                unresolved.cause.message = localization::Text(std::format(
                                    "Surface mesh {} (section key {:016x}, program {}{}) declares camera depth, but its shared prepass is unverified.",
                                    index,
                                    source.compiled_key,
                                    group.algorithm.empty() ? "unresolved" : group.algorithm,
                                    group.binding_issue.empty() ? "" : ", binding issue " + group.binding_issue));
                            } else {
                                unresolved.cause.message = issue.message;
                            }
                        }
                        ++unresolved.count;
                    }
                }
                if (ready) {
                    return true;
                }
                if ((source.depth || source.shadow) && !source.surface) {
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
            /// @brief 世界引用唯一的原始散布库供延后读取的地形解析类型号。
            std::optional<ScatterSources> terrain_scatter;
            std::size_t scatter_references = 0;
            /// @brief 世界中按实体引用计数的原始部件行，不代表活动实例。
            std::map<std::string, std::size_t> aftermath_counts;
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
                         std::string,
                         std::string,
                         std::optional<std::uint32_t>,
                         std::uint32_t,
                         bool,
                         const CharacterBindPose *,
                         MeshSkinSource,
                         std::size_t,
                         std::size_t,
                         std::vector<std::uint16_t>,
                         std::optional<float>,
                         std::optional<bool>,
                         std::optional<bool>,
                         std::optional<FixtureEmission>,
                         std::shared_ptr<const DisplayConnection>>,
                SceneMesh>
                mesh_indices;
            std::vector<const asset::AssetRef *> material_ancestors;
            /// @brief 以实际导出对象去重，实例次数与发射器定义分开计数。仅用于本次场景读取。
            struct EffectSources {
                std::map<std::string, EmitterSections> section_tables;
                std::set<std::pair<std::uint64_t, std::uint64_t>> binding_pairs;
                std::size_t absent_depth = 0, absent_shadow = 0;
                std::size_t without_group = 0, techniques = 0, leaves = 0, arguments = 0, bound = 0;
                std::size_t selected_entity = 0, selected_graph = 0, entity_tables = 0, graph_tables = 0, sections = 0,
                            empty_keys = 0, resolved_groups = 0, fields = 0;
                std::size_t placements = 0, resolved = 0, emitters = 0, mesh_emitters = 0, verified = 0;
                std::size_t prepared = 0, parameters = 0, normalized = 0, matched = 0, unmatched = 0, cross_type = 0;
                std::size_t instances = 0, input_placements = 0, timed = 0, negative_duration = 0;
                std::size_t default_start = 0, default_off = 0, linked_start = 0, unknown_activation = 0,
                            linked_transform = 0;
                std::size_t start_edges = 0, stop_edges = 0, reset_edges = 0;
                std::set<asset::SceneTransform> transforms;
                using Key = std::pair<std::string, std::size_t>;
                /// @brief 体积贴花表面与加法阶段按效果成员共享几何，摆放只引用本场景的时钟行。
                struct Volume {
                    std::uint64_t key = 0;
                    std::array<std::uint32_t, 5> images{};
                    Bytes constants;
                    std::vector<asset::Vec3> positions;
                    std::vector<std::array<std::uint32_t, 3>> triangles;
                    std::vector<std::uint32_t> rows;
                };
                std::map<Key, std::vector<Volume>> volumes;
                std::map<Key, std::map<std::size_t, Bytes>> effects;
                std::map<Key, std::pair<std::string, std::string>> graphs;
                Bytes clocks;
                /// @brief 静态场占用的 t16 字段，首字为有效掩码。多个场不取任意一项。
                std::array<float, 41> wind{};
                std::size_t wind_count = 0;
                std::size_t started = 0, eligible = 0;
                std::set<std::pair<std::string, std::string>> programs;
            } effect_sources;
            std::map<std::string, std::size_t> unhandled_layouts;
            std::vector<std::uint8_t> reflection_boxes;
            std::map<std::pair<ReflectionVolumeKind, std::uint32_t>, ReflectionVolumeSources> reflection_sources;
            std::optional<diagnostics::Failure> area_lighting_issue;
            std::optional<diagnostics::Failure> ocean_issue;
            std::vector<UnresolvedPlacement> unavailable_causes;
            // 只统计本次实际读取中不同的网格及外观区段，实例复用不会增加候选数量。
            std::map<DepthIssue, UnresolvedPlacement> unresolved_depth_sections;
            std::vector<std::pair<std::string, std::size_t>> ancestry;
            std::vector<const Document *> containers;
            std::vector<DeferredTerrain> deferred_terrain;
            std::vector<TerrainDecalPlacement> terrain_decal_placements;
            const Document *world_document = nullptr;
            std::optional<EnlightenEnvironment> gi_environment;
            std::optional<std::array<float, 3>> effects_tint;
            std::optional<float> scene_exposure;
            std::vector<EnlightenLayer> enlighten_layers;
            std::vector<EnlightenGrid> probe_grids;
            /** @brief 相同查找键的放置可能来自不同网格，逐实例保留原始类型分布。 */
            struct EnlightenPlacements {
                std::size_t count = 0;
                std::array<std::size_t, 4> types{};
                /// @brief 原生 Static 放置实际发布的场景实例范围，含各个材质区段。
                std::vector<std::pair<std::size_t, std::size_t>> static_ranges;
            };
            std::map<std::uint32_t, EnlightenPlacements> enlighten_placements;
            std::optional<std::uint32_t> mode_ordinal;
            std::optional<std::string> selected_mode;
            bool coarse_wave_mask = false;
            bool ocean_colour = false;
            bool ocean_height = false;
            bool eye_motion_applied = false;
            bool shadow_sampling_required = false;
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
        if (options.visual_environment) {
            const auto &preset = *options.visual_environment;
            if (!reference_assembly(ref) || !appearance || !options.materials || !options.shaders ||
                preset.identity != ref.identity || preset.catalog_id != ref.catalog_id ||
                (preset.type_id != world_type &&
                    (options.environment_member || preset.type_id != visual_environment_type))) {
                failure = {"invalid_preview",
                    "A standalone BF assembly requires a visual environment from its own catalog and shaded surfaces"};
                return false;
            }
            if (preset.type_id == visual_environment_type &&
                !read_visual_environment(read, preset, appearance->shading_environment.emplace(), failure)) {
                return false;
            }
        }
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
