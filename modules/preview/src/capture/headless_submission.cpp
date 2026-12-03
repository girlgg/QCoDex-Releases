#include <qcodex/preview/headless_submission.hpp>

namespace qcodex::preview {
    HeadlessSubmission::HeadlessSubmission(
        std::shared_ptr<vulkan::Context> context, std::shared_ptr<PreparedScene> scene, std::uint32_t slot)
        : scene(std::move(scene)), slot(slot), batch(std::move(context)) {}
    bool HeadlessSubmission::record_uploads(bool wait_cpu, diagnostics::Failure &failure) {
        if (wait_cpu && !scene->execution().wait_upload_preparation(failure)) {
            return false;
        }
        return scene->execution().record_uploads(batch.commands(), slot, failure);
    }
    bool HeadlessSubmission::begin_capture(
        std::int64_t number, double time, std::uint64_t maximum_bytes, diagnostics::Failure &failure) {
        return scene->execution().begin_frame_capture(slot, number, time, maximum_bytes, readback, failure);
    }
    bool HeadlessSubmission::record_capture(diagnostics::Failure &failure) {
        if (!readback) {
            failure = {"invalid_render_input", "No frame readback was prepared"};
            return false;
        }
        return readback->record(batch, failure);
    }
    bool HeadlessSubmission::read_capture(
        render::RenderedFrame &output, diagnostics::Failure &failure, std::stop_token stop) {
        if (!batch.completed() || !readback) {
            failure = {"invalid_render_input", "Frame readback requires a retired capture submission"};
            return false;
        }
        return readback->read(batch, output, failure, stop);
    }
    std::uint64_t HeadlessSubmission::submit() {
        return batch.submit();
    }
    std::optional<std::uint64_t> HeadlessSubmission::poll() {
        const auto elapsed = batch.wait_for(0);
        if (elapsed) {
            scene->execution().publish_shared_resources(slot);
        }
        return elapsed;
    }
    std::optional<std::uint64_t> HeadlessSubmission::wait(std::optional<std::uint64_t> timeout_ns) {
        const auto elapsed = timeout_ns ? batch.wait_for(*timeout_ns) : std::optional(batch.wait());
        if (elapsed) {
            scene->execution().publish_shared_resources(slot);
        }
        return elapsed;
    }
    vulkan::SubmissionTiming HeadlessSubmission::submit_and_wait() {
        const auto submitted = submit();
        return {submitted, *wait()};
    }
}
