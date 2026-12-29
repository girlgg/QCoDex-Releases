#include <qcodex/localization/message.hpp>
#include "commands/preview/preview_audit.hpp"
#include <qcodex/io/path.hpp>
#include <charconv>

namespace qcodex::cli {
    CommandLine parse_preview_audit(std::span<const std::string_view> args) {
        CommandLine out{Command::preview_audit, {}};
        auto &a = out.preview_audit();
        bool edge = false;
        const auto number = [](std::string_view value, auto &n) {
            const auto parsed = std::from_chars(value.data(), value.data() + value.size(), n);
            return parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size();
        };
        for (std::size_t i = 1; i < args.size(); ++i) {
            const auto key = args[i];
            if (key == "--particles" && !a.particles) {
                a.particles = true;
                continue;
            }
            if (key == "--resume" && !a.resume) {
                a.resume = true;
                continue;
            }
            if (key == "--retry-failed" && !a.retry_failed) {
                a.retry_failed = true;
                continue;
            }
            if (key == "--gpu" && !a.gpu) {
                a.gpu = true;
                continue;
            }
            if (key == "--validation" && !a.validation) {
                a.validation = true;
                continue;
            }

            if (i + 1 == args.size() || args[i + 1].empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.preview-audit.audit_option_requires_a_value")};
            }
            const auto value = args[++i];
            if (key == "--resource" && out.resource_id.empty()) {
                out.resource_id = value;
            } else if (key == "--output-dir" && a.output_directory.empty()) {
                std::filesystem::path read_1;
                if (diagnostics::Failure read_1_input_failure; !io::decode_path(value, read_1, read_1_input_failure)) {
                    return invalid_arguments(read_1_input_failure);
                }
                a.output_directory = std::move(read_1);
            } else if (key == "--capture-settings" && a.capture_settings.empty()) {
                std::filesystem::path read_2;
                if (diagnostics::Failure read_2_input_failure; !io::decode_path(value, read_2, read_2_input_failure)) {
                    return invalid_arguments(read_2_input_failure);
                }
                a.capture_settings = std::move(read_2);
            } else if (key == "--performance-config" && a.performance_settings.empty()) {
                std::filesystem::path read_3;
                if (diagnostics::Failure read_3_input_failure; !io::decode_path(value, read_3, read_3_input_failure)) {
                    return invalid_arguments(read_3_input_failure);
                }
                a.performance_settings = std::move(read_3);
            } else if (key == "--asset") {
                a.assets.emplace_back(value);
            } else if (key == "--lod") {
                std::uint32_t n = 0;
                if (!number(value, n)) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.preview-audit.lod_requires_an_unsigned_32_bit_integer")};
                }
                a.lods.push_back(n);
                while (i + 1 < args.size() && !args[i + 1].starts_with("--")) {
                    if (!number(args[++i], n)) {
                        return CommandLine{Command::invalid,
                            qcodex::localization::message(
                                "message.preview-audit.lod_requires_an_unsigned_32_bit_integer")};
                    }
                    a.lods.push_back(n);
                }
            } else if (key == "--limit" && !a.limit) {
                std::uint64_t n = 0;
                if (!number(value, n)) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.preview-audit.limit_requires_an_unsigned_integer")};
                }
                a.limit = n;
            } else if (key == "--max-edge" && !edge) {
                if (!number(value, a.max_edge)) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.preview-audit.image_edge_requires_an_unsigned_integer")};
                }
                edge = true;
            } else {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.preview-audit.unknown_or_repeated_preview_audit_option")};
            }
        }
        if (out.resource_id.empty() || a.output_directory.empty()) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.preview-audit.preview_audit_requires_resource_and_output_dir")};
        }
        if (a.particles && (!a.lods.empty() || (edge && !a.gpu))) {
            return CommandLine{Command::invalid, "Particle inspection has no LOD and image options require GPU"};
        }
        if (a.retry_failed && !a.resume) {
            return CommandLine{
                Command::invalid, qcodex::localization::message("message.preview-audit.retry_failed_requires_resume")};
        }
        if ((a.validation || !a.capture_settings.empty()) && !a.gpu) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.preview-audit.capture_settings_and_validation_require_gpu")};
        }
        if (!a.performance_settings.empty() && (!a.gpu || a.assets.empty() || a.lods.empty())) {
            return CommandLine{Command::invalid,
                qcodex::localization::message(
                    "message.preview-audit.performance_sampling_requires_explicit_gpu_asset_and_lod")};
        }
        if (!a.max_edge || a.max_edge > 4096) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.preview-audit.audit_image_edge_must_be_1_4096")};
        }
        return out;
    }
} // namespace qcodex::cli
