#include "ealayer3.hpp"

#include <qcodex/audio/mpeg_layer3.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>

namespace qcodex::asset_readers::frostbite {
    namespace {
        constexpr std::uint32_t granule_frames = 576;

        struct Packet {
            View compressed, pcm;
            std::uint16_t pcm_frames = 0;
        };

        /** @brief 解开 2/6 字节原包头，将压缩区与内嵌 PCM 保留为同一块的只读区间。 */
        bool read_packet(View &block, std::uint32_t channels, Packet &output, diagnostics::Failure &failure) {
            if (block.size() < 2) {
                return invalid_content(failure, "L32P packet has no complete header");
            }
            const auto header = std::byteswap(little<std::uint16_t>(block, 0));
            const auto size = static_cast<std::size_t>(header & 0xfff);
            const auto header_bytes = header & 0x8000 ? 6u : 2u;
            if (((header >> 14) & 1u) + 1 != channels || (header & 0x3000) || size < header_bytes ||
                size > block.size()) {
                return invalid_content(failure, "L32P packet length or channel grouping is inconsistent");
            }
            Packet result;
            auto compressed = size - header_bytes;
            if (header_bytes == 6) {
                const auto control = std::byteswap(little<std::uint32_t>(block, 2));
                if (control >> 20) {
                    return unavailable_content(failure, "L32P packet has an unverified PCM mode or offset");
                }
                result.pcm_frames = static_cast<std::uint16_t>((control >> 10) & 1023);
                compressed = control & 1023;
            }
            const auto pcm_bytes = std::size_t{result.pcm_frames} * channels * 2;
            if (header_bytes + compressed + pcm_bytes != size || result.pcm_frames > granule_frames ||
                (!result.pcm_frames && !compressed)) {
                return invalid_content(failure, "L32P packet payload does not match its declared ranges");
            }
            result.compressed = block.subspan(header_bytes, compressed);
            result.pcm = block.subspan(header_bytes + compressed, pcm_bytes);
            block = block.subspan(size);
            output = result;
            return true;
        }

        struct Granule {
            Packet packet;
            std::uint32_t output_frame = 0, frames = 0, payload_bits = 0;
            std::uint8_t mode = 0, extension = 0, index = 0, rate_index = 0, payload_at = 0;
            std::array<std::uint8_t, 2> scfsi{};
            std::array<std::uint64_t, 2> side_information{};
        };

        std::uint64_t read_bits(View bytes, std::size_t &at, unsigned count) {
            std::uint64_t value = 0;
            for (unsigned bit = 0; bit < count; ++bit, ++at) {
                value = (value << 1) | ((bytes[at / 8] >> (7 - at % 8)) & 1u);
            }
            return value;
        }

        bool read_granule(Granule &granule, std::uint32_t rate, std::uint32_t channels, diagnostics::Failure &failure) {
            const auto bytes = granule.packet.compressed;
            if (bytes.size() < 2 || bytes[0] >> 6 != 3) {
                return unavailable_content(failure, "L32P granule does not use the verified MPEG-1 layout");
            }
            granule.rate_index = (bytes[0] >> 4) & 3;
            granule.mode = (bytes[0] >> 2) & 3;
            granule.extension = bytes[0] & 3;
            granule.index = bytes[1] >> 7;
            constexpr std::array rates{44100u, 48000u, 32000u, 0u};
            const auto header_bits = 9 + channels * (59 + granule.index * 4);
            if (rate != rates[granule.rate_index] || (granule.mode == 3 ? 1u : 2u) != channels ||
                header_bits > bytes.size() * 8) {
                return invalid_content(failure, "L32P MPEG granule metadata disagrees with its packet");
            }
            std::size_t at = 9;
            if (granule.index) {
                for (std::uint32_t channel = 0; channel < channels; ++channel) {
                    granule.scfsi[channel] = static_cast<std::uint8_t>(read_bits(bytes, at, 4));
                }
            }
            for (std::uint32_t channel = 0; channel < channels; ++channel) {
                const auto side = read_bits(bytes, at, 59);
                granule.side_information[channel] = side;
                granule.payload_bits += static_cast<std::uint32_t>(side >> 47);
            }
            granule.payload_at = static_cast<std::uint8_t>(at);
            return (at + granule.payload_bits + 7) / 8 == bytes.size() ||
                invalid_content(failure, "L32P granule payload does not close at the packet boundary");
        }

        struct BitOutput {
            std::span<std::uint8_t> bytes;
            std::size_t at = 0;

            void write(std::uint64_t value, unsigned count) {
                while (count) {
                    --count;
                    bytes[at / 8] |= static_cast<std::uint8_t>(((value >> count) & 1) << (7 - at % 8));
                    ++at;
                }
            }

            void append(View source, std::size_t start, std::size_t count) {
                while (count) {
                    const auto width = static_cast<unsigned>((std::min)(count, std::size_t{8}));
                    write(read_bits(source, start, width), width);
                    count -= width;
                }
            }
        };

