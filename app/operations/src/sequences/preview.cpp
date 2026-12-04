#include <qcodex/application/sequences.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <numeric>
namespace qcodex::application {
    namespace {
        /** @brief 仅用与源动画位于同一来源的动作包发生项证明手别。 */
        bool resolve_hand_bindings(sequence::Project &project,
            std::span<const std::shared_ptr<const asset::SourceAnimation>> animations,
            const catalog::Service &catalog,
            const source::SourceContext &installation,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (std::ranges::none_of(project.objects, [](const auto &object) {
                return !object.hand_animation_bindings.empty();
            })) {
                return true;
            }
            catalog::ReadSession view;
            if (!catalog.read_session(installation, view, failure, stop)) {
                return false;
            }
            using PackageKey = std::tuple<std::string, std::string, std::string>;
            std::map<PackageKey, std::shared_ptr<const asset::SourceRecord>> packages;
            for (auto &object : project.objects) {
                for (auto &binding : object.hand_animation_bindings) {
                    for (const auto &animation : animations) {
                        if (stop.stop_requested()) {
                            failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        const auto &source = animation->asset;
                        const auto &definition = binding.animations;
                        auto [entry, inserted] = packages.try_emplace(
                            PackageKey{source.source_id, definition.package_type, definition.package_key});
                        if (inserted) {
                            catalog::CatalogQuery query;
                            query.source_id = source.source_id;
                            query.type_ids = {definition.package_type};
                            query.name_key = catalog::NameKeyFilter{"asset", definition.package_key, 63};
                            query.limit = 2;
                            catalog::CatalogPage page;
                            if (!view.query(page, failure, query)) {
                                return false;
                            }
                            if (page.entries.size() == 1 &&
                                page.entries.front().ref.source_revision == source.source_revision) {
                                diagnostics::Failure read_failure;
                                if (!catalog.record_shared(
                                        installation, page.entries.front().ref, entry->second, read_failure, stop) &&
                                    (read_failure.kind == diagnostics::FailureKind::cancelled ||
                                        read_failure.code == "source_changed")) {
                                    failure = std::move(read_failure);
                                    return false;
                                }
                            }
                        }
                        const auto &record = entry->second;
                        if (record && record->reference_discovery &&
                            std::ranges::any_of(record->reference_discovery->nodes, [&](const auto &node) {
                            return node.type_id == source.type_id &&
                                (!node.diagnostic || node.diagnostic->empty()) && node.ordinals.size() == 1 &&
                                node.ordinals.front() == source.ordinal;
                        })) {
                            binding.animation_assets.push_back(source.asset_id);
                        }
                    }
                }
            }
            return true;
        }
    }

