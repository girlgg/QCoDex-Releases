#include "output.hpp"
#include <qcodex/localization/message.hpp>
#include "installation_options.hpp"
#include "commands/audio/audio.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <ostream>
#include <qcodex/cli/application.hpp>
#include "dispatch.hpp"
#include <qcodex/diagnostics/crash.hpp>

namespace qcodex::cli::audio_output {
    struct Diagnostic {
        std::string code, message;
    };
    struct Unavailable {
        std::string code;
        std::optional<std::string> header_hex;
        std::string message;
    };
    /// @brief 已解码音频的摘要，只输出 PCM 摘要和计数，不复制样本数据。
    struct Decoded {
        std::uint32_t channels = 0, decoded_samples = 0;
        std::vector<Diagnostic> diagnostics;
        double duration_secs = 0, end_trim_ratio = 0;
        std::uint32_t end_trim_samples = 0;
        std::string logical_key;
        std::uint32_t packet_count = 0;
        std::uint64_t pcm_bytes = 0, pcm_samples = 0;
        std::string pcm_sha256;
        std::uint32_t sample_rate = 0;
        std::string stream_sha256, stream_source;
    };
    struct DecodedData {
        Decoded decoded;
    };
    struct UnavailableData {
        Unavailable unavailable;
    };
    struct Source {
        std::string input_sha256, path, reader_revision;
        std::uint64_t source_generation = 0;
    };
    struct Report {
        std::string asset_id;
        std::variant<DecodedData, UnavailableData> data;
        std::string schema = "qcodex.audio-source/1";
        Source source;
        std::string status = "ok";
    };
}

namespace qcodex::cli {
    CommandLine parse_audio(std::span<const std::string_view> args) {
        CommandLine result{Command::audio_data, {}};
        for (std::size_t n = 1; n < args.size();) {
            const auto key = args[n++];
            if (n >= args.size() || args[n].empty()) {
                return CommandLine{Command::invalid,
                    qcodex::localization::message("message.audio.audio_options_require_nonempty_values")};
            }
            const auto value = args[n++];
            bool installation_option;
            if (diagnostics::Failure option_failure;
                !assign_installation(result, key, value, installation_option, option_failure)) {
                return invalid_arguments(option_failure);
            }
            if (installation_option) {
            } else if (key == "--asset" && result.asset_id.empty()) {
                result.asset_id = value;
            } else {
                return CommandLine{
                    Command::invalid, qcodex::localization::message("message.audio.unknown_or_repeated_audio_option")};
            }
        }
        if (!has_installation(result) || result.asset_id.empty()) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.audio.audio_data_requires_source_or_resource_and_asset")};
        }
        return result;
    }
    bool write_audio(std::ostream &output, const asset::SourceAudio &source, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &writer_failure) {
            audio_output::Report report;
            report.asset_id = source.asset.asset_id;
            const bool prepared = std::visit([&](const auto &value) {
                using T = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<T, asset::AudioUnavailable>) {
                    report.data = audio_output::UnavailableData{
                        {value.code, value.header_hex, localization::render(value.message, "en")}};
                } else {
                    audio_output::Decoded data{value.audio.channels,
                        value.decoded_samples,
                        {},
                        value.duration_secs,
                        value.end_trim_ratio,
                        value.end_trim_samples,
                        value.logical_key,
                        value.packet_count,
                        value.audio.samples.size() * 2,
                        value.audio.samples.size(),
                        {},
                        value.audio.sample_rate,
                        value.stream_sha256,
                        value.stream_source};
                    for (const auto &diagnostic : value.diagnostics) {
                        data.diagnostics.push_back({diagnostic.code, localization::render(diagnostic.message, "en")});
                    }
                    if (!crypto::sha256(
                            std::as_bytes(std::span(value.audio.samples)), data.pcm_sha256, writer_failure)) {
                        return false;
                    }
                    report.data = audio_output::DecodedData{std::move(data)};
                }
                return true;
            }, source.data);
            if (!prepared || !source.lease->verify(writer_failure)) {
                return false;
            }
            report.source.input_sha256 = source.input_sha256;
            report.source.reader_revision = source.reader_revision;
            report.source.source_generation = source.asset.source_generation;
            if (!io::encode_path(source.path, report.source.path, writer_failure)) {
                return false;
            }
            return write_json(output, report, writer_failure);
        });
    }
} // namespace qcodex::cli

namespace qcodex::cli {

    int run_audio(Services &services,
        const CommandLine &request,
        std::ostream &output,
        std::ostream &errors,
        std::stop_token stop) {
        switch (request.command) {
        case Command::audio_data: {
            source::SourceContext installation;
            if (diagnostics::Failure installation_input_failure; !services.resolve_installation(request.location,
                    request.resource_id,
                    installation,
                    installation_input_failure,
                    stop,
                    request.text_encoding)) {
                return report_failure(errors, installation_input_failure);
            }
            catalog::CatalogEntry read_1_input_value;
            if (diagnostics::Failure read_1_input_failure; !services.catalog.asset(
                    installation, request.asset_id, read_1_input_value, read_1_input_failure, stop)) {
                return report_failure(errors, read_1_input_failure);
            }
            auto read_1 = std::move(read_1_input_value);
            const auto ref = std::move(read_1).ref;
            asset::SourceAudio read_2_input_value;
            if (diagnostics::Failure read_2_input_failure;
                !services.catalog.audio(installation, ref, read_2_input_value, read_2_input_failure, stop)) {
                return report_failure(errors, read_2_input_failure);
            }
            auto read_2 = std::move(read_2_input_value);
            if (diagnostics::Failure checked_failure;
                !qcodex::cli::write_audio(output, std::move(read_2), checked_failure)) {
                return report_failure(errors, checked_failure);
            }
            return 0;
        }
        default:
            diagnostics::fatal("Command routed to the wrong CLI group");
        }
    }

} // namespace qcodex::cli