        /** @brief 拼回一个无 bit reservoir 的标准 MPEG-1 帧，保留两组原始 side info 和主数据位。 */
        bool decode_pair(const Granule &first,
            const Granule &second,
            std::uint32_t channels,
            std::uint32_t rate,
            audio::MpegLayer3Decoder &decoder,
            std::span<std::int16_t> pcm,
            diagnostics::Failure &failure) {
            const auto size = 144u * 640000u / rate;
            std::array<std::uint8_t, 2304> encoded{};
            const auto header_bits = channels == 1 ? 168u : 288u;
            if (size > encoded.size() || header_bits + first.payload_bits + second.payload_bits > size * 8) {
                return invalid_content(failure, "L32P paired granules exceed the maximum MPEG frame extent");
            }
            BitOutput frame{std::span(encoded).first(size)};
            frame.write(0xfffb, 16);
            frame.write(first.rate_index << 10 | first.mode << 6 | first.extension << 4, 16);
            frame.write(0, channels == 1 ? 14 : 12);
            for (std::uint32_t channel = 0; channel < channels; ++channel) {
                frame.write(second.scfsi[channel], 4);
            }
            for (const auto *granule : {&first, &second}) {
                for (std::uint32_t channel = 0; channel < channels; ++channel) {
                    frame.write(granule->side_information[channel], 59);
                }
            }
            frame.append(first.packet.compressed, first.payload_at, first.payload_bits);
            frame.append(second.packet.compressed, second.payload_at, second.payload_bits);
            return decoder.decode(frame.bytes, rate, channels, pcm, failure);
        }
    }

    struct Layer3Read::State {
        struct Substream {
            audio::MpegLayer3Decoder decoder;
            std::optional<Granule> pending;
        };

        std::uint32_t channels, rate, output_frame = 0, groups = 0;
        std::span<std::int16_t> output;
        std::array<Substream, 4> streams;

        void write(const Granule &granule,
            std::uint32_t first_channel,
            std::uint32_t pair_channels,
            std::span<const std::int16_t> pcm) const {
            for (std::uint32_t frame = 0; frame < granule.frames; ++frame) {
                for (std::uint32_t channel = 0; channel < pair_channels; ++channel) {
                    const auto sample = frame * pair_channels + channel;
                    output[(granule.output_frame + frame) * channels + first_channel + channel] =
                        frame < granule.packet.pcm_frames ? std::bit_cast<std::int16_t>(std::byteswap(
                                                                little<std::uint16_t>(granule.packet.pcm, sample * 2)))
                                                          : pcm[sample];
                }
            }
        }

        bool pair(Substream &stream, const Granule &granule, std::uint32_t channel, diagnostics::Failure &failure) {
            const auto pair_channels = (std::min)(2u, channels - channel);
            std::array<std::int16_t, 2 * granule_frames * 2> samples;
            auto pcm = std::span(samples).first(2 * granule_frames * pair_channels);
            const auto &first = *stream.pending;
            if (!decode_pair(first, granule, pair_channels, rate, stream.decoder, pcm, failure)) {
                return false;
            }
            write(first, channel, pair_channels, pcm.first(granule_frames * pair_channels));
            write(granule, channel, pair_channels, pcm.subspan(granule_frames * pair_channels));
            stream.pending.reset();
            return true;
        }

        bool append(View &block, std::uint32_t channel, std::uint32_t frames, diagnostics::Failure &failure) {
            auto &stream = streams[channel / 2];
            const auto pair_channels = (std::min)(2u, channels - channel);
            Granule granule;
            granule.output_frame = output_frame;
            granule.frames = frames;
            if (!read_packet(block, pair_channels, granule.packet, failure)) {
                return false;
            }
            if (granule.packet.compressed.empty()) {
                if (granule.packet.pcm_frames != frames || stream.pending) {
                    return invalid_content(failure, "L32P PCM-only packet does not fill the authored frame range");
                }
                write(granule, channel, pair_channels, {});
                return true;
            }
            if (!read_granule(granule, rate, pair_channels, failure)) {
                return false;
            }
            if (granule.index != static_cast<std::uint8_t>(stream.pending.has_value())) {
                return invalid_content(failure, "L32P granule order is inconsistent within the substream");
            }
            if (!granule.index) {
                stream.pending = granule;
                return true;
            }
            if (stream.pending->mode != granule.mode || stream.pending->extension != granule.extension) {
                return unavailable_content(failure, "L32P granules use different MPEG channel modes within a pair");
            }
            return pair(stream, granule, channel, failure);
        }
    };

    Layer3Read::Layer3Read(std::uint32_t channels, std::uint32_t rate, std::span<std::int16_t> output)
        : state(std::make_unique<State>(channels, rate, 0, 0, output)) {}

    Layer3Read::~Layer3Read() = default;

    bool Layer3Read::block(View bytes, std::uint32_t frames, diagnostics::Failure &failure, std::stop_token stop) {
        auto &read = *state;
        const auto limit = read.output.size() / read.channels;
        if (read.output_frame > limit || frames > limit - read.output_frame) {
            return invalid_content(failure, "L32P media block exceeds the source PCM frame count");
        }
        while (frames) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto count = (std::min)(frames, granule_frames);
            for (std::uint32_t channel = 0; channel < read.channels; channel += 2) {
                if (!read.append(bytes, channel, count, failure)) {
                    return false;
                }
            }
            ++read.groups;
            read.output_frame += count;
            frames -= count;
        }
        return bytes.empty() || invalid_content(failure, "L32P block has unconsumed packets");
    }

    bool Layer3Read::finish(std::uint32_t &packet_groups, diagnostics::Failure &failure) {
        auto &read = *state;
        if (read.output_frame * read.channels != read.output.size()) {
            return invalid_content(failure, "L32P segment does not fill its declared output buffer");
        }
        for (std::uint32_t channel = 0; channel < read.channels; channel += 2) {
            auto &stream = read.streams[channel / 2];
            // 末尾仅有第一 granule 时补空的 MPEG 容器槽；空槽本身没有任何已发布采样。
            if (stream.pending && !read.pair(stream, Granule{}, channel, failure)) {
                return false;
            }
        }
        packet_groups += read.groups;
        return true;
    }
}