    bool prepare_sequence(const sources::Library &games,
        const catalog::Service &catalog,
        const preview::Service &previews,
        const composition::ICharacters &characters,
        const composition::IWeapons &weapons,
        const SequencePreviewRequest &input,
        const PreparedSequence *previous,
        PreparedSequence &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const SequenceProgressSink &progress) {
        const auto &project = input.project;
        const auto &project_id = input.document;
        const auto epoch = input.generation;
        PreparedSequence prepared_result;
        auto *result = &prepared_result;
        if (progress) {
            progress(qcodex::localization::message("message.playback-controller.restore_model_and_material_sources"));
        }
        std::optional<source::Registration> registration;
        const auto installation = [&](const source::SourceContext *&operation_output,
                                      diagnostics::Failure &operation_failure) -> bool {
            if (!registration) {
                source::Registration read_1;
                if (!games.inspect(project.resource_id, read_1, operation_failure, stop)) {
                    return false;
                }
                registration = std::move(read_1);
                if (registration->id != project.resource_id ||
                    registration->installation.identity != project.identity) {
                    operation_failure = diagnostics::Failure{"identity_mismatch",
                        qcodex::localization::message(
                            "message.playback-controller.the_project_and_registered_game_identities_do_not_match")};
                    return false;
                }
            }
            operation_output = &registration->installation;
            return true;
        };
        result->identity = project.identity;
        result->registration = project.resource_id;
        const bool reuse =
            previous && previous->identity == project.identity && previous->registration == project.resource_id;
        auto geometry_project = project;
        for (auto &object : geometry_project.objects) {
            object.placement_keys.clear();
        }
        geometry_project.clips.clear();
        geometry_project.tracks.clear();
        geometry_project.two_bone_ik.clear();
        geometry_project.camera_keys.clear();
        geometry_project.camera_scene_space = false;
        std::string read_1;
        if (!sequence::canonical_project(geometry_project, read_1, operation_failure)) {
            return false;
        }
        result->scene_key = std::move(read_1);
        std::vector<sequence::ObjectSource> sources;
        sources.reserve(project.objects.size());
        for (const auto &object : project.objects) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            std::string key;
            if (!sequence::canonical_source(object.source, key, operation_failure)) {
                return false;
            }
            auto found = result->bundles.find(key);
            if (found == result->bundles.end()) {
                std::shared_ptr<const composition::ModelDocument> bundle;
                if (reuse && previous->bundles.contains(key)) {
                    bundle = previous->bundles.at(key);
                } else {
                    asset::ModelReadOptions options;
                    options.materials = options.shaders = options.images = true;
                    if (const auto *model = std::get_if<sequence::ModelSource>(&object.source)) {
                        options.allow_unresolved_preview_materials = true;
                        const source::SourceContext *read_2;
                        if (!installation(read_2, operation_failure)) {
                            return false;
                        }
                        catalog::CatalogEntry read_3;
                        if (!catalog.asset((*read_2), model->asset_id, read_3, operation_failure, stop)) {
                            return false;
                        }
                        const auto ref = std::move(read_3).ref;
                        options.lod = model->lod;
                        const source::SourceContext *read_4;
                        if (!installation(read_4, operation_failure)) {
                            return false;
                        }
                        std::shared_ptr<const asset::SourceModel> source;
                        if (!catalog.model_shared((*read_4), ref, source, operation_failure, options, stop)) {
                            return false;
                        }
                        auto native = std::make_shared<composition::ModelDocument>();
                        native->identity = source->identity;
                        native->selection = *model;
                        native->name = source->model.name.value_or(source->model.logical_key);
                        native->logical_key = source->model.logical_key;
                        native->skeleton = source->model.skeleton;
                        composition::ModelPart part;
                        part.source = source;
                        if (native->skeleton && native->skeleton->bind_pose_verified) {
                            part.bone_map.resize(native->skeleton->bones.size());
                            std::iota(part.bone_map.begin(), part.bone_map.end(), 0u);
                        }
                        native->parts.push_back(std::move(part));
                        bundle = std::make_shared<const composition::ModelDocument>(std::move(*native));
                    } else {
                        const auto roster_progress = [&](const composition::RosterProgress &value) {
                            if (progress) {
                                progress(value.message);
                            }
                        };
                        if (const auto *character = std::get_if<composition::CharacterSelection>(&object.source)) {
                            options.lod = character->lod;
                            const source::SourceContext *read_5;
                            if (!installation(read_5, operation_failure)) {
                                return false;
                            }
                            qcodex::composition::ModelDocument read_6;
                            if (!characters.preview(
                                    (*read_5), *character, options, read_6, operation_failure, stop, roster_progress)) {
                                return false;
                            }
                            bundle = std::make_shared<const composition::ModelDocument>(std::move(read_6));
                        } else if (const auto *weapon = std::get_if<composition::WeaponSelection>(&object.source)) {
                            const source::SourceContext *read_7;
                            if (!installation(read_7, operation_failure)) {
                                return false;
                            }
                            qcodex::composition::ModelDocument read_8;
                            if (!weapons.preview(
                                    (*read_7), *weapon, options, read_8, operation_failure, stop, roster_progress)) {
                                return false;
                            }
                            bundle = std::make_shared<const composition::ModelDocument>(std::move(read_8));
                        } else {
                            const source::SourceContext *read_9;
                            if (!installation(read_9, operation_failure)) {
                                return false;
                            }
                            qcodex::composition::ModelDocument read_10;
                            if (!weapons.preview_configuration((*read_9),
                                    std::get<composition::WeaponConfiguration>(object.source),
                                    options,
                                    read_10,
                                    operation_failure,
                                    stop,
                                    roster_progress)) {
                                return false;
                            }
                            bundle = std::make_shared<const composition::ModelDocument>(std::move(read_10));
                        }
                    }
                }
                found = result->bundles.emplace(key, std::move(bundle)).first;
            }
            sources.push_back({object.id, found->second});
        }

