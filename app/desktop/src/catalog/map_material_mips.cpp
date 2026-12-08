#include "geometry_preview.hpp"
#include "image_upgrade.hpp"
#include "material_inspector.hpp"
#include "tasks/transfer_tasks.hpp"
#include <qcodex/assets/image.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <utility>

namespace qcodex::desktop {
    void MaterialInspector::cancel_map_mips() {
        map_mip_timer.stop();
        ++map_mip_epoch;
        map_mip_task.cancel();
        image_loader->cancel(std::exchange(map_mip_ticket, 0));
        map_mip_busy = false;
        map_mip_planned.reset();
        map_mip_levels.clear();
        unavailable_map_mips.clear();
    }

    void MaterialInspector::schedule_map_mips() {
        if (!map_mips_pinned && !map_mip_busy && map_mip_view && map_mip_base && geometry_host.material_presented() &&
            !map_mip_timer.isActive()) {
            map_mip_timer.start();
        }
    }

    void MaterialInspector::plan_map_mips() {
        if (map_mips_pinned || map_mip_busy || !map_mip_base || !map_mip_view || !geometry.appearance ||
            !geometry.installation || !geometry.preview_source || !geometry_host.scene() ||
            !geometry_host.material_presented()) {
            return;
        }
        if (map_mip_view == map_mip_planned) {
            read_map_mips(map_mip_levels);
            return;
        }

        const auto view = *map_mip_view;
        const auto epoch = map_mip_epoch;
        auto levels = std::make_shared<std::vector<std::uint32_t>>();
        diagnostics::Failure failure;
        if (!executor.launch(jobs::Lane::cpu,
                [scene = geometry_host.scene(), base = map_mip_base, view, levels](std::stop_token stop)
                    -> tasks::Result<void> {
            QCODEX_MEASURE_SCOPE(Desktop::PlanMapMaterialMips);
            *levels = preview::map_material_mip_levels(*scene, *base, view.camera, view.pixel_height, stop);
            if (stop.stop_requested()) {
                return diagnostics::cancellation_failure();
            }
            return {};
        },
                map_mip_task,
                failure,
                [this, epoch, view, levels, dispatch = gui_dispatcher(this)](const jobs::Outcome &outcome) {
            dispatch([this, epoch, view, levels, outcome] {
                if (epoch != map_mip_epoch) {
                    return;
                }
                map_mip_busy = false;
                if (outcome.state == jobs::State::succeeded) {
                    map_mip_planned = view;
                    read_map_mips(std::move(*levels));
                }
            }, [](diagnostics::Failure) {
            });
        })) {
            return;
        }
        map_mip_busy = true;
        std::erase_if(tasks, [](const auto &task) {
            return task.ready();
        });
        tasks.push_back(map_mip_task);
    }

    void MaterialInspector::read_map_mips(std::vector<std::uint32_t> levels) {
        map_mip_levels = std::move(levels);
        if (!geometry.installation || !geometry.preview_source || !geometry.appearance || !geometry_host.material_presented() ||
            geometry.appearance->images.size() != map_mip_levels.size()) {
            return;
        }
        std::vector<preview::MaterialMipTarget> coarser, finer;
        constexpr std::size_t window = 4;
        for (std::uint32_t index = 0; index < map_mip_levels.size(); ++index) {
            const auto mip = map_mip_levels[index];
            const auto &current = geometry.appearance->images[index].description;
            if (mip == UINT32_MAX || !current.map_mip_streamable || !current.selected_mip || mip == *current.selected_mip) {
                unavailable_map_mips.erase(index);
                continue;
            }
            const auto failed = unavailable_map_mips.find(index);
            if (failed != unavailable_map_mips.end()) {
                if (failed->second == mip) {
                    continue;
                }
                unavailable_map_mips.erase(failed);
            }
            const bool upgrade = mip < *current.selected_mip;
            auto &requests = upgrade ? finer : coarser;
            if (requests.size() < window) {
                requests.push_back({index, mip, upgrade && load_images_automatically});
            }
        }
        auto &requests = coarser.empty() ? finer : coarser;
        if (requests.empty()) {
            if (map_mip_view != map_mip_planned) {
                schedule_map_mips();
            }
            return;
        }
        const auto epoch = map_mip_epoch;
        const auto count = requests.size();
        map_mip_ticket = image_loader->start(*geometry.installation,
            geometry.preview_source->asset,
            geometry.source,
            geometry.appearance,
            {},
            0,
            count,
            {},
            [this, epoch](ImageUpgradePatch patch) {
            if (epoch == map_mip_epoch) {
                map_mip_ticket = 0;
                apply_map_mips(epoch, std::move(patch));
            }
        },
            {},
            std::move(requests));
        map_mip_busy = map_mip_ticket != 0;
    }

