#include <qcodex/localization/message.hpp>
#include "performance.hpp"
#include <qcodex/preview/scene_preparation.hpp>
#include <qcodex/vulkan/command_batch.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/render/camera.hpp>
#include <algorithm>
#include <chrono>
#include <deque>
#include <set>
#include <tuple>

namespace qcodex::preview::performance {
    namespace {
        using records::distribution;
        using Clock = std::chrono::steady_clock;
        std::uint64_t elapsed(Clock::time_point from) {
            return std::uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - from).count());
        }
        struct Slot {
            // Destruction waits for the command owner before releasing query storage.
            std::unique_ptr<vulkan::TimestampIntervals> timestamps;
            vulkan::CommandBatch batch;
            bool used = false;
            explicit Slot(std::shared_ptr<vulkan::Context> context) : batch(context) {
                if (context->info().timestamp_valid_bits) {
                    timestamps = std::make_unique<vulkan::TimestampIntervals>(context, 1);
                }
            }
        };
    } // namespace
    bool transitions(std::shared_ptr<preview::PreparedScene> &visible,
        std::shared_ptr<vulkan::Context> context,
        jobs::Executor &jobs,
        const TransitionMaterials &baseline,
        const std::optional<TransitionMaterials> &changed,
        preview::SceneView source,
        std::shared_ptr<render::StagingBudget> staging,
        const Configuration &config,
        const render::Matrix &initial_view,
        const render::Matrix &initial_inverse,
        const std::array<float, 3> &eye,
        const render::SceneLighting &lighting,
        std::uint32_t flags,
        std::string &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) try {
        if (!visible || !visible->execution().ready() || !visible->execution().fits(source.extent, 3)) {
            operation_failure = diagnostics::Failure{"performance_transition_failed",
                qcodex::localization::message(
                    "message.performance-transitions.transitions_require_a_ready_three_slot_baseline")};
            return false;
        }
        preview::ScenePreparation preparation(jobs);
        std::shared_ptr<preview::PreparedScene> candidate;
        std::vector<std::unique_ptr<Slot>> frame_storage;
        for (std::size_t i = 0; i < 3; ++i) {
            frame_storage.push_back(std::make_unique<Slot>(context));
        }
        struct Flight {
            Slot *slot;
            std::uint64_t submission, generation;
        };
        std::deque<Flight> pending;
        std::uint64_t submission = 0, visible_generation = 0;
        render::Matrix view = initial_view, inverse = initial_inverse;
        auto extent = source.extent;
        std::vector<std::uint64_t> completed, gpu_ids, gpu;
        std::uint64_t requested = 0;
        const auto finish = [&] {
            const auto flight = pending.front();
            pending.pop_front();
            flight.slot->batch.wait();
            completed.push_back(flight.submission);
            if (flight.slot->timestamps) {
                const auto times = flight.slot->timestamps->nanoseconds(0, 1);
                if (times.size() == 1) {
                    gpu.push_back(times[0]);
                    gpu_ids.push_back(flight.submission);
                }
            }
        };
        const auto drain = [&] {
            while (!pending.empty()) {
                finish();
            }
        };
        const auto draw = [&]() -> bool {
            if (pending.size() == 3) {
                finish();
            }
            auto &slot = *frame_storage[submission % 3];
            if (slot.used) {
                slot.batch.restart();
            }
            slot.used = true;
            const auto commands = slot.batch.commands();
            if (slot.timestamps) {
                slot.timestamps->reset(commands);
                slot.timestamps->begin(commands, 0);
                ++requested;
            }
            if (candidate) {
                if (!candidate->execution().record_uploads(
                        commands, std::uint32_t(submission % 3), operation_failure)) {
                    return false;
                }
            }
            if (qcodex::render::PassStatistics validated_value; !visible->record(commands,
                    std::uint32_t(submission % 3),
                    render::FrameSnapshot{
                        view, inverse, eye, {}, {}, render::SurfaceMode::lit, lighting, flags, nullptr},
                    validated_value,
                    operation_failure)) {
                return false;
            }
            if (slot.timestamps) {
                slot.timestamps->end(commands, 0);
            }
            slot.batch.submit();
            pending.push_back({&slot, ++submission, visible_generation});
            return true;
        };
        // Establish an actual submitted visible baseline before replacing it.
        if (!draw()) {
            return false;
        }

        drain();
        completed.clear();
        gpu_ids.clear();
        gpu.clear();
        requested = 0;
        std::vector<records::Transition> events;
        std::uint64_t cancelled = 0;
        const auto settle = [&](std::string_view event,
                                VkExtent2D target,
                                bool interrupt,
                                const TransitionMaterials &inputs,
                                bool reuse = false) -> bool {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto start = Clock::now();
            auto previous = start;
            const auto old_generation = visible_generation;
            if (extent.width != target.width || extent.height != target.height) {
                const auto ratio = (float(extent.width) / extent.height) / (float(target.width) / target.height);
                for (const auto i : {0, 4, 8, 12}) {
                    view[i] *= ratio;
                }
                const auto inverted = render::inverse(view);
                if (!inverted) {
                    operation_failure =
                        diagnostics::Failure{"performance_transition_failed", "Transition camera is not invertible"};
                    return false;
                }
                inverse = *inverted;
                extent = target;
            }
            auto frame = source;
            frame.extent = target;
            frame.values.view_projection = view;
            frame.values.inverse_view_projection = inverse;
            // A real source reopen starts fresh upload ownership. The shader cache
            // is still shared; no fabricated copies or artificial delays are used.
            const auto ticket = preparation.begin(
                {context, inputs.geometry, inputs.images, std::move(frame), 3, staging, reuse ? visible : nullptr});
            const auto first_submission = submission + 1;
            std::uint64_t old_frames = 0, new_frames = 0, backend_ns = 0, first_visible_ns = 0;
            render::UploadStatistics uploads;
            std::vector<std::uint64_t> intervals, cpu;
            completed.clear();
            gpu_ids.clear();
            gpu.clear();
            requested = 0;
            for (;;) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (Clock::now() - start > std::chrono::seconds(180)) {
                    operation_failure = diagnostics::Failure{"performance_transition_failed",
                        qcodex::localization::message(
                            "message.performance-transitions.performance_transition_exceeded_180_seconds")};
                    return false;
                }
                const auto callback = Clock::now();

                std::optional<qcodex::preview::ScenePreparation::Result> preparation_result;
                if (!preparation.collect(preparation_result, operation_failure)) {
                    return false;
                }
                if (auto ready = std::move(preparation_result)) {
                    if (ready->ticket != ticket) {
                        operation_failure = diagnostics::Failure{"performance_transition_failed",
                            qcodex::localization::message(
                                "message.performance-transitions.an_obsolete_preparation_escaped_its_ticket")};
                        return false;
                    }
                    candidate = std::move(ready->viewport);
                    backend_ns = elapsed(start);
                }

                if (candidate && candidate->execution().ready()) {
                    drain();
                    if (preparation.ticket() != ticket) {
                        operation_failure = diagnostics::Failure{"performance_transition_failed",
                            qcodex::localization::message(
                                "message.performance-transitions.an_obsolete_upload_attempted_publication")};
                        return false;
                    }
                    uploads = candidate->execution().upload_statistics();
                    visible = std::move(candidate);
                    visible_generation = ticket;
                }
                if (!draw()) {
                    return false;
                }

                cpu.push_back(elapsed(callback));
                const auto now = Clock::now();
                intervals.push_back(
                    std::uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(now - previous).count()));
                previous = now;
                if (visible_generation == ticket) {
                    ++new_frames;
                    if (interrupt) {
                        operation_failure = diagnostics::Failure{"performance_transition_failed",
                            qcodex::localization::message(
                                "message.performance-transitions.cancellation_input_was_published_before_its_first_upload_could_be_interrupted")};
                        return false;
                    }
                    first_visible_ns = elapsed(start);
                    break;
                }
                if (visible_generation != old_generation) {
                    operation_failure = diagnostics::Failure{"performance_transition_failed",
                        qcodex::localization::message(
                            "message.performance-transitions.an_incomplete_transition_replaced_its_visible_baseline")};
                    return false;
                }
                ++old_frames;
                if (candidate) {
                    uploads = candidate->execution().upload_statistics();
                    if (interrupt && uploads.chunks) {
                        preparation.cancel();
                        candidate->execution().cancel_upload_preparation();
                        ++cancelled;
                        break;
                    }
                }
            }
            // Copied resources and query pools remain alive through their actual
            // fences, including the deliberately cancelled candidate.
            drain();
            if (interrupt) {
                candidate.reset();
            }
            const bool complete = completed.size() == requested && completed == gpu_ids;
            std::vector<records::Program> programs;
            std::set<std::tuple<std::string, std::string, std::string>> unique;
            for (const auto &mesh : inputs.geometry->meshes) {
                if (mesh.material) {
                    const auto &key = mesh.material->program->description.key;
                    if (unique.emplace(key.algorithm, key.program, key.variant).second) {
                        programs.push_back({key.algorithm, key.program, key.variant});
                    }
                }
            }
            records::Transition result;
            result.event = event;
            result.programs = std::move(programs);
            result.material_inputs = glz::raw_json{inputs.projection_json};
            result.width = target.width;
            result.height = target.height;
            result.measurement = {elapsed(start),
                ticket,
                visible_generation,
                !interrupt,
                old_frames,
                new_frames,
                backend_ns,
                interrupt ? std::nullopt : std::optional(first_visible_ns),
                distribution(intervals),
                distribution(cpu),
                completed.size(),
                requested,
                complete,
                distribution(gpu),
                first_submission,
                submission,
                uploads.bytes,
                uploads.chunks,
                cancelled};
            events.push_back(std::move(result));
            return true;
        };
        if (!settle("same_asset_reopen", extent, false, baseline)) {
            return false;
        }

        if (!settle("cancel_after_first_upload", extent, true, baseline)) {
            return false;
        }

        if (!settle("latest_source_after_cancel", extent, false, baseline)) {
            return false;
        }

        if (changed) {
            if (!settle("editable_material_or_variant_change", extent, false, *changed, true)) {
                return false;
            }

            if (!settle("restore_materials", extent, false, baseline, true)) {
                return false;
            }
        }
        auto sizes = config.resize_extents;
        sizes.push_back(source.extent);
        for (const auto size : sizes) {
            if (size.width != extent.width || size.height != extent.height) {
                if (!settle("resize", size, false, baseline)) {
                    return false;
                }
            }
        }
        records::TransitionsReport report;
        report.configuration = config.normalized;
        report.events = std::move(events);
        return records::write(report, operation_output, operation_failure);

    } catch (const vulkan::Error &error) {
        operation_failure = vulkan::failure(error);
        return false;
    }
} // namespace qcodex::preview::performance
