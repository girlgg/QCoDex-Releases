#include "../audio.hpp"
#include "../source_exporter.hpp"
#include <FLAC/metadata.h>
#include <FLAC/stream_encoder.h>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <io.h>
#include <qcodex/audio/pcm.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
namespace qcodex::exporting::detail {
    namespace {
        using File = std::unique_ptr<FILE, decltype(&fclose)>;

        FLAC__StreamEncoderWriteStatus write(const FLAC__StreamEncoder *,
            const FLAC__byte buffer[],
            std::size_t bytes,
            std::uint32_t,
            std::uint32_t,
            void *client) {
            return fwrite(buffer, 1, bytes, static_cast<FILE *>(client)) == bytes
                ? FLAC__STREAM_ENCODER_WRITE_STATUS_OK
                : FLAC__STREAM_ENCODER_WRITE_STATUS_FATAL_ERROR;
        }

        FLAC__StreamEncoderSeekStatus seek(const FLAC__StreamEncoder *, FLAC__uint64 position, void *client) {
            return position <= INT64_MAX &&
                    _fseeki64(static_cast<FILE *>(client), static_cast<__int64>(position), SEEK_SET) == 0
                ? FLAC__STREAM_ENCODER_SEEK_STATUS_OK
                : FLAC__STREAM_ENCODER_SEEK_STATUS_ERROR;
        }

        FLAC__StreamEncoderTellStatus tell(const FLAC__StreamEncoder *, FLAC__uint64 *position, void *client) {
            const auto at = _ftelli64(static_cast<FILE *>(client));
            if (at < 0) {
                return FLAC__STREAM_ENCODER_TELL_STATUS_ERROR;
            }
            *position = static_cast<FLAC__uint64>(at);
            return FLAC__STREAM_ENCODER_TELL_STATUS_OK;
        }
    } // namespace
    bool write_flac(const std::filesystem::path &path,
        audio::Pcm16View data,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto pcm = data.samples;
        const auto rate = data.sample_rate, channels = data.channels;
        if (stop.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        if (pcm.empty() || !channels || channels > 8 || pcm.size() % channels || !rate ||
            pcm.size() / channels >= (std::uint64_t(1) << 36)) {
            operation_failure = diagnostics::Failure{
                "audio_pcm_invalid", qcodex::localization::message("message.codec.invalid_pcm16_layout_for_flac")};
            return false;
        }
        FILE *raw = nullptr;
        if (_wfopen_s(&raw, path.c_str(), L"w+b") || !raw) {
            operation_failure = diagnostics::Failure{
                "audio_write_failed", qcodex::localization::message("message.codec.cannot_create_flac_stage_file")};
            return false;
        }
        File file(raw, fclose);
        std::unique_ptr<FLAC__StreamMetadata, decltype(&FLAC__metadata_object_delete)> comments(
            nullptr, FLAC__metadata_object_delete);
        std::unique_ptr<FLAC__StreamEncoder, decltype(&FLAC__stream_encoder_delete)> encoder(
            FLAC__stream_encoder_new(), FLAC__stream_encoder_delete);
        if (!encoder) {
            operation_failure = diagnostics::Failure{
                "resource_limit", qcodex::localization::message("message.codec.cannot_allocate_flac_encoder")};
            return false;
        }
        const auto handle = encoder.get();
        const auto check = [&](bool success, diagnostics::Failure &check_failure) -> bool {
            if (!success) {
                check_failure =
                    diagnostics::Failure{"audio_encode_failed", FLAC__stream_encoder_get_resolved_state_string(handle)};
                return false;
            }
            return true;
        };
        if (!check(FLAC__stream_encoder_set_channels(handle, channels), operation_failure)) {
            return false;
        }
        if (!check(FLAC__stream_encoder_set_bits_per_sample(handle, 16), operation_failure)) {
            return false;
        }
        if (!check(FLAC__stream_encoder_set_sample_rate(handle, rate), operation_failure)) {
            return false;
        }
        if (!check(FLAC__stream_encoder_set_compression_level(handle, 5), operation_failure)) {
            return false;
        }
        if (!check(FLAC__stream_encoder_set_blocksize(handle, 4096), operation_failure)) {
            return false;
        }
        if (!check(FLAC__stream_encoder_set_total_samples_estimate(handle, pcm.size() / channels), operation_failure)) {
            return false;
        }
        comments.reset(FLAC__metadata_object_new(FLAC__METADATA_TYPE_VORBIS_COMMENT));
        if (!comments) {
            operation_failure = diagnostics::Failure{
                "resource_limit", qcodex::localization::message("message.codec.cannot_allocate_flac_metadata")};
            return false;
        }
        FLAC__StreamMetadata_VorbisComment_Entry field{};
        if (!check(FLAC__metadata_object_vorbiscomment_entry_from_name_value_pair(
                       &field, "WAVEFORMATEXTENSIBLE_CHANNEL_MASK", "0x0"),
                operation_failure)) {
            return false;
        }
        if (!FLAC__metadata_object_vorbiscomment_append_comment(comments.get(), field, false)) {
            free(field.entry);
            if (!check(false, operation_failure)) {
                return false;
            }
        }
        auto metadata = comments.get();
        if (!check(FLAC__stream_encoder_set_metadata(handle, &metadata, 1), operation_failure)) {
            return false;
        }
        if (FLAC__stream_encoder_init_stream(handle, write, seek, tell, nullptr, file.get()) !=
            FLAC__STREAM_ENCODER_INIT_STATUS_OK) {
            operation_failure =
                diagnostics::Failure{"audio_encode_failed", FLAC__stream_encoder_get_resolved_state_string(handle)};
            return false;
        }
        std::vector<FLAC__int32> buffer(4096 * channels);
        for (std::size_t at = 0; at < pcm.size();) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto count = (std::min)(buffer.size(), pcm.size() - at);
            for (std::size_t n = 0; n < count; ++n) {
                buffer[n] = pcm[at + n];
            }
            if (!check(FLAC__stream_encoder_process_interleaved(
                           handle, buffer.data(), static_cast<std::uint32_t>(count / channels)),
                    operation_failure)) {
                return false;
            }
            at += count;
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        if (!check(FLAC__stream_encoder_finish(handle), operation_failure)) {
            return false;
        }

        if (fflush(file.get()) || _commit(_fileno(file.get()))) {
            operation_failure = diagnostics::Failure{
                "audio_write_failed", qcodex::localization::message("message.codec.cannot_sync_flac_output")};
            return false;
        }

        return true;
    }

    bool encode_flac_audio(AudioExport &prepared,
        Transaction &transaction,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto &data = std::get<asset::AudioDecoded>(prepared.source.data);
        std::filesystem::path file;
        if (!transaction.primary("flac", file, operation_failure)) {
            return false;
        }
        std::filesystem::path path;
        if (!transaction.reserve(file, path, operation_failure)) {
            return false;
        }
        if (!write_flac(path, data.audio.view(), operation_failure, stop)) {
            return false;
        }

        return record_audio(prepared, transaction, file, operation_failure, stop);
    }
    void register_flac(std::vector<ExportFactory> &factories) {
        factories.push_back(source_factory<AudioConfiguration, AudioExport>(
            {"builtin.audio.flac", localization::message("message.service.flac_audio"), "qcodex.audio", "flac"},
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
            return encode_flac_audio(prepared, transaction, operation_failure, stop);
        }));
    }
} // namespace qcodex::exporting::detail
