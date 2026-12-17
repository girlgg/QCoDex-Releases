#pragma once
#include <qcodex/serialization/json.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <vector>
namespace qcodex::preview::performance::records {
    /// @brief 性能输入的规范呈现；材质更改保留原始子文档，未知值用 null 明确表示。
    struct Configuration {
        std::string schema = "qcodex.performance/1";
        std::uint32_t width = 0, height = 0, msaa_samples = 0, warmup_frames = 0, sample_frames = 0, repeats = 0;
        std::string workload;
        std::optional<std::uint32_t> cpu_workers, backend_workers;
        std::optional<std::string> animation_asset, animation_mode;
        glz::raw_json material_change{"null"};
        std::vector<std::array<std::uint32_t, 2>> resize_extents;
    };
    /// @brief 已完成样本的分位数，单位为纳秒；没有样本时返回空值，不伪造零耗时。
    struct Distribution {
        std::size_t count = 0;
        std::uint64_t p50_ns = 0, p95_ns = 0, p99_ns = 0, max_ns = 0;
    };
    inline std::optional<Distribution> distribution(std::vector<std::uint64_t> values) {
        if (values.empty()) {
            return std::nullopt;
        }
        std::ranges::sort(values);
        const auto at = [&](std::size_t p) {
            const auto index = (values.size() * p + 99) / 100;
            return values[std::min(index ? index - 1 : 0, values.size() - 1)];
        };
        return Distribution{values.size(), at(50), at(95), at(99), values.back()};
    }
    struct Playback {
        std::string animation_asset, input_sha256, reader_revision;
        std::uint64_t bound_curves = 0, unbound_curves = 0, joints = 0;
        double simulation_step_seconds = 1.0 / 120.0;
        std::string policy = "evaluate_and_upload_every_measured_sample";
    };
    struct Viewport {
        std::size_t viewport = 0;
        std::uint64_t completed_frames = 0;
        double completed_fps = 0;
        std::uint64_t gpu_requested = 0;
        bool gpu_samples_complete = false;
        std::optional<std::uint64_t> first_submission, last_submission;
        std::optional<Distribution> gpu, cpu, cpu_record, cpu_submit, queue_wait;
        /// @brief 采样帧中具备已提交变换历史的帧数，以及其中相机、模型或姿态有变化的帧数。
        std::uint64_t continuous_frames = 0, changed_transforms = 0;
        std::uint64_t draw_calls = 0, submitted_triangles = 0, compute_dispatches = 0, pose_updates = 0,
                      changed_poses = 0;
        std::optional<Distribution> pose_cpu;
        bool target_met = false;
    };
    struct Repeat {
        std::uint32_t repeat = 0;
        std::uint64_t elapsed_ns = 0, completed_frames = 0;
        double completed_fps = 0;
        std::optional<Distribution> round_interval;
        std::vector<Viewport> viewports;
        bool target_met = false;
    };
    struct SteadyReport {
        std::string schema = "qcodex.performance-result/1";
        Configuration configuration;
        std::string scope;
        std::uint32_t max_frames_in_flight_total = 3;
        std::optional<bool> presented;
        bool capture_readback_in_samples = false, command_pool_reuse = true;
        std::string statistics_scope = "recorded native render graph draw calls and triangle-list submissions";
        std::optional<Playback> playback;
        std::vector<Repeat> repeats;
    };
    struct Program {
        std::string algorithm, program, variant;
    };
    struct TransitionMeasurement {
        std::uint64_t wall_ns = 0, generation = 0, visible_generation = 0;
        bool first_visible = false;
        std::uint64_t old_scene_frames = 0, new_scene_frames = 0, backend_ready_ns = 0;
        std::optional<std::uint64_t> first_visible_ns;
        std::optional<Distribution> frame_interval, frame_callback_cpu;
        std::size_t completed_frames = 0;
        std::uint64_t gpu_requested = 0;
        bool gpu_samples_complete = false;
        std::optional<Distribution> gpu;
        std::uint64_t first_submission = 0, last_submission = 0, upload_bytes = 0, chunks = 0, cancelled_tickets = 0;
    };
    struct Transition {
        std::string event;
        std::vector<Program> programs;
        glz::raw_json material_inputs;
        std::uint32_t width = 0, height = 0;
        TransitionMeasurement measurement;
    };
    struct TransitionsReport {
        std::string schema = "qcodex.performance-result/1";
        Configuration configuration;
        std::string scope = "renderer_resources_already_decoded_real_source";
        bool loading_120fps_required = false;
        std::uint32_t max_frames_in_flight_total = 3;
        std::optional<bool> presented;
        bool capture_readback_in_samples = false;
        std::vector<Transition> events;
    };
    template<class T> bool write(const T &value, std::string &output, diagnostics::Failure &failure) {
        std::string text;
        if (const auto error = glz::write<serialization::JsonWriteOptions{}>(value, text); error) {
            failure = {"invalid_performance_report", glz::format_error(error, text)};
            return false;
        }
        if (const auto error = glz::validate_json(text); error) {
            failure = {"invalid_performance_report", glz::format_error(error, text)};
            return false;
        }
        output = std::move(text);
        return true;
    }
}
