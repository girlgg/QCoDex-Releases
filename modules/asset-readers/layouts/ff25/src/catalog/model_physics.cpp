#include "model_physics.hpp"
#include "occurrence.hpp"
#include "../native/physics_asset.hpp"
#include "../native/model_record.hpp"
#include <qcodex/asset_readers/iw_fastfile/structured_data.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>
#include <format>

namespace qcodex::asset_readers::ff25::catalog_detail {
    namespace ff = native::fastfile;
    namespace {
        using ff::zone::View;
        using iw_fastfile::data_word;

        bool bytes_at(const ff::PackageGraph &graph,
            View view,
            std::size_t offset,
            std::size_t size,
            ff::ByteSpan &bytes,
            diagnostics::Failure &failure) {
            View range;
            return graph.subview(view, offset, size, range, failure) && graph.bytes(range, bytes, failure);
        }

        /** @brief 反查已核验视图的当前目录发生项，按真实区域和源版本核对全部候选。 */
        bool occurrence_ref(const ff::PackageGraph &graph,
            View view,
            std::uint32_t kind,
            std::uint32_t hash,
            const catalog::IReferences &references,
            std::optional<asset::AssetRef> &output,
            diagnostics::Failure &failure) {
            if (!graph.asset_reference(view, output, failure)) {
                return false;
            }
            if (output) {
                return true;
            }
            const ff::LoadedZone *owner;
            if (!graph.origin(view, owner, failure)) {
                return false;
            }
            const auto records = owner->session->records();
            const auto record = std::ranges::find_if(records, [&](const ff::zone::Record &item) {
                return item.kind == kind && item.header && item.header->owner == view.owner &&
                    item.header->allocation == view.allocation && item.header->offset == view.offset;
            });
            if (record == records.end() || !record->name_key) {
                return true;
            }
            catalog::CatalogQuery query;
            query.type_ids = {std::format("native:25:{:08x}", hash)};
            query.source_paths = {owner->source.path};
            query.name_key =
                catalog::NameKeyFilter{"asset", std::format("{:016x}", *record->name_key & ff::zone::name_mask), 63};
            do {
                catalog::CatalogPage page;
                if (!references.query(page, failure, query)) {
                    return false;
                }
                for (const auto &entry : page.entries) {
                    const auto &candidate = entry.ref;
                    Occurrence actual;
                    if (!occurrence(candidate, actual, failure)) {
                        return false;
                    }
                    if (actual.ordinal != record->ordinal || actual.region != owner->region ||
                        candidate.source_revision != owner->source.input_sha256 ||
                        candidate.reader_revision != owner->source.reader_revision ||
                        io::path_key(candidate.source_path) != io::path_key(owner->source.path)) {
                        continue;
                    }
                    if (output && *output != candidate) {
                        failure = {"ambiguous_dependency", "FF25 collision view matches multiple source occurrences"};
                        return false;
                    }
                    output = candidate;
                }
                query.cursor = std::move(page.next_cursor);
            } while (query.cursor);
            return true;
        }

        void retain(asset::SourceReceipt &receipt, const asset::AssetRef &ref) {
            if (std::ranges::find(receipt.dependencies, ref) == receipt.dependencies.end()) {
                receipt.dependencies.push_back(ref);
            }
        }
    }

    bool physics_contents(const ff::PackageGraph &graph,
        View header,
        asset::ModelPhysics &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const ff::LoadedZone *owner;
        if (!graph.origin(header, owner, failure)) {
            return false;
        }
        const auto &configuration = *owner->session->wire_body().model_layouts;
        if (!configuration.physics_asset_failure.code.empty()) {
            failure = configuration.physics_asset_failure;
            return false;
        }
        const auto &layouts = configuration.physics_asset;
        const auto &payload_layout = layouts.array("payload");
        ff::ByteSpan root;
        if (!bytes_at(graph, header, 0, layouts.root.size, root, failure)) {
            return false;
        }
        const auto size = data_word(root.subspan(*payload_layout.count_at, 4));
        std::optional<View> payload;
        if (!graph.resolve(header, payload_layout.slot, payload, failure)) {
            return false;
        }
        if (!payload || !size) {
            failure = {"unsupported_content", "FF25 collision asset has no local geometry payload"};
            return false;
        }
        ff::ByteSpan bytes;
        return bytes_at(graph, *payload, 0, size, bytes, failure) &&
            native::read_physics_asset(bytes,
                configuration.physics_tag0,
                static_cast<std::uint32_t>(data_word(root.subspan(*layouts.array("array_18").count_at, 4))),
                static_cast<std::uint32_t>(data_word(root.subspan(*layouts.array("array_10").count_at, 4))),
                output,
                failure,
                stop);
    }