        const bool same_scene = reuse && previous->scene_key == result->scene_key;
        if (same_scene) {
            result->scene = previous->scene;
            if (!result->scene->verify(operation_failure)) {
                return false;
            }

        } else {
            qcodex::sequence::Scene read_12;
            if (!sequence::assemble(project, std::move(sources), read_12, operation_failure, stop)) {
                return false;
            }
            auto scene = std::make_shared<const sequence::Scene>(std::move(read_12));
            result->scene = std::move(scene);
        }
        preview::Request request;
        request.origin = preview::EditorOrigin{project.identity, project.resource_id, project_id, epoch, project};
        request.previewer_id = "builtin.preview.model";
        request.max_edge = 0;
        if (progress) {
            progress(
                qcodex::localization::message("message.playback-controller.use_the_current_editor_scene_snapshot"));
        }
        const source::SourceContext *read_13;
        if (!installation(read_13, operation_failure)) {
            return false;
        }
        result->installation = (*read_13);
        qcodex::preview::Session session;
        if (!previews.adopt(
                result->installation, std::move(request), result->scene, session, operation_failure, stop)) {
            return false;
        }
        result->snapshot = session.snapshot();
        if (!result->snapshot) {
            operation_failure = diagnostics::Failure{
                "preview_closed", qcodex::localization::message("message.playback-controller.editor_preview_closed")};
            return false;
        }
        if (progress) {
            progress(qcodex::localization::message(
                "message.playback-controller.restore_animation_and_object_scope_bindings"));
        }
        std::vector<asset::DataDiagnostic> failures;
        for (const auto &clip : project.clips) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (result->animations.contains(clip.animation)) {
                continue;
            }
            if (diagnostics::Failure read_attempt_1_failure; ![&]() -> bool {
                std::shared_ptr<const asset::SourceAnimation> source;
                if (reuse && previous->animations.contains(clip.animation)) {
                    source = previous->animations.at(clip.animation);
                    if (!source->lease->verify(read_attempt_1_failure)) {
                        return false;
                    }

                } else {
                    const source::SourceContext *read_1;
                    if (!installation(read_1, read_attempt_1_failure)) {
                        return false;
                    }
                    catalog::CatalogEntry read_2;
                    if (!catalog.asset((*read_1), clip.animation, read_2, read_attempt_1_failure, stop)) {
                        return false;
                    }
                    const auto ref = std::move(read_2).ref;
                    const source::SourceContext *read_3;
                    if (!installation(read_3, read_attempt_1_failure)) {
                        return false;
                    }
                    std::shared_ptr<const asset::SourceAnimation> read_4;
                    if (!catalog.animation_shared((*read_3), ref, read_4, read_attempt_1_failure, {}, stop)) {
                        return false;
                    }
                    source = std::move(read_4);
                }
                result->animations.emplace(clip.animation, std::move(source));

                return true;
            }()) {
                const auto &attempt_failure = read_attempt_1_failure;
                if (attempt_failure.kind == diagnostics::FailureKind::cancelled ||
                    attempt_failure.code == "source_changed") {
                    operation_failure = attempt_failure;
                    return false;
                }
                failures.push_back({attempt_failure.code, clip.label + ": " + attempt_failure.message});
            }
        }
        std::vector<std::shared_ptr<const asset::SourceAnimation>> animations;
        for (const auto &[key, source] : result->animations) {
            animations.push_back(source);
        }
        auto bound_project = project;
        if (!resolve_hand_bindings(bound_project, animations, catalog, result->installation, operation_failure, stop)) {
            return false;
        }
        auto prepared = sequence::prepare_playback(bound_project, result->scene, animations);
        prepared.diagnostics.insert(prepared.diagnostics.end(), failures.begin(), failures.end());
        for (const auto &source : animations) {
            if (!source->lease->verify(operation_failure)) {
                return false;
            }
        }
        if (!result->scene->verify(operation_failure)) {
            return false;
        }

        auto value = std::make_shared<const sequence::Playback>(std::move(prepared));
        result->audio =
            prepare_sequence_audio(catalog, result->installation, *value, reuse ? &previous->audio : nullptr, stop);
        if (stop.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        result->playback = std::move(value);
        operation_output = std::move(prepared_result);
        return true;
    }
} // namespace qcodex::application
