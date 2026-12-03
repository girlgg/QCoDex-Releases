#include "output.hpp"
#include <qcodex/localization/message.hpp>
#include "installation_options.hpp"
#include "commands/animation/playback.hpp"
#include <qcodex/animation/animation.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <charconv>
#include <cfloat>
#include <set>
#include <ostream>

// Stateless sample windows and poses.

namespace qcodex::cli {
    namespace {
        namespace a = asset;
        std::optional<float> number(std::string_view text) {
            if (text.starts_with('+')) {
                text.remove_prefix(1);
            }
            float value = 0;
            const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
            if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() || !std::isfinite(value)) {
                return {};
            }
            return value;
        }
    } // namespace
    CommandLine parse_playback(std::span<const std::string_view> args) {
        CommandLine result{Command::playback, {}};
        std::set<std::string_view> single;
        auto &request = result.playback();
        for (std::size_t n = 1; n < args.size();) {
            const auto key = args[n++];
            if (key != "--frame" && key != "--time" && !single.insert(key).second) {
                return CommandLine{
                    Command::invalid, qcodex::localization::message("message.playback.repeated_playback_option")};
            }
            if (key == "--loop") {
                request.looping = true;
                continue;
            }
            if (n >= args.size() || args[n].empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.playback.playback_option_requires_a_nonempty_value")};
            }
            const auto value = args[n++];
            bool installation_option;
            if (diagnostics::Failure option_failure;
                !assign_installation(result, key, value, installation_option, option_failure)) {
                return invalid_arguments(option_failure);
            }
            if (installation_option) {
            } else if (key == "--asset") {
                result.asset_id = value;
            } else if (key == "--skeleton") {
                request.skeleton = value;
            } else if (key == "--output") {
                std::filesystem::path read_2;
                if (diagnostics::Failure read_2_input_failure; !io::decode_path(value, read_2, read_2_input_failure)) {
                    return invalid_arguments(read_2_input_failure);
                }
                result.output = std::move(read_2);
            } else if (key == "--mode") {
                if (value == "additive") {
                    request.mode = a::AnimPlaybackMode::additive;
                } else if (value == "lerp") {
                    request.mode = a::AnimPlaybackMode::lerp_to_target;
                } else if (value == "relative") {
                    request.mode = a::AnimPlaybackMode::relative_rotation;
                } else {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message(
                            "message.playback.playback_mode_must_be_additive_lerp_or_relative")};
                }
            } else if (key == "--frame" || key == "--time" || key == "--jump" || key == "--speed") {
                const auto parsed = number(value);
                if (!parsed) {
                    return CommandLine{Command::invalid,
                        qcodex::localization::message("message.playback.playback_numbers_must_be_finite_floats")};
                }
                if (key == "--frame") {
                    request.frames.push_back(*parsed);
                } else if (key == "--time") {
                    request.times.push_back(*parsed);
                } else if (key == "--jump") {
                    request.jump = *parsed;
                } else {
                    if (*parsed <= 0) {
                        return CommandLine{Command::invalid,
                            qcodex::localization::message("message.playback.playback_speed_must_be_positive")};
                    }
                    request.speed = *parsed;
                }
            } else {
                return CommandLine{Command::invalid,
                    qcodex::localization::message(
                        "message.playback.unknown_playback_option_playback_reads_local_sources_only")};
            }
        }
        if (!has_installation(result) || result.asset_id.empty() ||
            (request.frames.empty() && request.times.empty() && !request.jump)) {
            return CommandLine{Command::invalid,
                qcodex::localization::message(
                    "message.playback.playback_requires_source_or_resource_asset_and_at_least_one_frame_time_or")};
        }
        return result;
    }

} // namespace qcodex::cli
