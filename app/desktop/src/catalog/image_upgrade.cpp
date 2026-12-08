#include <qcodex/diagnostics/log.hpp>
#include <stdexcept>
#include "image_upgrade.hpp"
#include "tasks/transfer_tasks.hpp"
#include "localization/message.hpp"
#include <qcodex/preview/service.hpp>
#include <qcodex/localization/message.hpp>
#include <algorithm>

namespace qcodex::desktop {
    struct ImageUpgradeLoader::Batch {
        std::uint64_t id;
        jobs::Task<preview::MaterialImagePatch> task;
        std::unique_ptr<NotificationUpdates> updates;
        Progress progress;
        std::shared_ptr<application::Notification> observation;
    };
    ImageUpgradeLoader::ImageUpgradeLoader(const preview::Service &service, QObject *parent)
        : QObject(parent), service(service) {}
    ImageUpgradeLoader::~ImageUpgradeLoader() {
        for (const auto &task : tasks) {
            task.cancel();
        }
        for (const auto &task : tasks) {
            task.wait();
        }
    }
    std::uint64_t ImageUpgradeLoader::start(source::SourceContext installation,
        asset::AssetRef owner,
        std::shared_ptr<const asset::SourceReceipt> source,
        std::shared_ptr<const asset::AppearanceData> appearance,
        std::shared_ptr<application::Notification> observation,
        std::size_t settled,
        std::size_t total,
        Progress progress,
        Completion completion,
        const std::set<std::uint32_t> &skip,
        std::vector<preview::MaterialMipTarget> targets) {
        if (!source || !appearance) {
            throw std::invalid_argument("Image upgrade requires a retained source document");
        }
        std::vector<std::uint32_t> candidates;
        if (targets.empty()) {
            candidates = preview::material_image_candidates(*appearance, skip, concurrency);
        } else {
            targets.resize(std::min(targets.size(), concurrency));
            for (const auto &target : targets) {
                candidates.push_back(target.index);
            }
        }
        if (candidates.empty()) {
            return 0;
        }
        std::erase_if(tasks, [](const auto &task) {
            return task.ready();
        });
        auto task = service.start_material_images({installation,
            owner,
            source,
            appearance,
            concurrency,
            skip,
            [observation, appearance, candidates, settled](std::size_t position, const asset::StreamProgress &value) {
            if (observation) {
                observe_stream(observation,
                    settled + position,
                    appearance->images[candidates[position]].description.logical_key,
                    value);
            }
        },
            [observation, settled, total](std::size_t completed, std::size_t) {
            if (observation) {
                observation->UpdateProgress({"read", {}, "items", settled + completed, total});
            }
        },
            std::move(targets)});
        if (observation) {
            observe_job(observation, task.view());
        }
        const auto id = task.id();
        auto batch = std::make_shared<Batch>(id, task, nullptr, progress, observation);
        if (progress && observation) {
            batch->updates =
                std::make_unique<NotificationUpdates>(this, [weak = std::weak_ptr(batch), progress](const auto &) {
                if (const auto batch = weak.lock()) {
                    const auto value = batch->observation->Snapshot().progress;
                    progress(value.completed, value.total.value_or(0));
                }
            }, observation->Snapshot().id);
            const auto value = observation->Snapshot().progress;
            progress(value.completed, value.total.value_or(0));
        }
        tasks.push_back(task.view());
        batches.push_back(batch);
        consume_gui(task,
            this,
            [this, batch, source, appearance, candidates, settled, completion = std::move(completion)](
                tasks::Result<preview::MaterialImagePatch> result) mutable {
            if (batch->observation) {
                for (std::size_t index = 0; index < candidates.size(); ++index) {
                    batch->observation->ResourceFinished(settled + index);
                }
            }
            std::erase(batches, batch);
            ImageUpgradePatch patch{source, appearance};
            if (result.has_value()) {
                patch = std::move(result).value();
            } else if (result.error().kind == diagnostics::FailureKind::cancelled) {
                patch.cancelled = true;
            } else {
                QCODEX_LOG_ERROR("Desktop.MaterialImages", result.error());
                patch.failure = asset::DataDiagnostic{result.error().code, result.error().message};
            }
            batch->updates.reset();
            if (batch->progress && batch->observation) {
                const auto value = batch->observation->Snapshot().progress;
                batch->progress(value.completed, value.total.value_or(0));
            }
            if (completion) {
                completion(std::move(patch));
            }
        });
        return id;
    }
    void ImageUpgradeLoader::cancel(std::uint64_t id) {
        for (const auto &batch : batches) {
            if (batch->id == id) {
                batch->task.cancel();
            }
        }
    }
    void ImageUpgradeLoader::set_concurrency(std::uint32_t count) {
        concurrency = std::clamp(count, 1u, 32u);
    }
}
