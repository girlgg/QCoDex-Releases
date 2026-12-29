#include "export_inputs.hpp"
#include <qcodex/localization/message.hpp>
// Export source PCM16 independently of playback transforms.
#include "audio.hpp"
#include "codec.hpp"
#include <qcodex/audio/pcm.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <bit>

namespace qcodex::exporting::detail::audio_input {
    /// @brief PCM 来源的原始流身份与物理输入收据。
    struct Record {
        wire::Reference asset;
        std::string input_sha256, reader_revision;
        std::optional<std::string> observation;
        std::string stream_source, stream_sha256;
        std::vector<wire::Component> components;
    };
}
namespace qcodex::exporting::detail {
    bool AudioExport::verify(diagnostics::Failure &operation_failure) const {
        if (!source->lease) {
            operation_failure = diagnostics::Failure{"invalid_export",
                qcodex::localization::message("message.audio.audio_export_source_has_no_stable_lease")};
            return false;
        }
        return source->lease->verify(operation_failure);
    }
    bool AudioExport::inputs(std::string &output, diagnostics::Failure &failure) const {
        const auto &data = std::get<asset::AudioDecoded>(source->data);
        audio_input::Record record;
        if (!reference_record(source->asset, record.asset, failure) ||
            !component_records(source->components, record.components, failure)) {
            return false;
        }
        record.input_sha256 = source->input_sha256;
        record.reader_revision = source->reader_revision;
        record.observation = source->observation_key;
        record.stream_source = data.stream_source;
        record.stream_sha256 = data.stream_sha256;
        return encode_json_record(std::array{std::move(record)}, output, failure);
    }
    bool prepare_audio(const PrepareRequest &input,
        AudioExport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        AudioExport out;
        input.inputs.record(bool(input.inputs.audio));
        if (input.inputs.audio) {
            out.source = input.inputs.audio;
        } else if (!input.source.catalog.audio_shared(
                       input.source.installation, input.source.ref, out.source, operation_failure, stop)) {
            return false;
        }
        if (!asset::validate_audio(out.source->data, operation_failure)) {
            return false;
        }

        if (const auto unavailable = std::get_if<asset::AudioUnavailable>(&out.source->data)) {
            operation_failure = diagnostics::Failure{unavailable->code, unavailable->message};
            return false;
        }
        const auto &data = std::get<asset::AudioDecoded>(out.source->data);
        if (data.audio.samples.empty()) {
            operation_failure = diagnostics::Failure{"audio_pcm_absent",
                qcodex::localization::message("message.audio.audio_document_contains_no_content_samples_for_export")};
            return false;
        }
        if (!out.verify(operation_failure)) {
            return false;
        }

        input.inputs.audio = out.source;
        operation_output = std::move(out);
        return true;
    }
    bool record_audio(const AudioExport &prepared,
        Transaction &transaction,
        const std::filesystem::path &file,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto &data = std::get<asset::AudioDecoded>(prepared.source->data);
        std::string pcm_hash;
        if (!crypto::sha256(std::as_bytes(std::span(data.audio.samples)), pcm_hash, operation_failure, stop)) {
            return false;
        }
        if (!transaction.record(file,
                "primary",
                operation_failure,
                glz::obj{"pcm_sha256",
                    pcm_hash,
                    "frames",
                    data.audio.samples.size() / data.audio.channels,
                    "sample_rate",
                    data.audio.sample_rate,
                    "channels",
                    data.audio.channels,
                    "bits_per_sample",
                    16,
                    "channel_order",
                    "provider_indices",
                    "speaker_positions",
                    "unspecified"})) {
            return false;
        }

        return prepared.verify(operation_failure);
    }
} // namespace qcodex::exporting::detail
