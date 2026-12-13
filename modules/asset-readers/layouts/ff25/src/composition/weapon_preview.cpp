#include <qcodex/serialization/cbor.hpp>
#include <qcodex/localization/message.hpp>
// Preserve ordered native tags and reuse a joint when its attached root is the same reference frame.
#include "weapons.hpp"
#include <qcodex/animation/animation.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <charconv>
#include <format>

namespace qcodex::asset_readers::ff25::weapons {
    /// @brief 骨架来源的别名标志视图；原生骨架优先读取 header，组装骨架保存显式标志。
    struct SkeletonAliasSnapshot {
        std::optional<ff::Bytes> header;
        std::optional<std::uint64_t> identifier_alias_flags;
    };
    namespace {
        diagnostics::Failure bad(localization::Text text) {
            return diagnostics::Failure{"weapon_alignment_failed", text};
        }
        std::string folded(std::string value) {
            for (auto &c : value) {
                if (c >= 'A' && c <= 'Z') {
                    c = char(c + 32);
                }
            }
            return value;
        }
        std::optional<std::uint64_t> tag(std::string_view text) {
            while (text.starts_with("0x")) {
                text.remove_prefix(2);
            }
            std::uint64_t value = 0;
            const auto result = std::from_chars(text.data(), text.data() + text.size(), value, 16);
            if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
                return {};
            }
            return value;
        }
        bool same_frame(asset::BoneTransform a, asset::BoneTransform b) {
            float distance = 0, rotation = INFINITY;
            for (std::size_t i = 0; i < 3; ++i) {
                distance += (a.translation[i] - b.translation[i]) * (a.translation[i] - b.translation[i]);
            }
            for (float sign : {1.f, -1.f}) {
                float error = 0;
                for (std::size_t i = 0; i < 4; ++i) {
                    error += (a.rotation[i] - sign * b.rotation[i]) * (a.rotation[i] - sign * b.rotation[i]);
                }
                rotation = std::min(rotation, error);
            }
            return distance < .001f * .001f && rotation < .001f * .001f;
        }
        bool alias_flags(const asset::SkeletonData &skeleton,
            std::uint8_t &operation_output,
            diagnostics::Failure &operation_failure) {
            const auto &p = skeleton.payload;
            if (p.provider_id.empty() && p.format.empty() && p.bytes.empty()) {
                operation_output = 0;
                return true;
            }
            if (p.provider_id != "native" || p.format != "ff25.skeleton" || (p.version != 1 && p.version != 2)) {
                operation_failure = bad(
                    qcodex::localization::message("message.weapon-preview.weapon_skeleton_metadata_source_mismatch"));
                return false;
            }
            SkeletonAliasSnapshot snapshot;
            constexpr glz::opts options{.format = glz::CBOR, .error_on_unknown_keys = false};
            const auto error = glz::read<options>(snapshot, p.bytes);
            if (error || error.count != p.bytes.size()) {
                operation_failure =
                    bad(qcodex::localization::message("message.weapon-preview.weapon_skeleton_alias_flags_missing"));
                return false;
            }
            if (p.version == 1 && snapshot.header && snapshot.header->size() == 152) {
                operation_output = (*snapshot.header)[8];
                return true;
            }
            if (snapshot.identifier_alias_flags && *snapshot.identifier_alias_flags <= UINT8_MAX) {
                operation_output = static_cast<std::uint8_t>(*snapshot.identifier_alias_flags);
                return true;
            }

            operation_failure =
                bad(qcodex::localization::message("message.weapon-preview.weapon_skeleton_alias_flags_missing"));
            return false;
        }
    } // namespace
    static bool assemble_parts(composition::ModelSource selection,
        std::vector<composition::ModelPart> parts,
        std::span<const std::string> tags,
        std::string name,
        composition::ModelDocument &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool available) {
        if (parts.empty() || parts.size() != tags.size()) {
            operation_failure = bad(qcodex::localization::message(
                "message.weapon-preview.weapon_component_and_attachment_record_counts_differ"));
            return false;
        }
        if (!composition::validate_source(selection, operation_failure)) {
            return false;
        }

        const auto first = parts.front().receipt();
        const auto first_ref = parts.front().asset_ref();
        std::map<std::string, std::tuple<std::string, std::string, std::string, std::string>> revisions;
        std::vector<std::uint64_t> parsed;
        std::vector<std::uint8_t> alias_bits(parts.size());
        const auto isolate =
            [&](std::size_t part, const auto &operation, diagnostics::Failure &operation_failure) -> bool {
            diagnostics::Failure checked_failure;
            const bool checked = operation(checked_failure);
            if (checked) {
                return true;
            }
            const auto &error = checked_failure;
            if (!available || error.code != "weapon_alignment_failed") {
                operation_failure = diagnostics::Failure(error);
                return false;
            }
            parts[part].placement_error = asset::DataDiagnostic{error.code, error.message};
            return true;
        };
        for (std::size_t part = 0; part < parts.size(); ++part) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            auto &document = parts[part];
            if (!document.validate(operation_failure)) {
                return false;
            }

            const auto receipt = document.receipt();
            if (!receipt->lease->verify(operation_failure)) {
                return false;
            }

            const auto &ref = document.asset_ref();
            const auto parsed_tag = tag(tags[part]);
            if (!parsed_tag) {
                operation_failure = bad(qcodex::localization::message(
                    "message.weapon-preview.weapon_attachment_tag_is_not_a_complete_hexadecimal_identity"));
                return false;
            }
            parsed.push_back(*parsed_tag);
            if (receipt->identity != first->identity || ref.catalog_id.empty() ||
                ref.catalog_id != first_ref.catalog_id || ref.asset_id.empty() || ref.source_revision.empty() ||
                receipt->input_sha256.empty() || receipt->reader_revision.empty()) {
                operation_failure = bad(qcodex::localization::message(
                    "message.weapon-preview.weapon_component_source_identities_are_incompatible"));
                return false;
            }
            const auto revision = std::tuple{
                ref.source_revision, receipt->input_sha256, receipt->reader_revision, receipt->adapter_revision};
            const auto [old, inserted] = revisions.emplace(ref.asset_id, revision);
            if (!inserted && old->second != revision) {
                operation_failure = bad(qcodex::localization::message(
                    "message.weapon-preview.components_of_the_same_weapon_asset_have_conflicting_revisions"));
                return false;
            }
            if (!isolate(part, [&](diagnostics::Failure &operation_failure) -> bool {
                if (document.lod() != 0 || !document.skeleton() || !document.skeleton()->bind_pose_verified) {
                    operation_failure = bad(qcodex::localization::message(
                        "message.weapon-preview.weapon_components_require_lod_0_and_a_verified_binding_skeleton"));
                    return false;
                }
                const auto &skeleton = *document.skeleton();
                if (!skeleton.validate(operation_failure)) {
                    return false;
                }

                for (std::size_t i = 0; i < skeleton.root_count; ++i) {
                    if (!same_frame(skeleton.bones[i].reference_world, {})) {
                        operation_failure = bad(qcodex::localization::message(
                            "message.weapon-preview.weapon_component_root_coordinate_convention_not_verified"));
                        return false;
                    }
                }
                std::set<std::string> identifiers;
                for (const auto &bone : skeleton.bones) {
                    if (!identifiers.insert(folded(bone.identifier)).second) {
                        operation_failure = bad(qcodex::localization::message(
                            "message.weapon-preview.weapon_component_has_ambiguous_bone_identities"));
                        return false;
                    }
                }
                if (document.source && document.meshes().empty()) {
                    const auto &model = document.source->model;
                    if (!model.material_keys.empty() || model.lods.empty()) {
                        operation_failure = bad(qcodex::localization::message(
                            "message.weapon-preview.invalid_weapon_component_layout_without_geometry"));
                        return false;
                    }
                    for (std::size_t i = 0; i < model.lods.size(); ++i) {
                        const auto &lod = model.lods[i];
                        if (lod.index != i || lod.surface_start || lod.surface_count ||
                            lod.unavailable_reason != std::optional<std::string>{"no_geometry_declared"}) {
                            operation_failure = bad(qcodex::localization::message(
                                "message.weapon-preview.weapon_component_geometry_unavailable"));
                            return false;
                        }
                    }
                }
                std::uint8_t read_1;
                if (!alias_flags(skeleton, read_1, operation_failure)) {
                    return false;
                }
                alias_bits[part] = read_1;
                return true;
            }, operation_failure)) {
                return false;
            }
        }
        std::vector<asset::BoneTransform> transforms(parts.size());
        std::vector<std::optional<std::pair<std::size_t, std::size_t>>> anchors(parts.size());
        for (std::size_t part = 0; part < parts.size(); ++part) {
            if (parts[part].placement_error) {
                continue;
            }
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (!isolate(part, [&](diagnostics::Failure &operation_failure) -> bool {
                std::optional<asset::BoneTransform> frame;
                std::optional<std::pair<std::size_t, std::size_t>> anchor;
                if (parsed[part]) {
                    for (std::size_t previous = 0; previous < part; ++previous) {
                        if (parts[previous].placement_error) {
                            continue;
                        }
                        const auto &bones = parts[previous].skeleton()->bones;
                        for (std::size_t n = 0; n < bones.size(); ++n) {
                            if (tag(bones[n].identifier) == parsed[part]) {
                                const auto current = animation::compose(transforms[previous], bones[n].reference_world);
                                if (frame && !same_frame(*frame, current)) {
                                    operation_failure = bad(qcodex::localization::message(
                                        "message.weapon-preview.weapon_attachment_tag_has_different_assembled_reference_frames"));
                                    return false;
                                }
                                frame = current;
                                anchor = std::pair{previous, n};
                            }
                        }
                    }
                }
                if (parsed[part] && !frame) {
                    operation_failure = bad(qcodex::localization::message(
                        "message.weapon-preview.weapon_attachment_tag_has_no_verified_parent"));
                    return false;
                }
                if (anchor && parts[part].skeleton()->root_count != 1) {
                    operation_failure = bad(qcodex::localization::message(
                        "message.weapon-preview.an_attached_component_must_have_a_single_identity_root"));
                    return false;
                }
                transforms[part] = frame.value_or(asset::BoneTransform{});
                anchors[part] = anchor;
                return true;
            }, operation_failure)) {
                return false;
            }
        }
        if (std::ranges::none_of(parts, [](const auto &part) {
            return !part.placement_error && !part.meshes().empty();
        })) {
            operation_failure = diagnostics::Failure{"weapon_geometry_unavailable",
                qcodex::localization::message(
                    "message.weapon-preview.this_weapon_configuration_has_no_displayable_geometry")};
            return false;
        }
        asset::SkeletonData skeleton;
        skeleton.bind_pose_verified = true;
        std::uint8_t aliases = 0;
        std::vector<std::vector<std::uint32_t>> maps(parts.size());
        std::vector<std::pair<std::size_t, std::size_t>> order;
        for (std::size_t part = 0; part < parts.size(); ++part) {
            if (!parts[part].placement_error) {
                maps[part].resize(parts[part].skeleton()->bones.size());
                aliases |= alias_bits[part];
            }
        }
        ff::Bytes alias_wire;
        if (const auto error = glz::write_cbor(SkeletonAliasSnapshot{std::nullopt, aliases}, alias_wire)) {
            operation_failure = bad(glz::format_error(error, alias_wire));
            return false;
        }
        skeleton.payload = {"native", "ff25.skeleton", 1, std::move(alias_wire)};
        for (int category = 0; category < 3; ++category) {
            for (std::size_t part = 0; part < parts.size(); ++part) {
                if (parts[part].placement_error) {
                    continue;
                }
                const auto &source = *parts[part].skeleton();
                for (std::size_t n = 0; n < source.bones.size(); ++n) {
                    const auto group = !source.bones[n].parent && !anchors[part] ? 0
                        : n < source.ordinary_bone_count                         ? 1
                                                                                 : 2;
                    if (group != category) {
                        continue;
                    }
                    if (!source.bones[n].parent && anchors[part]) {
                        const auto [parent, joint] = *anchors[part];
                        const auto &parent_skeleton = *parts[parent].skeleton();
                        if (joint < parent_skeleton.ordinary_bone_count &&
                            tag(source.bones[n].identifier) == parsed[part]) {
                            maps[part][n] = maps[parent][joint];
                            continue;
                        }
                    }
                    if (skeleton.bones.size() > UINT16_MAX) {
                        operation_failure = bad(qcodex::localization::message(
                            "message.weapon-preview.weapon_bone_index_exceeds_the_original_joint_range"));
                        return false;
                    }
                    maps[part][n] = static_cast<std::uint32_t>(skeleton.bones.size());
                    skeleton.bones.push_back(source.bones[n]);
                    skeleton.root_count += category == 0;
                    skeleton.ordinary_bone_count += category < 2;
                    order.emplace_back(part, n);
                }
            }
        }
        for (std::size_t n = 0; n < order.size(); ++n) {
            const auto [part, index] = order[n];
            auto &bone = skeleton.bones[n];
            bone.reference_world = animation::compose(transforms[part], bone.reference_world);
            if (bone.parent) {
                bone.parent = maps[part][*bone.parent];
            } else if (anchors[part]) {
                const auto [parent, joint] = *anchors[part];
                bone.parent = maps[parent][joint];
            }
        }
        if (!skeleton.validate(operation_failure)) {
            return false;
        }

        composition::ModelDocument result;
        result.identity = first->identity;
        result.selection = std::move(selection);
        result.name = std::move(name);
        result.skeleton = std::move(skeleton);
        crypto::Sha256 read_1;
        if (!crypto::Sha256::open(read_1, operation_failure)) {
            return false;
        }
        crypto::Sha256 digest = std::move(read_1);
        const std::string prefix = "weapon-bind-preview-v1";
        if (!digest.append(std::as_bytes(std::span(prefix)), operation_failure, stop)) {
            return false;
        }

        for (std::size_t part = 0; part < parts.size(); ++part) {
            auto &document = parts[part];
            const auto receipt = document.receipt();
            const auto &ref = document.asset_ref();
            for (const auto &value :
                {ref.asset_id, ref.source_revision, receipt->input_sha256, receipt->reader_revision, tags[part]}) {
                const auto size = std::uint64_t(value.size());
                if (!digest.append(std::as_bytes(std::span(&size, 1)), operation_failure, stop)) {
                    return false;
                }

                if (!digest.append(std::as_bytes(std::span(value)), operation_failure, stop)) {
                    return false;
                }
            }
            if (!document.placement_error) {
                composition::AnimationScope scope{std::format("part:{}", part), document.name(), {}};
                for (std::size_t n = 0; n < maps[part].size(); ++n) {
                    if (!anchors[part] || document.skeleton()->bones[n].parent) {
                        scope.bones.push_back(maps[part][n]);
                    }
                }
                result.scopes.push_back(std::move(scope));
                document.reference = transforms[part];
                document.bone_map = std::move(maps[part]);
                if (const auto &anchor = anchors[part]) {
                    const auto [parent, bone] = *anchor;
                    document.mount = composition::PartMount{parent, parts[parent].skeleton()->bones[bone].identifier};
                }
            }
        }
        result.parts = std::move(parts);
        std::string read_2;
        if (!digest.finish(read_2, operation_failure, stop)) {
            return false;
        }
        result.logical_key = "weapon:" + std::move(read_2);
        if (!result.verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool assemble(composition::ModelSource selection,
        std::vector<std::shared_ptr<const asset::SourceModel>> documents,
        std::span<const std::string> tags,
        std::string name,
        composition::ModelDocument &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::vector<composition::ModelPart> parts;
        for (auto &document : documents) {
            parts.push_back({std::move(document)});
        }
        composition::ModelDocument read_1;
        if (!assemble_parts(std::move(selection),
                std::move(parts),
                tags,
                std::move(name),
                read_1,
                operation_failure,
                stop,
                false)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
    bool assemble_geometry(composition::ModelSource selection,
        std::vector<asset::GeometryPreviewSource> documents,
        std::span<const std::string> tags,
        std::string name,
        composition::ModelDocument &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::vector<composition::ModelPart> parts;
        for (const auto &document : documents) {
            composition::ModelPart part;
            if (!std::visit([&](const auto &value) -> bool {
                using T = typename std::decay_t<decltype(value)>::element_type;
                if constexpr (std::is_same_v<T, const asset::SourceModel>) {
                    part.source = value;
                } else if constexpr (std::is_same_v<T, const asset::SourceGeometryPreview>) {
                    part.preview = value;
                } else {
                    operation_failure = bad("Weapon component must be a model geometry projection");
                    return false;
                }
                return true;
            }, document)) {
                return false;
            }
            parts.push_back(std::move(part));
        }
        composition::ModelDocument read_2;
        if (!assemble_parts(
                std::move(selection), std::move(parts), tags, std::move(name), read_2, operation_failure, stop, true)) {
            return false;
        }
        operation_output = std::move(read_2);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::weapons