    bool model_physics(const ff::PackageGraph &graph,
        View model,
        const asset::SkeletonData *skeleton,
        const catalog::IReferences &references,
        asset::SourceReceipt &receipt,
        std::shared_ptr<const asset::ModelPhysics> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const ff::LoadedZone *owner;
        if (!graph.origin(model, owner, failure)) {
            return false;
        }
        const auto &layouts = *owner->session->wire_body().model_layouts;
        if (!layouts.physics_asset_failure.code.empty()) {
            failure = layouts.physics_asset_failure;
            return false;
        }
        std::optional<View> descriptor;
        if (!graph.resolve(model, layouts.model.at("physics"), descriptor, failure)) {
            return false;
        }
        if (!descriptor) {
            return true;
        }
        const auto &collision = layouts.physics_asset.model_collision;
        ff::ByteSpan bytes;
        if (!bytes_at(graph, *descriptor, 0, collision.record.size, bytes, failure)) {
            return false;
        }
        const auto selector = bytes[collision.record.at("selector")];
        const bool ragdoll = selector == collision.ragdoll_selector;
        std::optional<View> target;
        if (!graph.asset_field(
                *descriptor, collision.record.at("source"), collision.source_kind(selector), target, failure)) {
            return false;
        }
        if (!target) {
            return true;
        }

        const auto read = [&](View view, asset::ModelPhysics &physics, diagnostics::Failure &issue) {
            std::optional<asset::AssetRef> ref;
            if (!occurrence_ref(graph, view, collision.physics_kind, 0xfc868746, references, ref, issue)) {
                return false;
            }
            if (!ref) {
                issue = {"unbound_collision_source", "Collision target has no verified directory occurrence"};
                return false;
            }
            if (!physics_contents(graph, view, physics, issue, stop)) {
                return false;
            }
            physics.source = std::move(*ref);
            return true;
        };
        asset::ModelPhysics physics;
        if (!ragdoll) {
            if (!read(*target, physics, failure)) {
                return false;
            }
            if (skeleton) {
                native::align_physics(*skeleton, physics);
            }
        } else {
            std::optional<asset::AssetRef> relation;
            if (!occurrence_ref(graph, *target, collision.ragdoll_kind, 0x43378c48, references, relation, failure)) {
                return false;
            }
            const ff::LoadedZone *ragdoll_owner;
            if (!graph.origin(*target, ragdoll_owner, failure)) {
                return false;
            }
            const auto &profile = *ragdoll_owner->session->wire_body().model_layouts;
            if (!profile.physics_asset_failure.code.empty()) {
                failure = profile.physics_asset_failure;
                return false;
            }
            const auto &ragdoll_layout = profile.physics_asset.ragdoll;
            const auto *record = target->size == ragdoll_layout.cod25.size ? &ragdoll_layout.cod25
                : target->size == ragdoll_layout.extended.size             ? &ragdoll_layout.extended
                : target->size == ragdoll_layout.compact_bound_size        ? &ragdoll_layout.root
                                                                           : nullptr;
            if (!relation || !record) {
                failure = {"unbound_collision_source", "Ragdoll source or its collision slots are unverified"};
                return false;
            }
            struct Candidate {
                asset::ModelPhysics physics;
                bool matches_skeleton;
            };
            std::vector<Candidate> candidates;
            std::optional<diagnostics::Failure> source_failure;
            for (const auto field : {"collision_a", "collision_b"}) {
                std::optional<View> child;
                diagnostics::Failure issue;
                asset::ModelPhysics candidate;
                if (!graph.asset_field(
                        *target, record->at(field), profile.physics_asset.model_collision.physics_kind, child, issue) ||
                    (child && !read(*child, candidate, issue))) {
                    if (issue.kind == diagnostics::FailureKind::cancelled || issue.code == "source_changed") {
                        failure = std::move(issue);
                        return false;
                    }
                    if (!source_failure) {
                        source_failure = std::move(issue);
                    }
                    continue;
                }
                if (child && std::ranges::none_of(candidates, [&](const Candidate &existing) {
                    return existing.physics.source == candidate.source;
                })) {
                    const bool matches_skeleton = skeleton && native::align_physics(*skeleton, candidate);
                    candidates.push_back({std::move(candidate), matches_skeleton});
                }
            }
            const auto aligned = [](const Candidate &candidate) {
                return candidate.physics.model_from_physics.has_value();
            };
            auto selected = std::ranges::find_if(candidates, aligned);
            if (selected != candidates.end()) {
                if (std::ranges::any_of(selected + 1, candidates.end(), aligned)) {
                    failure = {"ambiguous_collision_pose", "Multiple ragdoll sources match the model reference pose"};
                    return false;
                }
            } else {
                if (source_failure) {
                    failure = std::move(*source_failure);
                    return false;
                }
                if (candidates.empty()) {
                    return true;
                }
                if (candidates.size() == 1) {
                    selected = candidates.begin();
                } else if (candidates[0].matches_skeleton != candidates[1].matches_skeleton) {
                    // 原生骨骼键只核验归属，可单独检查；没有共同参考坐标时不启用叠加。
                    selected = candidates.begin() + (candidates[1].matches_skeleton ? 1 : 0);
                } else {
                    const auto &first = candidates[0].physics.source;
                    const auto &second = candidates[1].physics.source;
                    failure = {"unsupported_collision_pose",
                        std::format("Ragdoll collision sources {} and {} have no unique model binding",
                            first.native_key.value_or(first.asset_id),
                            second.native_key.value_or(second.asset_id))};
                    return false;
                }
            }
            for (const auto &candidate : candidates) {
                retain(receipt, candidate.physics.source);
            }
            physics = std::move(selected->physics);
            retain(receipt, *relation);
            physics.ragdoll = std::move(relation);
        }
        retain(receipt, physics.source);
        output = std::make_shared<const asset::ModelPhysics>(std::move(physics));
        return true;
    }
}
