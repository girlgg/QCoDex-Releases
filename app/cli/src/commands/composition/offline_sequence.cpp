#include "output.hpp"
#include <qcodex/localization/message.hpp>
#include "commands/composition/offline_sequence.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <charconv>
#include <set>
#include <ostream>
#include <qcodex/serialization/json.hpp>

namespace qcodex::cli {
    namespace vm_output {
        struct Diagnostic {
            std::string code, message;
        };
        /// @brief 输出沿用原 float 运算结果提升后的 JSON 数值，不在呈现时重新求值。
        struct Frame {
            double frame = 0;
            std::uint32_t bound_bones = 0, active_curves = 0;
            std::vector<std::string> events;
        };
        struct Layer {
            std::uint32_t index = 0;
            std::string animation;
            double weight = 1;
            std::string mode;
            std::vector<Frame> frames;
        };
        struct LayerSummary {
            std::uint32_t index = 0;
            std::string animation;
            double weight = 1;
            std::string mode;
            std::size_t frames = 0;
        };
        struct Request {
            const std::string *resource_id;
            const std::vector<std::string> *animations;
            const std::optional<std::string> *skeleton;
            const std::vector<composition::VmParameter> *parameters;
            std::vector<double> frames;
        };
        /// @brief 完整离线序列文件；来源 lease 在实际发布前独立复核。
        struct Document {
            std::string_view schema = "qcodex.vm-sequence/1";
            std::uint32_t schema_version = 1;
            Request request;
            std::vector<Layer> layers;
            std::vector<std::string> unsupported;
            std::vector<Diagnostic> diagnostics;
        };
        struct Summary {
            std::string_view status = "ok";
            std::uint32_t schema_version = 1;
            std::vector<LayerSummary> layers;
            std::vector<std::string> unsupported;
            std::vector<Diagnostic> diagnostics;
        };
        struct WriteOptions : serialization::JsonWriteOptions {
            std::uint8_t indentation_width = 2;
            constexpr WriteOptions() {
                prettify = true;
            }
        };
    }
    CommandLine parse_offline_sequence(std::span<const std::string_view> arguments) {
        CommandLine out{Command::vm_sequence, {}};
        std::set<std::string_view> single;
        for (std::size_t i = 1; i < arguments.size(); i += 2) {
            if (i + 1 == arguments.size() || arguments[i + 1].empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message(
                        "message.offline-sequence.vm_sequence_options_require_nonempty_values")};
            }
            const auto key = arguments[i];
            const auto value = arguments[i + 1];
            if (key != "--animation" && key != "--frame" && key != "--parameter" && !single.insert(key).second) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.offline-sequence.repeated_vm_sequence_option")};
            }
            if (key == "--resource") {
                out.resource_id = value;
            } else if (key == "--animation") {
                out.vm().animations.emplace_back(value);
            } else if (key == "--skeleton") {
                out.vm().skeleton = value;
            } else if (key == "--output") {
                std::filesystem::path read_1;
                if (diagnostics::Failure read_1_input_failure; !io::decode_path(value, read_1, read_1_input_failure)) {
                    return invalid_arguments(read_1_input_failure);
                }
                out.output = std::move(read_1);
            } else if (key == "--frame") {
                auto text = value;
                if (text.starts_with('+')) {
                    text.remove_prefix(1);
                }
                float point = 0;
                const auto parsed = std::from_chars(text.data(), text.data() + text.size(), point);
                if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() || !std::isfinite(point)) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message(
                            "message.offline-sequence.frame_positions_must_be_finite_numbers")};
                }
                out.vm().frames.push_back(point);
            } else if (key == "--parameter") {
                const auto split = value.find('=');
                if (split == std::string_view::npos) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.offline-sequence.parameter_requires_key_value_json")};
                }
                glz::generic_sorted_u64 parsed;
                const auto json_value = value.substr(split + 1);
                if (!io::valid_utf8(json_value) || glz::read<serialization::JsonReadOptions{}>(parsed, json_value)) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.offline-sequence.parameter_value_must_be_valid_json")};
                }
                out.vm().parameters.push_back({std::string(value.substr(0, split)), std::move(parsed)});
            } else {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.offline-sequence.unknown_vm_sequence_option")};
            }
        }
        if (out.resource_id.empty()) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.offline-sequence.vm_sequence_requires_resource")};
        }
        out.vm().resource_id = out.resource_id;
        return out;
    }
    bool write_offline_sequence(std::ostream &output,
        const composition::VmSequence &value,
        const std::filesystem::path &path,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        return output_result(output, failure, [&](diagnostics::Failure &writer_failure) -> bool {
            vm_output::Document full;
            full.schema_version = value.schema_version;
            full.request = {&value.request.resource_id,
                &value.request.animations,
                &value.request.skeleton,
                &value.request.parameters,
                {value.request.frames.begin(), value.request.frames.end()}};
            full.unsupported = localization::render_all(value.unsupported, "en");
            vm_output::Summary summary;
            summary.schema_version = value.schema_version;
            summary.unsupported = full.unsupported;
            for (const auto &layer : value.layers) {
                if (stop.stop_requested()) {
                    writer_failure = diagnostics::cancellation_failure();
                    return false;
                }
                vm_output::Layer encoded{layer.index, layer.animation, layer.weight, layer.mode, {}};
                for (const auto &frame : layer.frames) {
                    encoded.frames.push_back({frame.frame, frame.bound_bones, frame.active_curves, frame.events});
                }
                full.layers.push_back(std::move(encoded));
                summary.layers.push_back({layer.index, layer.animation, layer.weight, layer.mode, layer.frames.size()});
            }
            for (const auto &diagnostic : value.diagnostics) {
                full.diagnostics.push_back({diagnostic.code, localization::render(diagnostic.message, "en")});
            }
            summary.diagnostics = full.diagnostics;
            const auto verify = [&](diagnostics::Failure &verification_failure) {
                if (stop.stop_requested()) {
                    verification_failure = diagnostics::cancellation_failure();
                    return false;
                }
                return value.verify(verification_failure);
            };
            if (!path.empty()) {
                std::string bytes;
                if (const auto error = glz::write<vm_output::WriteOptions{}>(full, bytes)) {
                    writer_failure = {"invalid_output", glz::format_error(error, bytes)};
                    return false;
                }
                if (!io::publish_new_atomically(
                        path, [&](const io::StreamWriter &write, diagnostics::Failure &stream_failure) {
                    if (!write(std::as_bytes(std::span(bytes)), stream_failure)) {
                        return false;
                    }
                    return verify(stream_failure);
                }, writer_failure, stop)) {
                    return false;
                }
            }
            if (!verify(writer_failure)) {
                return false;
            }
            return write_json<vm_output::WriteOptions{}>(output, summary, writer_failure);
        });
    }
} // namespace qcodex::cli
