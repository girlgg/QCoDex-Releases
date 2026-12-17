#include <qcodex/serialization/json.hpp>
#include <qcodex/localization/message.hpp>
#include "performance.hpp"
#include "capture_settings.hpp"
#include <qcodex/animation/animation.hpp>
#include <qcodex/animation/skinning.hpp>
#include <qcodex/vulkan/command_batch.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <deque>
#include <numbers>
namespace qcodex::preview::performance::documents {
    /// @brief 性能请求的固定配置；材质变更保留原始子文档，交由捕获配置解析器独立核验。
    struct Configuration {
        std::string schema;
        std::uint32_t width = 1920, height = 1080, msaa_samples = 4, warmup_frames = 120, sample_frames = 600,
                      repeats = 3;
        std::string workload = "steady";
        std::optional<std::uint32_t> cpu_workers, backend_workers;
        std::optional<std::string> animation_asset, animation_mode;
        std::vector<std::array<std::uint32_t, 2>> resize_extents;
        std::optional<glz::raw_json> material_change;
    };
    struct ReadOptions : serialization::JsonReadOptions {
        constexpr ReadOptions() {
            error_on_unknown_keys = true;
        }
    };
}
template<> struct glz::meta<qcodex::preview::performance::documents::Configuration> {
    using T = qcodex::preview::performance::documents::Configuration;
    static constexpr auto read_extents = [](T &value, glz::raw_json_view raw, glz::context &context) {
        std::vector<std::array<glz::raw_json_view, 2>> tokens;
        if (const auto error = glz::read<qcodex::serialization::JsonReadOptions{}>(tokens, raw.str); error) {
            context.error = error.ec;
            return;
        }
        std::vector<std::array<std::uint32_t, 2>> extents;
        for (const auto &axes : tokens) {
            std::array<std::uint32_t, 2> extent;
            for (std::size_t index = 0; index < extent.size(); ++index) {
                if (!qcodex::serialization::read_integer(axes[index], extent[index], context)) {
                    return;
                }
            }
            extents.push_back(extent);
        }
        value.resize_extents = std::move(extents);
    };
    // warmup=0 合法；沿用原协议的无符号词法约束，不把 -0 当作省略或零帧。
    static constexpr auto read_warmup = [](T &value, glz::raw_json_view raw, glz::context &context) {
        const auto begin = raw.str.find_first_not_of(" \t\r\n");
        if (begin != raw.str.npos && raw.str[begin] == '-') {
            context.error = glz::error_code::parse_number_failure;
            return;
        }
        qcodex::serialization::read_integer(raw, value.warmup_frames, context);
    };
    static constexpr auto value = glz::object("schema",
        &T::schema,
        "width",
        qcodex::serialization::IntegerField<&T::width>::value,
        "height",
        qcodex::serialization::IntegerField<&T::height>::value,
        "msaa_samples",
        qcodex::serialization::IntegerField<&T::msaa_samples>::value,
        "warmup_frames",
        glz::custom<read_warmup, &T::warmup_frames>,
        "sample_frames",
        qcodex::serialization::IntegerField<&T::sample_frames>::value,
        "repeats",
        qcodex::serialization::IntegerField<&T::repeats>::value,
        "workload",
        &T::workload,
        "cpu_workers",
        qcodex::serialization::IntegerField<&T::cpu_workers>::value,
        "backend_workers",
        qcodex::serialization::IntegerField<&T::backend_workers>::value,
        "animation_asset",
        &T::animation_asset,
        "animation_mode",
        &T::animation_mode,
        "resize_extents",
        glz::custom<read_extents, &T::resize_extents>,
        "material_change",
        &T::material_change);
    static constexpr bool requires_key(std::string_view key, bool) {
        return key == "schema";
    }
};
namespace qcodex::preview::performance {
    namespace {
        using records::distribution;
        using Clock = std::chrono::steady_clock;
        std::uint64_t ns(Clock::time_point from) {
            return std::uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - from).count());
        }
        diagnostics::Failure invalid(localization::Text text) {
            return diagnostics::Failure{"invalid_performance_settings", text};
        }
        struct Measurements {
            std::uint64_t continuous = 0, transformed = 0;
            std::vector<std::uint64_t> cpu, record, submit, wait, gpu, pose, submissions, gpu_submissions;
            std::uint64_t completed = 0, requested = 0, draws = 0, triangles = 0, dispatches = 0, updates = 0,
                          changed = 0;
        };
        struct Playback {
            const asset::SourceModel &model;
            const asset::SourceAnimation &source;
            animation::Binding binding;
            asset::AnimPlaybackMode mode;
            std::vector<asset::BoneTransform> reference;
            std::optional<pipeline::GeometryPose> previous;
            records::Playback metadata;
            Playback(
                const asset::SourceModel &model, const asset::SourceAnimation &source, asset::AnimPlaybackMode mode)
                : model(model), source(source), mode(mode) {}
            static bool open(const preview::Snapshot &snapshot,
                const asset::SourceAnimation &input,
                asset::AnimPlaybackMode mode,
                std::unique_ptr<Playback> &operation_output,
                diagnostics::Failure &operation_failure) {
                const auto *source = std::get_if<std::shared_ptr<const asset::SourceModel>>(&snapshot.source);
                if (!source) {
                    operation_failure = invalid(localization::message(
                        "message.performance.playback_requires_a_native_model_and_its_explicit_animation_source"));
                    return false;
                }
                auto value = std::unique_ptr<Playback>(new Playback(**source, input, mode));
                if (!value->initialize(operation_failure)) {
                    return false;
                }

                operation_output = std::move(value);
                return true;
            }
            bool initialize(diagnostics::Failure &operation_failure) {
                if (!source.data.validate(operation_failure)) {
                    return false;
                }

                if (!source.lease->verify(operation_failure)) {
                    return false;
                }

                const auto &document = source.data.animation;
                if (model.identity != source.identity || !model.model.skeleton ||
                    !model.model.skeleton->bind_pose_verified) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.performance.playback_requires_matching_game_identities_and_a_verified_model_skeleton"));
                    return false;
                }
                if (!document.numframes ||
                    std::ranges::any_of(document.streams,
                        [](const auto &stream) {
                    return !stream.loaded;
                }) ||
                    std::ranges::find(document.capabilities.playback_modes, mode) ==
                        document.capabilities.playback_modes.end()) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.performance.playback_animation_streams_or_requested_mode_are_unavailable"));
                    return false;
                }
                if (!model.model.skeleton->validate(operation_failure)) {
                    return false;
                }

                binding = animation::bind(document, *model.model.skeleton);
                if (!binding.identifier_hits) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.performance.playback_has_no_exact_animation_identifier_matches"));
                    return false;
                }
                for (const auto &bone : model.model.skeleton->bones) {
                    reference.push_back(bone.reference_world);
                }
                metadata = {source.asset.asset_id,
                    source.input_sha256,
                    source.reader_revision,
                    binding.identifier_hits,
                    binding.misses.size(),
                    reference.size()};
                return true;
            }
            bool frame(std::uint64_t index,
                pipeline::GeometryPose &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) {
                const auto &document = source.data.animation;
                const auto position =
                    float(std::fmod((double(index) / 120) * double(document.framerate), double(document.numframes)));
                animation::Sample sampled;
                if (!animation::sample_at(document, position, sampled, operation_failure)) {
                    return false;
                }
                qcodex::animation::Pose evaluated;
                if (!animation::evaluate(*model.model.skeleton, binding, sampled, mode, evaluated, operation_failure)) {
                    return false;
                }
                return prepare_skeleton_pose(
                    *model.model.skeleton, evaluated.worlds, operation_output, operation_failure, stop);
            }
        };
        struct Slot {
            std::unique_ptr<vulkan::TimestampIntervals> timestamps;
            std::unique_ptr<vulkan::CommandBatch> batch;
            bool used = false;
            explicit Slot(std::shared_ptr<vulkan::Context> context)
                : batch(std::make_unique<vulkan::CommandBatch>(context)) {
                if (context->info().timestamp_valid_bits) {
                    timestamps = std::make_unique<vulkan::TimestampIntervals>(context, 1);
                }
            }
        };
    } // namespace
    bool read(std::string_view text, Configuration &output, diagnostics::Failure &failure) {
        documents::Configuration doc;
        if (const auto error = glz::read<documents::ReadOptions{}>(doc, text); error) {
            failure = invalid(glz::format_error(error, text));
            return false;
        }
        if (doc.schema != "qcodex.performance/1") {
            failure = invalid(localization::message("message.performance.unknown_performance_configuration_version"));
            return false;
        }
        Configuration out;
        out.width = doc.width;
        out.height = doc.height;
        out.samples = doc.msaa_samples;
        out.warmup = doc.warmup_frames;
        out.frames = doc.sample_frames;
        out.repeats = doc.repeats;
        if (!out.width || out.width > 8192 || !out.height || out.height > 8192 || out.warmup > 60000 || !out.frames ||
            out.frames > 60000 || !out.repeats || out.repeats > 10 ||
            (doc.cpu_workers && (!*doc.cpu_workers || *doc.cpu_workers > 32)) ||
            (doc.backend_workers && (!*doc.backend_workers || *doc.backend_workers > 2))) {
            failure =
                invalid(localization::message("message.performance.performance_integer_is_outside_its_declared_range"));
            return false;
        }
        if (out.samples != 1 && out.samples != 4) {
            failure = invalid(localization::message("message.performance.performance_msaa_must_be_1_or_4"));
            return false;
        }
        if (doc.workload == "steady") {
            out.workload = Workload::steady;
        } else if (doc.workload == "orbit") {
            out.workload = Workload::orbit;
        } else if (doc.workload == "playback") {
            out.workload = Workload::playback;
        } else if (doc.workload == "shared_device") {
            out.workload = Workload::shared_device;
        } else if (doc.workload == "transitions") {
            out.workload = Workload::transitions;
        } else {
            failure = invalid(localization::message("message.performance.unknown_performance_workload"));
            return false;
        }
        out.cpu_workers = doc.cpu_workers;
        out.backend_workers = doc.backend_workers;
        if (doc.resize_extents.size() > 8) {
            failure = invalid(localization::message("message.performance.invalid_resize_workload_extents"));
            return false;
        }
        for (const auto &extent : doc.resize_extents) {
            if (!extent[0] || extent[0] > 8192 || !extent[1] || extent[1] > 8192) {
                failure = invalid(localization::message("message.performance.invalid_resize_workload_extent"));
                return false;
            }
            out.resize_extents.push_back({extent[0], extent[1]});
        }
        if (out.workload != Workload::transitions && !out.resize_extents.empty()) {
            failure =
                invalid(localization::message("message.performance.resize_inputs_require_the_transitions_workload"));
            return false;
        }
        if (doc.material_change) {
            if (out.workload != Workload::transitions) {
                failure = invalid(
                    localization::message("message.performance.material_changes_require_the_transitions_workload"));
                return false;
            }
            CaptureSettings change;
            if (!read_capture_settings(doc.material_change->str, change, failure)) {
                failure.code = "invalid_performance_settings";
                return false;
            }
            if (change.raw_outputs) {
                failure = invalid(localization::message(
                    "message.performance.performance_material_changes_cannot_request_raw_outputs"));
                return false;
            }
            if (change.overrides.empty()) {
                failure = invalid(localization::message(
                    "message.performance.material_transition_requires_explicit_editable_overrides"));
                return false;
            }
            out.material_change_json = doc.material_change->str;
        }
        out.animation_asset = doc.animation_asset.value_or(std::string{});
        if (doc.animation_mode) {
            if (*doc.animation_mode == "additive") {
                out.animation_mode = asset::AnimPlaybackMode::additive;
            } else if (*doc.animation_mode == "lerp_to_target") {
                out.animation_mode = asset::AnimPlaybackMode::lerp_to_target;
            } else if (*doc.animation_mode == "relative_rotation") {
                out.animation_mode = asset::AnimPlaybackMode::relative_rotation;
            } else {
                failure = invalid(localization::message("message.performance.unknown_animation_playback_mode"));
                return false;
            }
        }
        if (out.workload == Workload::playback ? out.animation_asset.empty() || !out.animation_mode
                                               : doc.animation_asset.has_value() || out.animation_mode.has_value()) {
            failure = invalid(localization::message(
                "message.performance.playback_requires_explicit_animation_asset_and_animation_mode_other_workloads_reject_them"));
            return false;
        }
        out.normalized.width = out.width;
        out.normalized.height = out.height;
        out.normalized.msaa_samples = out.samples;
        out.normalized.warmup_frames = out.warmup;
        out.normalized.sample_frames = out.frames;
        out.normalized.repeats = out.repeats;
        out.normalized.workload = doc.workload;
        out.normalized.cpu_workers = doc.cpu_workers;
        out.normalized.backend_workers = doc.backend_workers;
        if (!out.animation_asset.empty()) {
            out.normalized.animation_asset = out.animation_asset;
        }
        out.normalized.animation_mode = doc.animation_mode;
        if (doc.material_change) {
            out.normalized.material_change = *doc.material_change;
        }
        out.normalized.resize_extents = std::move(doc.resize_extents);
        output = std::move(out);
        return true;
    }

    bool measure(std::span<preview::PreparedScene *> renderers,
        std::shared_ptr<vulkan::Context> context,
        const Configuration &config,
        const preview::Snapshot &snapshot,
        std::shared_ptr<const asset::SourceAnimation> animation,
        const pipeline::SceneGeometry &geometry,
        const render::Matrix &view,
        const render::Matrix &inverse,
        const std::array<float, 3> &eye,
        const render::SceneLighting &lighting,
        std::uint32_t flags,
        std::string &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) try {
        if (renderers.size() != (config.workload == Workload::shared_device ? 2u : 1u)) {
            operation_failure = invalid(
                qcodex::localization::message("message.performance.performance_viewport_count_differs_from_workload"));
            return false;
        }
        std::unique_ptr<Playback> playback;
        if (config.workload == Workload::playback) {
            if (!animation || !config.animation_mode) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.performance.playback_requires_a_native_model_and_its_explicit_animation_source"));
                return false;
            }
            std::unique_ptr<Playback> read_1;
            if (!Playback::open(snapshot, *animation, *config.animation_mode, read_1, operation_failure)) {
                return false;
            }
            playback = std::move(read_1);
        }
        std::vector<std::unique_ptr<Slot>> frame_storage;
        for (std::size_t i = 0; i < renderers.size() * 3; ++i) {
            frame_storage.push_back(std::make_unique<Slot>(context));
        }
        std::vector<std::uint64_t> sequences(renderers.size());
        struct Pending {
            Slot *slot;
            std::size_t viewport;
            bool measured;
            std::uint64_t submission;
        };
        std::deque<Pending> pending;
        std::uint64_t submission = 0;
        std::vector<records::Repeat> repeats;
        for (std::uint32_t repeat = 0; repeat < config.repeats; ++repeat) {
            std::vector<Measurements> measurements(renderers.size());
            std::vector<std::uint64_t> intervals;
            const auto finish = [&] {
                const auto flight = pending.front();
                pending.pop_front();
                flight.slot->batch->wait();
                if (flight.measured) {
                    auto &m = measurements[flight.viewport];
                    ++m.completed;
                    m.submissions.push_back(flight.submission);
                    if (flight.slot->timestamps) {
                        const auto value = flight.slot->timestamps->nanoseconds(0, 1);
                        if (value.size() == 1) {
                            m.gpu.push_back(value[0]);
                            m.gpu_submissions.push_back(flight.submission);
                        }
                    }
                }
            };
            const auto frame = [&](std::uint32_t index, bool measured) -> bool {
                for (std::size_t viewport = 0; viewport < renderers.size(); ++viewport) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    const auto waiting = Clock::now();
                    if (pending.size() == 3) {
                        finish();
                    }
                    const auto wait_ns = ns(waiting);
                    auto &m = measurements[viewport];
                    if (measured) {
                        m.wait.push_back(wait_ns);
                    }
                    auto &slot = *frame_storage[viewport * 3 + sequences[viewport]++ % 3];
                    const auto begin = Clock::now();
                    if (slot.used) {
                        slot.batch->restart();
                    }
                    slot.used = true;
                    const auto commands = slot.batch->commands();
                    if (slot.timestamps) {
                        slot.timestamps->reset(commands);
                        slot.timestamps->begin(commands, 0);
                    }
                    std::optional<pipeline::GeometryPose> pose;
                    const pipeline::GeometryPose *current =
                        playback && playback->previous ? &*playback->previous : nullptr;
                    if (playback && measured) {
                        const auto posing = Clock::now();
                        pipeline::GeometryPose read_1;
                        if (!playback->frame(
                                std::uint64_t(repeat) * config.frames + index, read_1, operation_failure, stop)) {
                            return false;
                        }
                        pose = std::move(read_1);
                        m.pose.push_back(ns(posing));
                        ++m.updates;
                        if (!playback->previous || playback->previous->joints != pose->joints) {
                            ++m.changed;
                        }
                        playback->previous = std::move(pose);
                        current = &*playback->previous;
                    }
                    render::Matrix rotation = render::identity_matrix;
                    const render::Matrix *model = nullptr;
                    if (config.workload == Workload::orbit && measured) {
                        const auto angle = 2 * std::numbers::pi_v<float> * float(index) / float(config.frames);
                        const auto c = std::cos(angle);
                        const auto s = std::sin(angle);
                        rotation = {c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
                        model = &rotation;
                    }
                    qcodex::render::PassStatistics stats;
                    const auto render_slot = std::uint32_t((sequences[viewport] - 1) % 3);
                    render::FrameSnapshot snapshot{
                        view, inverse, eye, {}, {}, render::SurfaceMode::lit, lighting, flags, current, model};
                    snapshot.continuity = {static_cast<std::uint32_t>(sequences[viewport]), 0};
                    if (!renderers[viewport]->record(commands, render_slot, snapshot, stats, operation_failure)) {
                        return false;
                    }
                    if (slot.timestamps) {
                        slot.timestamps->end(commands, 0);
                    }
                    const auto record_ns = ns(begin);
                    const auto submit_ns = slot.batch->submit();
                    renderers[viewport]->submitted(render_slot);
                    pending.push_back({&slot, viewport, measured, ++submission});
                    if (measured) {
                        m.cpu.push_back(ns(begin));
                        m.record.push_back(record_ns);
                        m.submit.push_back(submit_ns);
                        m.requested += bool(slot.timestamps);
                        if (const auto changed = renderers[viewport]->observations().transforms_changed) {
                            ++m.continuous;
                            m.transformed += *changed;
                        }
                        m.draws += stats.draw_calls;
                        m.triangles += stats.triangles;
                        m.dispatches += stats.compute_dispatches;
                    }
                }
                return true;
            };
            for (std::uint32_t i = 0; i < config.warmup; ++i) {
                if (!frame(i, false)) {
                    return false;
                }
            }
            while (!pending.empty()) {
                finish();
            }
            const auto started = Clock::now();
            auto previous = started;
            for (std::uint32_t i = 0; i < config.frames; ++i) {
                if (!frame(i, true)) {
                    return false;
                }

                const auto now = Clock::now();
                intervals.push_back(
                    std::uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(now - previous).count()));
                previous = now;
            }
            while (!pending.empty()) {
                finish();
            }
            const auto elapsed_ns = ns(started);
            std::vector<records::Viewport> views;
            const auto round = distribution(intervals);
            bool target = true;
            for (std::size_t i = 0; i < measurements.size(); ++i) {
                const auto &m = measurements[i];
                const bool complete = m.completed == config.frames && m.requested == config.frames &&
                    m.gpu.size() == config.frames && m.submissions == m.gpu_submissions;
                const auto fps = double(m.completed) * 1e9 / double(elapsed_ns);
                const bool met =
                    complete && fps >= 120 && round && round->p95_ns <= 8333333 && (!playback || m.changed > 1);
                target &= met;
                records::Viewport view_result;
                view_result.viewport = i;
                view_result.completed_frames = m.completed;
                view_result.completed_fps = fps;
                view_result.gpu_requested = m.requested;
                view_result.gpu_samples_complete = complete;
                if (!m.submissions.empty()) {
                    view_result.first_submission = m.submissions.front();
                    view_result.last_submission = m.submissions.back();
                }
                view_result.gpu = distribution(m.gpu);
                view_result.cpu = distribution(m.cpu);
                view_result.cpu_record = distribution(m.record);
                view_result.cpu_submit = distribution(m.submit);
                view_result.queue_wait = distribution(m.wait);
                view_result.continuous_frames = m.continuous;
                view_result.changed_transforms = m.transformed;
                view_result.draw_calls = m.draws;
                view_result.submitted_triangles = m.triangles;
                view_result.compute_dispatches = m.dispatches;
                view_result.pose_updates = m.updates;
                view_result.changed_poses = m.changed;
                view_result.pose_cpu = distribution(m.pose);
                view_result.target_met = met;
                views.push_back(std::move(view_result));
            }
            repeats.push_back({repeat,
                elapsed_ns,
                std::uint64_t(config.frames) * renderers.size(),
                double(config.frames) * double(renderers.size()) * 1e9 / double(elapsed_ns),
                round,
                std::move(views),
                target});
        }

        if (animation) {
            if (!animation->lease->verify(operation_failure)) {
                return false;
            }
        }
        (void)geometry;
        records::SteadyReport report;
        report.configuration = config.normalized;
        report.scope = config.workload == Workload::shared_device ? "two_viewports_same_actual_device"
                                                                  : "offscreen_render_throughput";
        if (playback) {
            report.playback = playback->metadata;
        }
        report.repeats = std::move(repeats);
        return records::write(report, operation_output, operation_failure);

    } catch (const vulkan::Error &error) {
        operation_failure = vulkan::failure(error);
        return false;
    }
} // namespace qcodex::preview::performance
