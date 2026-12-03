#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/asset/source.hpp>
#include <array>
#include <variant>
#include <exception>

namespace qcodex::composition {
    /**
     * @brief 角色组装明确选择标准或变体配置。
     */
    enum class CharacterKind {
        standard,
        variant
    };
    /**
     * @brief 原始模型资产选择及 LOD。
     */
    struct NativeModelSource {
        std::string asset_id;
        std::uint32_t lod = 0;
        bool operator==(const NativeModelSource &) const = default;
    };
    /** @brief 本次显式 customization profile 与消歧后的手部来源；缺省不推定运行时 profile。 */
    struct CharacterCustomization {
        std::optional<asset::AssetRef> profile, viewhands;
        bool operator==(const CharacterCustomization &) const = default;
        bool validate(diagnostics::Failure &failure) const {
            if (viewhands && !profile || profile && profile->asset_id.empty() ||
                viewhands && viewhands->asset_id.empty()) {
                failure = {"character_customization_invalid",
                    "Character viewhands require a complete explicit customization profile"};
                return false;
            }
            return true;
        }
    };
    /**
     * @brief 角色名单修订、头身引用及选定皮肤的完整组装选择。
     */
    struct CharacterSelection {
        std::string skin_identity, roster_input_sha256, head_asset_id, body_asset_id, display_name;
        CharacterKind kind = CharacterKind::standard;
        std::uint32_t lod = 0;
        std::optional<asset::AssetRef> root;
        std::optional<asset::AssetRef> head, body;
        /// @brief 提供方选定的可选第三模型完整来源；读取及发布时与头身一同复核。
        std::optional<asset::AssetRef> auxiliary;
        CharacterCustomization customization;
        bool operator==(const CharacterSelection &) const = default;
        bool validate(diagnostics::Failure &operation_failure) const {
            if (!customization.validate(operation_failure)) {
                return false;
            }
            if (skin_identity.empty() || roster_input_sha256.empty() || head_asset_id.empty() ||
                body_asset_id.empty() || head_asset_id == body_asset_id ||
                (kind != CharacterKind::standard && kind != CharacterKind::variant)) {
                operation_failure = diagnostics::Failure{"character_selection_invalid",
                    qcodex::localization::message("message.model.skin_lacks_a_valid_head_body_configuration")};
                return false;
            }
            if (head && head->asset_id != head_asset_id || body && body->asset_id != body_asset_id ||
                root && root->asset_id.empty()) {
                operation_failure = diagnostics::Failure{"character_selection_invalid",
                    qcodex::localization::message(
                        "message.model.character_selection_s_complete_reference_does_not_match_component_identities")};
                return false;
            }
            if (auxiliary &&
                (auxiliary->asset_id.empty() || auxiliary->source_id.empty() || auxiliary->source_revision.empty() ||
                    auxiliary->reader_revision.empty() || auxiliary->asset_id == head_asset_id ||
                    auxiliary->asset_id == body_asset_id)) {
                operation_failure = diagnostics::Failure{"character_selection_invalid",
                    "Character auxiliary model has no distinct complete source reference"};
                return false;
            }
            return true;
        }
    };
    /**
     * @brief 武器蓝图身份、原始模型引用和提供方私有组装载荷。
     */
    struct WeaponSelection {
        std::string blueprint_identity, roster_input_sha256, display_name;
        /// @note 提供方核验的部件次序：先主体，再依次挂载部件。
        std::vector<std::string> model_asset_ids, mount_tags;
        asset::ProviderPayload assembly_source;
        std::optional<asset::AssetRef> root;
        std::vector<asset::AssetRef> model_references;
        bool operator==(const WeaponSelection &) const = default;
        bool validate(diagnostics::Failure &operation_failure) const {
            if (blueprint_identity.empty() || roster_input_sha256.empty() || model_asset_ids.empty() ||
                model_asset_ids.size() != mount_tags.size() || std::ranges::any_of(model_asset_ids, [](const auto &id) {
                return id.empty();
            })) {
                operation_failure = diagnostics::Failure{"weapon_selection_invalid",
                    qcodex::localization::message("message.model.blueprint_lacks_a_valid_weapon_configuration")};
                return false;
            }
            if (!model_references.empty()) {
                if (model_references.size() != model_asset_ids.size()) {
                    operation_failure = diagnostics::Failure{"weapon_selection_invalid",
                        qcodex::localization::message("message.model.weapon_part_reference_count_mismatch")};
                    return false;
                }
                for (std::size_t i = 0; i < model_references.size(); ++i) {
                    if (model_references[i].asset_id != model_asset_ids[i]) {
                        operation_failure = diagnostics::Failure{"weapon_selection_invalid",
                            qcodex::localization::message(
                                "message.model.weapon_part_complete_references_do_not_match_their_identities")};
                        return false;
                    }
                }
            }
            return true;
        }
    };
    /**
     * @brief 一个武器配置槽与选项的稳定标识。
     */
    struct WeaponSlotSelection {
        std::string slot, option;
        bool operator==(const WeaponSlotSelection &) const = default;
    };
    /**
     * @brief 基础武器选择及附件槽覆盖，不通过显示名称改变原始绑定。
     */
    struct WeaponConfiguration {
        WeaponSelection base;
        std::vector<WeaponSlotSelection> selections;
        /// @brief 第一人称配置使用原生视图模型。
        bool viewmodel = false;
        /// @brief 不指定时沿用蓝图或附件配置中的原生双持状态。
        std::optional<bool> dual_wield;
        bool operator==(const WeaponConfiguration &) const = default;
        bool validate(diagnostics::Failure &operation_failure) const {
            return base.validate(operation_failure);
        }
    };
    using ModelSource = std::variant<NativeModelSource, CharacterSelection, WeaponSelection, WeaponConfiguration>;
    inline bool validate_source(const ModelSource &source, diagnostics::Failure &operation_failure) {
        return std::visit([&operation_failure](const auto &value) -> bool {
            if constexpr (std::is_same_v<std::decay_t<decltype(value)>, NativeModelSource>) {
                if (value.asset_id.empty()) {
                    operation_failure = diagnostics::Failure{
                        "invalid_sequence", qcodex::localization::message("message.model.model_source_is_empty")};
                    return false;
                }
                return true;
            } else {
                return value.validate(operation_failure);
            }
        }, source);
    }
    /**
     * @brief 一个具名动画应用范围及其骨骼索引。
     */
    struct AnimationScope {
        std::string id, label;
        std::vector<std::uint32_t> bones;
    };
    /** @brief 已核验的部件挂接；parent 为同一文档的部件索引，anchor 保留原生挂点标识。 */
    struct PartMount {
        std::size_t parent = 0;
        /// @brief 多个原生根共同确定父级而无单一挂点时为空。
        std::string anchor;
    };
    /**
     * @brief 组装部件的共享原始模型、骨骼映射及可用放置诊断。
     * @note 组件保存普通不可变值，原生载荷与来源可用性保留在各原始来源；预览投影使用明确类型，不成为严格 SourceModel，本组装文档也不是目录资产。
     */
    struct ModelPart {
        std::shared_ptr<const asset::SourceModel> source;
        asset::BoneTransform reference;
        std::vector<std::uint32_t> bone_map;
        std::shared_ptr<const asset::SourceGeometryPreview> preview;
        std::optional<asset::DataDiagnostic> placement_error;
        std::optional<PartMount> mount;
        /// @note 访问器要求恰有一个来源；validate() 报告不合格输入值。
        template<class F> decltype(auto) visit(F &&f) const {
            if (source && !preview) {
                return f(source);
            }
            if (preview && !source) {
                return f(preview);
            }
            std::terminate();
        }
        std::shared_ptr<const asset::SourceReceipt> receipt() const {
            return visit([](const auto &value) -> std::shared_ptr<const asset::SourceReceipt> {
                return value;
            });
        }
        const asset::AssetRef &asset_ref() const {
            return visit([](const auto &value) -> const asset::AssetRef & {
                return value->asset;
            });
        }
        std::span<const asset::MeshData> meshes() const {
            return visit([](const auto &value) -> std::span<const asset::MeshData> {
                if constexpr (requires { value->model; }) {
                    return value->model.meshes;
                } else {
                    return value->scene.meshes;
                }
            });
        }
        const std::optional<asset::SkeletonData> &skeleton() const {
            return visit([](const auto &value) -> const std::optional<asset::SkeletonData> & {
                if constexpr (requires { value->model; }) {
                    return value->model.skeleton;
                } else {
                    return value->skeleton;
                }
            });
        }
        std::optional<std::uint32_t> lod() const {
            return visit([](const auto &value) -> std::optional<std::uint32_t> {
                if constexpr (requires { value->model; }) {
                    return value->model.selected_lod;
                } else {
                    return value->selected_lod;
                }
            });
        }
        std::string name() const {
            return visit([](const auto &value) {
                if constexpr (requires { value->model; }) {
                    return value->model.name.value_or(value->model.logical_key);
                } else {
                    return value->scene.logical_key;
                }
            });
        }
        bool validate(diagnostics::Failure &operation_failure) const {
            if (bool(source) == bool(preview)) {
                operation_failure = diagnostics::Failure{
                    "invalid_preview", "Composition part requires exactly one verified geometry source"};
                return false;
            }
            return visit([&operation_failure](const auto &value) -> bool {
                if constexpr (requires { value->model; }) {
                    if (!value->model.validate(operation_failure)) {
                        return false;
                    }
                } else {
                    if (!value->validate(operation_failure)) {
                        return false;
                    }

                    constexpr asset::SceneTransform identity = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
                    if (!value->selected_lod || !value->scene.models.empty() || !value->scene.model_instances.empty() ||
                        value->scene.instances.size() != value->scene.meshes.size()) {
                        operation_failure = diagnostics::Failure{"invalid_preview",
                            "Composition requires a model projection with original reference placements"};
                        return false;
                    }
                    std::vector<bool> placed(value->scene.meshes.size());
                    for (const auto &instance : value->scene.instances) {
                        if (instance.mesh_index >= placed.size() || placed[instance.mesh_index] ||
                            instance.transform != identity) {
                            operation_failure = diagnostics::Failure{
                                "invalid_preview", "Composition model projection has ambiguous reference placements"};
                            return false;
                        }
                        placed[instance.mesh_index] = true;
                    }
                }
                return true;
            });
        }
    };
    /** @brief 一侧动作包的原生类型和键。具体发生项由动画的来源消歧。 */
    struct WeaponHandAnimations {
        std::string package_type, package_key;
        bool operator==(const WeaponHandAnimations &) const = default;
    };
    /**
     * @brief 组装模型文档，保留全部部件来源所有权、选择与可用骨架。
     */
    struct ModelDocument {
        source::FormatIdentity identity;
        ModelSource selection;
        std::string name, logical_key;
        std::vector<ModelPart> parts;
        std::optional<asset::SkeletonData> skeleton;
        std::vector<AnimationScope> scopes;
        /// @brief 用户模型配置中的无蒙皮部件随其映射根骨运动；原生组装保留原有放置策略。
        bool rigid_parts_follow_roots = false;
        /// @brief 提供方从原生装备选项核验出的双持状态，可用时才提供。
        std::optional<bool> dual_wield;
        /// @brief 原生双持包按左、右顺序；缺少证据的一侧保持为空。
        std::array<WeaponHandAnimations, 2> dual_wield_animations;
        std::vector<std::shared_ptr<const asset::ISourceLease>> selection_leases;
        bool verify(diagnostics::Failure &operation_failure) const {
            for (const auto &lease : selection_leases) {
                if (!lease->verify(operation_failure)) {
                    return false;
                }
            }
            for (std::size_t n = 0; n < parts.size(); ++n) {
                const auto &part = parts[n];
                if (part.mount && (part.mount->parent >= parts.size() || part.mount->parent == n)) {
                    operation_failure = {"invalid_part_mount", "模型部件的已核验父级索引无效"};
                    return false;
                }
                if (bool(part.source) == bool(part.preview)) {
                    operation_failure = diagnostics::Failure{
                        "invalid_preview", "Composition part requires exactly one verified geometry source"};
                    return false;
                }
                const auto source = part.receipt();
                if (!source->lease) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.model.composition_part_lacks_a_source_lease")};
                    return false;
                }
                if (!source->lease->verify(operation_failure)) {
                    return false;
                }
            }
            return true;
        }
    };
} // namespace qcodex::composition
