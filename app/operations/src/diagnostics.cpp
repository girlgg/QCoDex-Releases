#include <qcodex/application/diagnostics.hpp>
#include <qcodex/asset_readers/layout_packages.hpp>
#include <qcodex/serialization/json.hpp>
namespace qcodex::application {
    namespace {
        template<class Value> bool write(const Value &value, std::string &output, diagnostics::Failure &failure) {
            std::string text;
            if (const auto error = glz::write<serialization::JsonWriteOptions{}>(value, text); error) {
                failure = {"invalid_diagnostic_report", glz::format_error(error, text)};
                return false;
            }
            output = std::move(text);
            return true;
        }
    }
    bool check_fastfile_layout_package(
        const std::filesystem::path &directory, std::string &output, diagnostics::Failure &failure) {
        std::string digest;
        if (!asset_readers::validate_fastfile_layout_package(directory, digest, failure)) {
            return false;
        }
        return write(glz::obj{"schema", "qcodex.fastfile-layout-check/1", "manifest_sha256", digest}, output, failure);
    }
    bool capture_status(const DiagnosticServices &services, std::string &output, diagnostics::Failure &failure) {
        if (!services.capture) {
            return write(glz::obj{"available", false}, output, failure);
        }
        const auto status = services.capture->status();
        std::optional<glz::raw_json> result;
        if (status.result) {
            if (!status.result->notes.empty() && !glz::validate_json(status.result->notes)) {
                result = glz::raw_json{status.result->notes};
            } else {
                std::string artifact;
                if (!write(glz::obj{"path", status.result->path, "timestamp", status.result->timestamp},
                        artifact,
                        failure)) {
                    return false;
                }
                result = glz::raw_json{std::move(artifact)};
            }
        }
        return write(glz::obj{"available",
                         status.available,
                         "pending",
                         status.pending,
                         "capturing",
                         status.capturing,
                         "implicitLayer",
                         "VK_LAYER_RENDERDOC_Capture",
                         "result",
                         result,
                         "failure",
                         status.failure},
            output,
            failure);
    }
    bool capture_title(const CaptureCorrelation &correlation, std::string &output, diagnostics::Failure &failure) {
        if (const auto error = glz::validate_json(correlation.expected_frame_json)) {
            failure = {"invalid_capture", glz::format_error(error, correlation.expected_frame_json)};
            return false;
        }
        return write(glz::obj{"requestId",
                         correlation.request_id,
                         "taskId",
                         correlation.task_id,
                         "target",
                         correlation.target,
                         "expectedFrame",
                         glz::raw_json_view{correlation.expected_frame_json},
                         "offscreen",
                         correlation.offscreen},
            output,
            failure);
    }
    bool capture_report(const renderdoc::CaptureResult &artifact,
        const CaptureCorrelation &correlation,
        std::string_view frame,
        std::string &output,
        diagnostics::Failure &failure) {
        std::string title;
        if (!capture_title(correlation, title, failure)) {
            return false;
        }
        if (const auto error = glz::validate_json(frame)) {
            failure = {"invalid_capture", glz::format_error(error, frame)};
            return false;
        }
        return write(glz::obj{"schema",
                         "qcodex.renderdoc-capture/1",
                         "path",
                         artifact.path,
                         "correlation",
                         glz::raw_json_view{title},
                         "frame",
                         glz::raw_json_view{frame},
                         "captureAltersTiming",
                         true,
                         "performanceSampling",
                         false,
                         "timestamp",
                         artifact.timestamp},
            output,
            failure);
    }

    bool start_measurement(const DiagnosticServices &services,
        const MeasurementRequest &request,
        std::string &output,
        diagnostics::Failure &failure) {
        auto metadata = request.metadata;
        metadata.label = request.label;
        metadata.capture_layer_enabled = services.capture && services.capture->available();
        if (!services.measurement.start(std::move(metadata), request.directory, request.tools, failure)) {
            return false;
        }
        const auto status = services.measurement.status();
        return write(glz::obj{"status", status.status, "session_id", status.session_id}, output, failure);
    }
    namespace {
        bool present(measurement::WriteReport report, std::string &output, diagnostics::Failure &failure) {
            if (report.failure) {
                failure = *report.failure;
                const auto message = localization::render(failure.message, "en");
                diagnostics::Failure encoding_failure;
                if (!write(glz::obj{"artifacts",
                               report.artifacts,
                               "failure",
                               glz::obj{"code", failure.code, "message", message}},
                        output,
                        encoding_failure)) {
                    failure = std::move(encoding_failure);
                }
                return false;
            }
            return write(glz::obj{"artifacts", report.artifacts}, output, failure);
        }
    }
    bool stop_measurement(measurement::Session &session, std::string &output, diagnostics::Failure &failure) {
        return present(session.stop(), output, failure);
    }
    bool write_measurement(const measurement::Session &session, std::string &output, diagnostics::Failure &failure) {
        return present(session.write(), output, failure);
    }
}
