#include "sndasset.hpp"
#include <qcodex/audio/codec.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <array>

namespace qcodex::asset_readers::ff24::native::sndasset {
    using iw_fastfile::data_word;

    bool raw_opus(ByteSpan root, const Layout &layout, RawOpus &output, diagnostics::Failure &failure) {
        if (root.size() != layout.root.size) {
            failure = {"invalid_content", "FF24 sound root does not match the selected layout"};
            return false;
        }
        const auto word = [&](std::string_view name, std::size_t size) {
            return data_word(root.subspan(layout.root.at(name), size));
        };
        if (word("registered_asset_key", 8) >> 63) {
            failure = {"reference_only", "This FF24 sound record declares a reference to another definition"};
            return false;
        }
        const auto selector = root[layout.root.at("codec_selector")];
        if (selector != layout.opus_selector) {
            if (selector == layout.procedural_selector) {
                failure = {"procedural_sound", "This sound asset contains an ADM3 procedural model"};
            } else if (selector == layout.reverb_selector) {
                failure = {"reverb_source", "This sound asset contains a reverb source"};
            } else if (selector == layout.empty_selector && !word("resident_key_or_inline_descriptor", 8) &&
                !word("external_stream_key", 8) && !word("sample_frames", 4)) {
                failure = {"no_stream_reference", "This sound asset is the empty default record"};
            } else {
                failure = {"unsupported_audio_codec", "The FF24 sound codec is outside the verified Raw Opus path"};
            }
            return false;
        }
        if (word("resident_backing", 8)) {
            failure = {
                "unsupported_audio_backing", "The FF24 inline resident backing form is not verified for playback"};
            return false;
        }
        const auto local = word("resident_key_or_inline_descriptor", 8), external = word("external_stream_key", 8);
        if (bool(local) == bool(external)) {
            failure = {local ? "ambiguous_stream" : "no_stream_reference",
                local ? "The FF24 sound record declares both resident and external keys"
                      : "The FF24 sound record has no stream reference"};
            return false;
        }
        if (local && word("resident_pcm_prefix_bytes", 4)) {
            failure = {"unsupported_pcm_prefix",
                "No FF24 Raw Opus record with a nonempty resident PCM prefix has been verified"};
            return false;
        }
        RawOpus result{local ? local : external,
            static_cast<std::uint32_t>(word("seek_table_bytes", 4)),
            static_cast<std::uint32_t>(word("encoded_audio_bytes", 4)),
            static_cast<std::uint32_t>(word("sample_frames", 4)),
            static_cast<std::uint32_t>(word("sample_rate_hz", 4)),
            root[layout.root.at("channel_count")],
            local != 0};
        // 已验 Raw Opus 包为 48 kHz、每包 960 帧，第一整包用于启动解码状态。
        const auto packets = (std::uint64_t(result.frames) + 959) / 960 + 1;
        if (!result.frames || result.rate != 48000 || (result.channel_count != 1 && result.channel_count != 2) ||
            result.seek_bytes != packets * 4 || !result.encoded_bytes) {
            failure = {
                "unsupported_audio_layout", "FF24 Raw Opus header differs from the verified frame and seek layout"};
            return false;
        }
        if (std::uint64_t(result.frames) * result.channel_count * sizeof(std::int16_t) > 128ull * 1024 * 1024) {
            failure = {"resource_limit", "Decoded FF24 audio exceeds the supported PCM size"};
            return false;
        }
        output = result;
        return true;
    }

    bool decode(const RawOpus &header,
        const Layout &layout,
        ByteSpan storage,
        ByteSpan preload,
        asset::AudioDecoded &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const std::size_t body_size = std::uint64_t(header.seek_bytes) + header.encoded_bytes;
        const auto &wrapper = layout.resident_wrapper;
        const std::size_t start = header.resident ? wrapper.size : 0;
        if (storage.size() < start || storage.size() - start < body_size ||
            storage.size() - start - body_size > layout.max_stream_padding ||
            std::ranges::any_of(storage.subspan(start + body_size), [](auto value) {
            return value != 0;
        })) {
            failure = {"invalid_audio_extent", "FF24 sound stream size or trailing bytes differ from its declaration"};
            return false;
        }
        if (header.resident &&
            (data_word(storage.subspan(wrapper.at("reserved_zero"), 8)) ||
                data_word(storage.subspan(wrapper.at("payload_token"), 8)) != layout.resident_token ||
                data_word(storage.subspan(wrapper.at("payload_length"), 4)) != body_size)) {
            failure = {
                "invalid_audio_wrapper", "FF24 resident Raw Opus wrapper differs from the verified 32-byte form"};
            return false;
        }
        const auto seek = storage.subspan(start, header.seek_bytes);
        const auto encoded = storage.subspan(start + seek.size(), header.encoded_bytes);
        if (preload.size() > encoded.size() || !std::ranges::equal(preload, encoded.first(preload.size()))) {
            failure = {"audio_preload_mismatch", "FF24 inline preload differs from the start of its encoded stream"};
            return false;
        }
        audio::OpusDecoder decoder;
        if (!audio::OpusDecoder::open(header.rate, header.channel_count, decoder, failure)) {
            return false;
        }
        asset::AudioDecoded result;
        result.packet_count = header.seek_bytes / 4;
        result.decoded_samples = result.packet_count * 960;
        result.end_trim_samples = header.frames;
        result.end_trim_ratio = float(header.frames) / float(result.decoded_samples);
        result.duration_secs = double(header.frames) / header.rate;
        result.audio.sample_rate = header.rate;
        result.audio.channels = header.channel_count;
        const auto target_samples = std::size_t(header.frames) * header.channel_count;
        result.audio.samples.reserve(target_samples);
        std::array<std::int16_t, 960 * 2> pcm;
        const auto frame = std::span(pcm).first(960 * header.channel_count);
        std::size_t at = 0;
        bool preload_boundary = preload.empty();
        for (std::size_t packet = 0; packet < result.packet_count; ++packet) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (data_word(seek.subspan(4 * packet, 4)) != at || encoded.size() - at < 2) {
                failure = {"invalid_audio_seek", "FF24 seek entry does not identify the next encoded packet"};
                return false;
            }
            const auto length = data_word(encoded.subspan(at, 2));
            at += 2;
            if (!length || length > encoded.size() - at) {
                failure = {"invalid_audio_packet", "FF24 Opus packet length exceeds its encoded region"};
                return false;
            }
            std::size_t frames;
            if (!decoder.decode(encoded.subspan(at, length), frame, frames, failure)) {
                return false;
            }
            if (frames != 960) {
                failure = {"invalid_audio_packet", "FF24 Raw Opus packet did not decode to 960 sample frames"};
                return false;
            }
            at += length;
            preload_boundary = preload_boundary || at == preload.size();
            if (packet) {
                const auto keep = (std::min)(frame.size(), target_samples - result.audio.samples.size());
                result.audio.samples.insert(result.audio.samples.end(), frame.begin(), frame.begin() + keep);
            }
        }
        if (at != encoded.size() || !preload_boundary || result.audio.samples.size() != target_samples) {
            failure = {"invalid_audio_extent", "FF24 packet or preload boundary differs from its declared extent"};
            return false;
        }
        result.diagnostics.push_back({"decode_structure",
            "The first 960-frame packet primes the decoder. PCM ends at the declared frame count for offline playback."});
        output = std::move(result);
        return true;
    }
}
