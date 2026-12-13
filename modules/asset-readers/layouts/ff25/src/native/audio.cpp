#include <qcodex/localization/message.hpp>
#include "audio.hpp"
#include "fastfile/package.hpp"
#include "fastfile/transport.hpp"
#include "model_record.hpp"
#include <qcodex/audio/codec.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>
#include <format>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        using namespace fastfile;
        using Span = std::span<const std::uint8_t>;
        std::uint16_t u16(Span bytes, std::size_t at) {
            return std::uint16_t(bytes[at]) | (std::uint16_t(bytes[at + 1]) << 8);
        }
        diagnostics::Failure failure(const char *code, localization::Text message) {
            return {code, std::move(message)};
        }
        struct Header {
            std::uint64_t key = 0;
            bool container = false;
            std::size_t seek = 0, audio = 0;
            std::uint32_t trim = 0, channels = 0;
            std::uint8_t b30 = 0, b31 = 0;
            std::uint16_t f34 = 0, f36 = 0;
            std::uint32_t f38 = 0;
        };
        bool header(Span b,
            const SoundLayout &layout,
            const SoundLayout::Storage &storage,
            Header &operation_output,
            diagnostics::Failure &operation_failure) {
            const auto &wire = layout.root;
            std::uint32_t read_1;
            if (!u32(b, wire.at("word_2c"), read_1, operation_failure)) {
                return false;
            }
            if (read_1) {
                operation_failure = failure("invalid_content",
                    qcodex::localization::message("message.audio.sndasset_0x2c_is_nonzero_unverified_record"));
                return false;
            }

            Header h;
            std::uint64_t key8;
            if (!u64(b, wire.at("external_key_or_dataref_owner"), key8, operation_failure)) {
                return false;
            }
            std::uint64_t key10;
            if (!u64(b, wire.at("inline_token_or_resident_key"), key10, operation_failure)) {
                return false;
            }
            h.b30 = b[wire.at("source_flags")];
            h.b31 = b[wire.at("codec_and_flags")];
            const auto inline_count =
                iw_fastfile::data_word(b.subspan(wire.count_at("inline_token_or_resident_key"), 4));
            const auto cached_pcm = iw_fastfile::data_word(b.subspan(wire.at("cached_pcm_bytes"), 4));
            if (key8) {
                if ((key10 || inline_count || cached_pcm) && !(h.b30 & storage.mask)) {
                    operation_failure = failure("invalid_content",
                        qcodex::localization::message(
                            "message.audio.the_record_branch_with_a_8_stream_key_does_not_match_10_data"));
                    return false;
                }
                h.key = key8;
            } else if (key10) {
                if ((h.b30 & storage.mask) || inline_count || cached_pcm) {
                    operation_failure = failure("invalid_content",
                        qcodex::localization::message("message.audio.10_stream_reference_is_not_a_verified_load_form"));
                    return false;
                }
                h.key = key10;
                h.container = true;
            } else {
                std::uint32_t seek;
                if (!u32(b, wire.at("seek_table_bytes"), seek, operation_failure)) {
                    return false;
                }
                std::uint32_t audio;
                if (!u32(b, wire.at("coded_audio_bytes"), audio, operation_failure)) {
                    return false;
                }
                std::uint32_t trim;
                if (!u32(b, wire.at("sample_frames"), trim, operation_failure)) {
                    return false;
                }
                std::uint64_t name;
                if (!u64(b, wire.at("registered_asset_key"), name, operation_failure)) {
                    return false;
                }
                if (!seek && !audio && !trim && name) {
                    operation_failure = failure("no_stream_reference",
                        localization::message("message.audio.empty_sndasset_record_without_a_stream_reference"));
                    return false;
                }
                operation_failure = failure(
                    "invalid_content", localization::message("message.audio.sndasset_has_no_verified_stream_key"));
                return false;
            }
            std::uint32_t read_2;
            if (!u32(b, wire.at("seek_table_bytes"), read_2, operation_failure)) {
                return false;
            }
            h.seek = read_2;
            std::uint32_t read_3;
            if (!u32(b, wire.at("coded_audio_bytes"), read_3, operation_failure)) {
                return false;
            }
            h.audio = read_3;
            std::uint32_t read_4;
            if (!u32(b, wire.at("sample_frames"), read_4, operation_failure)) {
                return false;
            }
            h.trim = read_4;
            h.channels = b[wire.at("channel_count")];
            h.f34 = u16(b, wire.at("word_34"));
            h.f36 = u16(b, wire.at("word_36"));
            std::uint32_t read_6;
            if (!u32(b, wire.at("word_38"), read_6, operation_failure)) {
                return false;
            }
            h.f38 = read_6;
            if (!h.seek || h.seek % 4) {
                operation_failure = failure("invalid_content",
                    qcodex::localization::message("message.audio.audio_seek_table_is_empty_or_not_aligned_to_4_bytes"));
                return false;
            }
            if (u16(b, wire.at("sample_rate_hz")) != 48000) {
                operation_failure = failure("invalid_content",
                    qcodex::localization::message("message.audio.audio_sample_rate_is_not_the_verified_48000_hz"));
                return false;
            }
            if (h.channels != 1 && h.channels != 2 && h.channels != 4 && h.channels != 8) {
                operation_failure = failure("invalid_content",
                    qcodex::localization::message(
                        "message.audio.audio_channel_count_is_outside_the_verified_set_1_2_4_8"));
                return false;
            }
            const auto count = h.seek / 4;
            if (std::uint64_t(count) * 960 * h.channels * 2 > 128 * 1024 * 1024) {
                operation_failure = failure("resource_limit",
                    qcodex::localization::message("message.audio.audio_pcm_exceeds_the_original_128_mib_limit"));
                return false;
            }
            if (h.audio > count * (std::max)(std::size_t(h.channels / 2), std::size_t(1)) * 1278) {
                operation_failure = failure("packet_region_over_max",
                    qcodex::localization::message(
                        "message.audio.packet_region_exceeds_the_verified_substream_layout_limit"));
                return false;
            }
            operation_output = std::move(h);
            return true;
        }
        /** @brief 从完整 FF 内联编码区重建解码所用的 seek 索引，索引不作为原始数据发布。 */
        bool index_inline(const Header &header,
            Span coded,
            std::vector<std::uint8_t> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::vector<std::uint8_t> indexed(header.seek + coded.size());
            std::size_t at = 0;
            for (std::size_t entry = 0; entry < header.seek; entry += 4) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (coded.size() - at < 2) {
                    failure = {"invalid_audio_packet", "FF25 inline Opus ends before its declared packet count"};
                    return false;
                }
                const auto length = std::size_t(u16(coded, at));
                if (!length || length > coded.size() - at - 2) {
                    failure = {"invalid_audio_packet", "FF25 inline Opus packet exceeds its serialized range"};
                    return false;
                }
                for (std::size_t byte = 0; byte < 4; ++byte) {
                    indexed[entry + byte] = static_cast<std::uint8_t>(at >> (8 * byte));
                }
                at += length + 2;
            }
            if (at != coded.size()) {
                failure = {"invalid_audio_extent", "FF25 inline Opus has bytes beyond its declared packet count"};
                return false;
            }
            std::copy(coded.begin(), coded.end(), indexed.begin() + header.seek);
            output = std::move(indexed);
            return true;
        }

        /** @brief 核对短内联前缀与完整编码区及其包边界。 */
        bool verify_inline_prefix(const Header &header, Span body, Span prefix, diagnostics::Failure &failure) {
            if (body.size() < header.seek + header.audio || prefix.size() >= header.audio ||
                !std::ranges::equal(prefix, body.subspan(header.seek, prefix.size()))) {
                failure = {"audio_preload_mismatch", "FF25 inline Opus prefix differs from its external coded stream"};
                return false;
            }
            const auto seek = body.first(header.seek);
            for (std::size_t at = 0; at < seek.size(); at += 4) {
                if (iw_fastfile::data_word(seek.subspan(at, 4)) == prefix.size()) {
                    return true;
                }
            }
            failure = {"audio_preload_mismatch", "FF25 inline Opus prefix does not end at an external packet boundary"};
            return false;
        }

        bool tag(std::uint8_t value) {
            return value == 0xf8 || value == 0xfc || value == 0x78;
        }
        bool locate(const Header &h, Span bytes, Span &operation_output, diagnostics::Failure &operation_failure) {
            if (!h.container) {
                operation_output = bytes;
                return true;
            }
            const auto declared = h.seek + h.audio;
            if (bytes.size() < declared) {
                operation_failure = failure("object_truncated",
                    qcodex::localization::message("message.audio.container_payload_is_smaller_than_declared"));
                return false;
            }
            const auto limit = (std::min)(bytes.size() - declared, std::size_t(256));
            for (std::size_t at = 0; at <= limit; ++at) {
                const auto body = bytes.subspan(at);
                if (body.size() - declared > 15 || std::ranges::any_of(body.subspan(declared), [](auto v) {
                    return v != 0;
                })) {
                    continue;
                }
                std::uint32_t first;
                if (!u32(body, 0, first, operation_failure)) {
                    return false;
                }
                if (first) {
                    continue;
                }
                std::uint32_t last;
                if (!u32(body, h.seek - 4, last, operation_failure)) {
                    return false;
                }
                if (std::uint64_t(last) + 2 > h.audio || h.seek + 2 >= declared || !tag(body[h.seek + 2])) {
                    continue;
                }
                operation_output = std::move(body);
                return true;
            }
            operation_failure = failure("container_payload_mismatch",
                qcodex::localization::message(
                    "message.audio.container_payload_has_no_raw_audio_object_matching_the_declared_geometry"));
            return false;
        }
        struct Substream {
            std::size_t start = 0, end = 0;
            std::uint8_t toc = 0;
        };
        bool split(Span payload,
            std::size_t count,
            std::vector<Substream> &operation_output,
            diagnostics::Failure &operation_failure) {
            std::vector<Substream> out;
            std::size_t at = 0;
            for (std::size_t n = 0; n < count; ++n) {
                if (at >= payload.size()) {
                    operation_failure = failure("substream_split_failed",
                        qcodex::localization::message("message.audio.substream_starts_beyond_the_payload"));
                    return false;
                }
                const auto toc = payload[at++];
                if (toc != 0xfc) {
                    operation_failure = failure("channel_layout_mismatch",
                        qcodex::localization::message("message.audio.multichannel_substream_toc_is_not_0xfc"));
                    return false;
                }
                std::size_t size = 0;
                if (n + 1 < count) {
                    if (at >= payload.size()) {
                        operation_failure = failure("substream_split_failed",
                            qcodex::localization::message("message.audio.substream_lacks_a_length_code"));
                        return false;
                    }
                    size = payload[at++];
                    if (size >= 252) {
                        if (at >= payload.size()) {
                            operation_failure = failure("substream_split_failed",
                                qcodex::localization::message(
                                    "message.audio.substream_two_byte_length_code_is_incomplete"));
                            return false;
                        }
                        size += 4 * std::size_t(payload[at++]);
                    }
                } else {
                    size = payload.size() - at;
                }
                if (!size || size > 1275) {
                    operation_failure = failure("frame_len_over_max",
                        qcodex::localization::message("message.audio.substream_frame_length_is_outside_1_1275"));
                    return false;
                }
                if (size > payload.size() - at) {
                    operation_failure = failure("substream_split_failed",
                        qcodex::localization::message("message.audio.substream_frame_exceeds_the_payload"));
                    return false;
                }
                out.push_back({at, at + size, toc});
                at += size;
            }
            operation_output = std::move(out);
            return true;
        }
        bool decode(const Header &h,
            Span bytes,
            asset::AudioDecoded &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            const auto declared = h.seek + h.audio;
            if (bytes.size() < declared) {
                operation_failure = failure("object_truncated",
                    qcodex::localization::message("message.audio.xsub_object_is_smaller_than_the_audio_declaration"));
                return false;
            }
            if (bytes.size() > declared + 15) {
                operation_failure = failure("object_oversize",
                    qcodex::localization::message(
                        "message.audio.audio_object_exceeds_its_declaration_plus_15_bytes_of_padding"));
                return false;
            }
            if (std::ranges::any_of(bytes.subspan(declared), [](auto v) {
                return v != 0;
            })) {
                operation_failure = failure("padding_nonzero",
                    qcodex::localization::message("message.audio.audio_object_has_nonzero_trailing_padding"));
                return false;
            }
            const auto count = h.seek / 4;
            std::uint32_t previous = 0;
            for (std::size_t n = 0; n < count; ++n) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                std::uint32_t offset;
                if (!u32(bytes, n * 4, offset, operation_failure)) {
                    return false;
                }
                if (!n && offset) {
                    operation_failure = failure(
                        "seek_first_nonzero", qcodex::localization::message("message.audio.audio_seek_0_is_not_0"));
                    return false;
                }
                if (n && offset <= previous) {
                    operation_failure = failure("seek_not_monotonic",
                        qcodex::localization::message("message.audio.audio_seek_table_is_not_strictly_increasing"));
                    return false;
                }
                previous = offset;
            }
            if (std::uint64_t(previous) + 2 > h.audio) {
                operation_failure = failure("packet_overrun",
                    qcodex::localization::message("message.audio.final_packet_offset_exceeds_the_packet_region"));
                return false;
            }
            struct Packet {
                std::size_t at = 0, size = 0;
            };
            std::vector<Packet> plan;
            for (std::size_t n = 0; n < count; ++n) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                std::uint32_t read_1;
                if (!u32(bytes, n * 4, read_1, operation_failure)) {
                    return false;
                }
                const auto offset = std::size_t(read_1);
                std::size_t gap = h.audio - offset;
                if (n + 1 < count) {
                    std::uint32_t next;
                    if (!u32(bytes, (n + 1) * 4, next, operation_failure)) {
                        return false;
                    }
                    gap = std::size_t(next) - offset;
                }
                const auto at = h.seek + offset;
                const auto size = std::size_t(u16(bytes, at));
                if (gap < 2 || size != gap - 2) {
                    operation_failure = failure("len16_mismatch",
                        qcodex::localization::message("message.audio.audio_packet_length_does_not_match_the_seek_gap"));
                    return false;
                }
                if (!size) {
                    operation_failure = failure(
                        "zero_len_packet", qcodex::localization::message("message.audio.audio_packet_length_is_zero"));
                    return false;
                }
                if (h.channels <= 2) {
                    if (size == 1) {
                        operation_failure = failure("frame_len_zero",
                            qcodex::localization::message("message.audio.audio_frame_length_is_zero"));
                        return false;
                    }
                    if (size - 1 > 1275) {
                        operation_failure = failure("frame_len_over_max",
                            qcodex::localization::message(
                                "message.audio.audio_frame_exceeds_the_rfc_single_frame_limit"));
                        return false;
                    }
                }
                const auto toc = bytes[at + 2];
                if (!tag(toc)) {
                    operation_failure = failure("tag_invalid",
                        qcodex::localization::message("message.audio.audio_toc_is_outside_the_set_0x78_0xf8_0xfc"));
                    return false;
                }
                if (h.channels <= 2 && bool(toc & 4) != (h.channels == 2)) {
                    operation_failure = failure("toc_channel_mismatch",
                        qcodex::localization::message(
                            "message.audio.audio_toc_channel_bit_does_not_match_the_declaration"));
                    return false;
                }
                if (h.channels > 2 && toc != 0xfc) {
                    operation_failure = failure("channel_layout_mismatch",
                        qcodex::localization::message(
                            "message.audio.the_first_multichannel_substream_does_not_use_a_stereo_toc"));
                    return false;
                }
                plan.push_back({at + 2, size});
            }
            if (count != (std::uint64_t(h.trim) + 320 + 959) / 960) {
                operation_failure = failure("end_trim_out_of_band",
                    qcodex::localization::message("message.audio.audio_packet_count_does_not_match_ceil_f28_320_960"));
                return false;
            }
            const auto substreams = h.channels > 2 ? h.channels / 2 : 1;
            std::vector<audio::OpusDecoder> decoders;
            for (std::uint32_t n = 0; n < substreams; ++n) {
                qcodex::audio::OpusDecoder read_2;
                if (!audio::OpusDecoder::open(48000, h.channels > 2 ? 2 : h.channels, read_2, operation_failure)) {
                    return false;
                }
                decoders.emplace_back(std::move(read_2));
            }
            const auto channels = h.channels;
            asset::AudioDecoded out;
            out.packet_count = static_cast<std::uint32_t>(count);
            out.decoded_samples = static_cast<std::uint32_t>(count * 960);
            out.audio.samples.reserve(count * 960 * channels);
            std::vector<std::int16_t> buffer(960 * (std::min)(channels, 2u)), frame(960 * channels);
            std::vector<std::uint8_t> packet(1276);
            for (const auto &p : plan) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto payload = bytes.subspan(p.at, p.size);
                if (channels <= 2) {
                    std::size_t read_3;
                    if (!decoders[0].decode(payload, buffer, read_3, operation_failure)) {
                        return false;
                    }
                    if (read_3 != 960) {
                        operation_failure = failure("decode_samples_mismatch",
                            qcodex::localization::message("message.audio.decoded_opus_packet_sample_count_is_not_960"));
                        return false;
                    }

                    out.audio.samples.insert(out.audio.samples.end(), buffer.begin(), buffer.end());
                } else {
                    std::vector<Substream> streams;
                    if (!split(payload, substreams, streams, operation_failure)) {
                        return false;
                    }
                    for (std::size_t s = 0; s < streams.size(); ++s) {
                        const auto &part = streams[s];
                        const auto size = part.end - part.start;
                        packet[0] = part.toc;
                        std::copy(payload.begin() + part.start, payload.begin() + part.end, packet.begin() + 1);
                        std::size_t read_4;
                        if (!decoders[s].decode(Span(packet).first(size + 1), buffer, read_4, operation_failure)) {
                            return false;
                        }
                        if (read_4 != 960) {
                            operation_failure = failure("decode_samples_mismatch",
                                qcodex::localization::message(
                                    "message.audio.decoded_opus_substream_sample_count_is_not_960"));
                            return false;
                        }

                        for (std::size_t i = 0; i < 960; ++i) {
                            frame[(i * substreams + s) * 2] = buffer[i * 2];
                            frame[(i * substreams + s) * 2 + 1] = buffer[i * 2 + 1];
                        }
                    }
                    out.audio.samples.insert(out.audio.samples.end(), frame.begin(), frame.end());
                }
            }
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto start = (std::min)(std::size_t(320), std::size_t(out.decoded_samples));
            const auto end = (std::min)(std::size_t(320) + h.trim, std::size_t(out.decoded_samples));
            std::move(out.audio.samples.begin() + start * channels,
                out.audio.samples.begin() + end * channels,
                out.audio.samples.begin());
            out.audio.samples.resize((end - start) * channels);
            operation_output = std::move(out);
            return true;
        }
        std::string hex(Span bytes) {
            std::string out;
            out.reserve(bytes.size() * 2);
            constexpr char digits[] = "0123456789abcdef";
            for (auto b : bytes) {
                out += digits[b >> 4];
                out += digits[b & 15];
            }
            return out;
        }
    } // namespace
    bool audio_input(const fastfile::PackageGraph &graph,
        fastfile::zone::View header,
        AudioInput &output,
        diagnostics::Failure &failure) {
        AudioInput input;
        const fastfile::LoadedZone *owner;
        if (!graph.origin(header, owner, failure)) {
            return false;
        }
        const auto &wire = owner->session->wire_body();
        const auto &layouts = *wire.model_layouts;
        if (!layouts.sound_failure.code.empty()) {
            failure = layouts.sound_failure;
            return false;
        }
        const auto &sound = layouts.sound;
        const auto &layout = sound.root;
        if (!graph.bytes(header, input.root, failure)) {
            return false;
        }
        if (input.root.size() != layout.size) {
            failure = {
                "invalid_content", localization::message("message.source.audio_body_size_does_not_match_the_contract")};
            return false;
        }
        if (sound.storage(wire.source_changelist).inline_bytes(input.root[layout.at("source_flags")])) {
            const auto length =
                iw_fastfile::data_word(input.root.subspan(layout.count_at("inline_token_or_resident_key"), 4));
            if (length) {
                std::optional<fastfile::zone::View> bound;
                if (!graph.resolve(header, layout.at("inline_token_or_resident_key"), bound, failure)) {
                    return false;
                }
                if (!bound) {
                    failure = {"missing_inline_audio", "FF25 sndasset declares an unbound inline stream"};
                    return false;
                }
                fastfile::zone::View encoded;
                const fastfile::LoadedZone *encoded_owner;
                if (!graph.subview(*bound, 0, length, encoded, failure) ||
                    !graph.bytes(encoded, input.inline_bytes, failure) || !graph.origin(encoded, encoded_owner, failure) ||
                    !io::encode_path(encoded_owner->source.path, input.inline_source, failure)) {
                    return false;
                }
            }
        }
        input.layout = &sound;
        input.source_changelist = wire.source_changelist;
        output = std::move(input);
        return true;
    }

    bool read_audio(const AudioInput &input,
        const AudioStreamReader &read,
        asset::AudioData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const auto bytes = input.root;
        const auto inline_bytes = input.inline_bytes;
        if (!input.layout || bytes.size() != input.layout->root.size) {
            operation_failure = {"invalid_content", "FF25 sound input has no matching source layout"};
            return false;
        }
        const auto &layout = *input.layout;
        const auto &storage = layout.storage(input.source_changelist);
        try {
            asset::AudioData prepared_value;
            diagnostics::Failure prepared_failure;
            const bool prepared = [&]() -> bool {
                Header h;
                if (!header(bytes, layout, storage, h, prepared_failure)) {
                    return false;
                }
                if (!inline_bytes.empty() &&
                    (!storage.inline_bytes(h.b30) || (h.b31 & layout.codec_mask) != layout.opus_codec || h.container ||
                        iw_fastfile::data_word(bytes.subspan(layout.root.at("cached_pcm_bytes"), 4)) ||
                        inline_bytes.size() !=
                            iw_fastfile::data_word(
                                bytes.subspan(layout.root.count_at("inline_token_or_resident_key"), 4)) ||
                        inline_bytes.size() > h.audio)) {
                    prepared_failure = {
                        "unsupported_inline_audio", "FF25 inline sound differs from the verified coded Opus form"};
                    return false;
                }
                const auto declared = h.seek + h.audio;
                StreamData stream;
                const bool complete_inline = !inline_bytes.empty() && inline_bytes.size() == h.audio;
                Span body;
                if (complete_inline) {
                    if (!index_inline(h, inline_bytes, stream.bytes, prepared_failure, stop)) {
                        return false;
                    }
                    stream.source = input.inline_source;
                    body = stream.bytes;
                } else {
                    if (!read(h.key,
                            declared,
                            declared + 15 + (h.container ? 256 : 0),
                            h.container,
                            stream,
                            prepared_failure)) {
                        return false;
                    }
                    if (!locate(h, stream.bytes, body, prepared_failure)) {
                        return false;
                    }
                    if (!inline_bytes.empty() && !verify_inline_prefix(h, body, inline_bytes, prepared_failure)) {
                        return false;
                    }
                }
                if ((stop).stop_requested()) {
                    prepared_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (body.size() >= 2 && u16(body, 0) == 0xf01d) {
                    prepared_failure = failure("not_bare_audio_object",
                        qcodex::localization::message("message.audio.audio_stream_object_is_still_an_f01d_container"));
                    return false;
                }
                asset::AudioDecoded result;
                if (!decode(h, body, result, prepared_failure, stop)) {
                    return false;
                }
                result.logical_key = std::format("{:016x}", h.key);
                result.stream_source = std::move(stream.source);
                if (!inline_bytes.empty()) {
                    result.diagnostics.push_back({complete_inline ? "inline_raw_opus" : "inline_opus_prefix",
                        complete_inline ? "Decoded the complete FF inline Opus stream"
                                        : "FF inline prefix was verified against the complete XSUB stream"});
                }
                for (const auto &location : stream.audio_locations) {
                    result.diagnostics.push_back({"stream_location",
                        std::format("{} offset={} stored_bytes={} (same decoded stream content)",
                            location.source,
                            location.offset,
                            location.stored_size)});
                }
                std::string read_1;
                const auto original = complete_inline ? inline_bytes : Span(stream.bytes);
                if (!crypto::sha256(std::as_bytes(original), read_1, prepared_failure, stop)) {
                    return false;
                }
                result.stream_sha256 = std::move(read_1);
                result.audio.sample_rate = 48000;
                result.audio.channels = h.channels;
                result.end_trim_samples = h.trim;
                result.end_trim_ratio = float(h.trim) / float(result.decoded_samples);
                result.duration_secs = double(h.trim) / 48000.0;
                if (h.container) {
                    result.diagnostics.push_back({"offset10_stream_reference",
                        qcodex::localization::message(
                            "message.audio.8_has_no_key_10_is_a_stream_reference_f01d_is_unpacked_using")});
                }
                result.diagnostics.push_back({"field_0x30",
                    qcodex::localization::message(
                        "message.audio.0x30_semantics_beyond_the_verified_load_branch_are_not_interpreted",
                        {std::format("{:#04x}", h.b30)})});
                result.diagnostics.push_back({"field_0x31",
                    qcodex::localization::message(
                        "message.audio.0x31_recorded_only", {std::format("{:#04x}", h.b31)})});
                result.diagnostics.push_back(
                    {"field_0x34", qcodex::localization::message("message.audio.0x34_recorded_only", {h.f34})});
                result.diagnostics.push_back(
                    {"field_0x36", qcodex::localization::message("message.audio.0x36_recorded_only", {h.f36})});
                result.diagnostics.push_back({"field_0x38",
                    qcodex::localization::message(
                        "message.audio.0x38_recorded_only", {std::format("{:#010x}", h.f38)})});
                if (h.channels > 2) {
                    result.diagnostics.push_back({"speaker_roles_unproven",
                        qcodex::localization::message(
                            "message.audio.output_follows_stereo_substream_order_speaker_roles_are_unverified")});
                }
                result.diagnostics.push_back({"decode_structure",
                    qcodex::localization::message(
                        "message.audio.samples_channel_320_preroll_content_final_frame_remainder_content_window_trimmed",
                        {result.decoded_samples, h.trim})});
                asset::AudioData out = std::move(result);
                prepared_value = std::move(out);
                return true;
            }();
            if (prepared) {
                operation_output = std::move(prepared_value);
                return true;
            }
            const auto &error = prepared_failure;
            if (error.kind == diagnostics::FailureKind::cancelled) {
                operation_failure = diagnostics::Failure(error);
                return false;
            }
            const auto code = error.code == "missing_stream" ? "missing_source" : error.code;
            operation_output = asset::AudioUnavailable{code,
                error.code == "missing_stream"
                    ? localization::message(
                          "message.audio.key_absent_from_local_xsub_cdn_audio_sources_are_not_used", {error.message})
                    : error.message,
                hex(bytes)};
            return true;

        } catch (const std::bad_alloc &) {
            operation_output = asset::AudioUnavailable{"resource_limit",
                qcodex::localization::message("message.audio.could_not_allocate_audio_decoding_buffer"),
                hex(bytes)};
            return true;
        }
    }
} // namespace qcodex::asset_readers::ff25::native