    void MaterialInspector::apply_map_mips(std::uint64_t epoch, ImageUpgradePatch patch) {
        if (patch.cancelled || patch.failure || geometry.source != patch.source || geometry.appearance != patch.appearance ||
            !geometry.base_prepared || !geometry.base_images || !map_mip_base) {
            map_mip_busy = false;
            return;
        }
        struct Pending {
            std::shared_ptr<asset::AppearanceData> appearance;
            std::shared_ptr<materials::PreparedImageUploads> uploads;
            std::map<std::uint32_t, std::shared_ptr<const asset::ISourceLease>> leases;
        };
        auto pending = std::make_shared<Pending>();
        std::vector<preview::MaterialImageResult> updates;
        for (auto &item : patch.images) {
            const auto &current = patch.appearance->images.at(item.index).description;
            const auto base = map_mip_base->images.at(item.index).description.selected_mip;
            const auto selected = item.usable() ? item.value->image.description.selected_mip : std::nullopt;
            const bool reloads_requested_range = selected && current.selected_mip && base &&
                *selected <= *base && assets::native_payload_complete(item.value->image.description, true) &&
                (item.target_mip < *current.selected_mip ? *selected < *current.selected_mip
                                                        : *selected > *current.selected_mip);
            if (!reloads_requested_range) {
                unavailable_map_mips.insert_or_assign(item.index, item.target_mip);
                continue;
            }
            updates.push_back(std::move(item));
        }
        if (updates.empty()) {
            map_mip_busy = false;
            schedule_map_mips();
            return;
        }

        auto source = geometry.source;
        auto materials = geometry.base_prepared;
        auto uploads = geometry.base_images;
        auto scene = geometry_host.scene();
        pending->leases = map_mip_leases;
        diagnostics::Failure failure;
        if (!executor.launch(jobs::Lane::cpu,
                [source, materials, uploads, pending, appearance = patch.appearance, updates = std::move(updates)](
                    std::stop_token stop) mutable -> tasks::Result<void> {
            QCODEX_MEASURE_SCOPE(Desktop::PrepareMapMipPatch);
            diagnostics::Failure failure;
            if (!source->lease->verify(failure)) {
                return failure;
            }
            pending->appearance = std::make_shared<asset::AppearanceData>(*appearance);
            std::vector<std::uint32_t> changed;
            for (auto &item : updates) {
                pending->leases.insert_or_assign(item.index, item.value->lease);
                pending->appearance->images[item.index] = std::move(item.value->image);
                changed.push_back(item.index);
            }
            auto prepared = std::make_shared<materials::PreparedImageUploads>();
            if (!materials::prepare_image_changes(
                    *materials, *pending->appearance, *uploads, changed, *prepared, failure, stop)) {
                return failure;
            }
            for (const auto &image : prepared->diagnostics) {
                if (std::ranges::find(changed, image.image) != changed.end()) {
                    return diagnostics::Failure{image.diagnostic.code, image.diagnostic.message};
                }
            }
            for (const auto &[_, lease] : pending->leases) {
                if (stop.stop_requested()) {
                    return diagnostics::cancellation_failure();
                }
                if (!lease->verify(failure)) {
                    return failure;
                }
            }
            pending->uploads = std::move(prepared);
            return {};
        },
                map_mip_task,
                failure,
                [this, epoch, pending, source, scene, uploads, appearance = patch.appearance,
                    dispatch = gui_dispatcher(this)](const jobs::Outcome &outcome) {
            dispatch([this, epoch, pending, source, scene, uploads, appearance, outcome] {
                if (epoch != map_mip_epoch) {
                    return;
                }
                map_mip_busy = false;
                if (outcome.state != jobs::State::succeeded || geometry.source != source ||
                    geometry.appearance != appearance || geometry_host.scene() != scene || geometry_host.images() != uploads) {
                    return;
                }
                map_mip_leases = std::move(pending->leases);
                std::vector<std::shared_ptr<const asset::ISourceLease>> leases;
                for (const auto &[_, lease] : map_mip_leases) {
                    leases.push_back(lease);
                }
                geometry_host.publish_images(
                    geometry_host.materials(), std::move(pending->uploads), std::move(pending->appearance), std::move(leases));
            }, [](diagnostics::Failure) {
            });
        })) {
            map_mip_busy = false;
            return;
        }
        tasks.push_back(map_mip_task);
    }
} // namespace qcodex::desktop
