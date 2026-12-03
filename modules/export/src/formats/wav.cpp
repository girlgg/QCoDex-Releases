#include <qcodex/audio/pcm.hpp>
#include <bit>
#include "../source_exporter.hpp"
#include "../audio.hpp"
namespace qcodex::exporting::detail {
    namespace {
        template<class T> void number(std::vector<std::uint8_t> &bytes, T value) {
            for (std::size_t n = 0; n < sizeof(T); ++n) {
                bytes.push_back(static_cast<std::uint8_t>(value >> (8 * n)));
            }
        }
        void text(std::vector<std::uint8_t> &bytes, std::string_view value) {
            bytes.insert(bytes.end(), value.begin(), value.end());
        }
        bool write_wav(const std::filesystem::path &path,
            audio::Pcm16View data,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            const bool extensible = data.channels > 2;
            const std::uint64_t header = extensible ? 68 : 44, size = std::uint64_t(data.samples.size()) * 2,
                                byte_rate = std::uint64_t(data.sample_rate) * data.channels * 2;
            if (size + header - 8 > UINT32_MAX || byte_rate > UINT32_MAX) {
                operation_failure = diagnostics::Failure{"audio_wav_limit",
                    qcodex::localization::message("message.audio.audio_exceeds_riff_wave_field_limits")};
                return false;
            }
            std::vector<std::uint8_t> bytes;
            text(bytes, "RIFF");
            number(bytes, static_cast<std::uint32_t>(size + header - 8));
            text(bytes, "WAVEfmt ");
            number(bytes, extensible ? 40u : 16u);
            number(bytes, std::uint16_t(extensible ? 0xfffe : 1));
            number(bytes, static_cast<std::uint16_t>(data.channels));
            number(bytes, data.sample_rate);
            number(bytes, static_cast<std::uint32_t>(byte_rate));
            number(bytes, static_cast<std::uint16_t>(data.channels * 2));
            number(bytes, std::uint16_t(16));
            if (extensible) {
                number(bytes, std::uint16_t(22));
                number(bytes, std::uint16_t(16));
                number(bytes, 0u);
                constexpr std::uint8_t pcm[] = {1, 0, 0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71};
                bytes.insert(bytes.end(), std::begin(pcm), std::end(pcm));
            }
            text(bytes, "data");
            number(bytes, static_cast<std::uint32_t>(size));
            std::unique_ptr<qcodex::exporting::detail::NewFile> file_owner;
            if (!NewFile::open(path, file_owner, operation_failure)) {
                return false;
            }
            auto &file = *file_owner;
            if (!file.write(
                    std::string_view(reinterpret_cast<const char *>(bytes.data()), bytes.size()), operation_failure)) {
                return false;
            }

            static_assert(std::endian::native == std::endian::little);
            const auto pcm = std::as_bytes(std::span(data.samples));
            for (std::size_t at = 0; at < pcm.size();) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto count = (std::min)(std::size_t(65536), pcm.size() - at);
                if (!file.write(
                        std::string_view(reinterpret_cast<const char *>(pcm.data() + at), count), operation_failure)) {
                    return false;
                }

                at += count;
            }
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (!file.sync(operation_failure)) {
                return false;
            }

            return file.close(operation_failure);
        }
    } // namespace
    bool encode_wav_audio(AudioExport &prepared,
        Transaction &transaction,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto &data = std::get<asset::AudioDecoded>(prepared.source.data);
        std::filesystem::path file;
        if (!transaction.primary("wav", file, operation_failure)) {
            return false;
        }
        std::filesystem::path path;
        if (!transaction.reserve(file, path, operation_failure)) {
            return false;
        }
        if (!write_wav(path, data.audio.view(), operation_failure, stop)) {
            return false;
        }

        return record_audio(prepared, transaction, file, operation_failure, stop);
    }
    void register_wav(std::vector<ExportFactory> &factories) {
        factories.push_back(source_factory<AudioConfiguration, AudioExport>(
            {"builtin.audio.wav", localization::message("message.service.wav_audio"), "qcodex.audio", "wav"},
            [](const SourceData &data,
                const ExecuteRequest &request,
                const AudioConfiguration &options,
                AudioExport &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) {
            return prepare_audio(data, request, operation_output, operation_failure, stop);
        },
            [](AudioExport &prepared,
                const AudioConfiguration &options,
                Transaction &transaction,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) {
            return encode_wav_audio(prepared, transaction, operation_failure, stop);
        }));
    }
} // namespace qcodex::exporting::detail
