#include "content.hpp"
#include "ealayer3.hpp"

#include <qcodex/asset/data.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <format>

namespace qcodex::asset_readers::frostbite {
    namespace {
        template<typename T> T big(View bytes, std::size_t at) {
            return std::byteswap(little<T>(bytes, at));
        }

        constexpr std::uint32_t name_hash(std::string_view name) {
            std::uint32_t hash = 5381;
            for (const unsigned char byte : name) {
                hash = (hash * 33) ^ byte;
            }
            return hash;
        }

        /** @brief NewWave 的单语种原始表，以实际字段哈希与存储方式读列。 */
        struct Bank {
            struct Dataset {
                View fields;
                std::uint32_t rows = 0;
            };

            View bytes;
            bool swapped = false;
            std::uint32_t data = 0;
            std::map<std::uint32_t, Dataset> datasets;

            template<typename T> T number(View view, std::size_t at) const {
                return swapped ? big<T>(view, at) : little<T>(view, at);
            }

            bool parse(View source, diagnostics::Failure &failure) {
                if (source.size() < 40 ||
                    (std::memcmp(source.data(), "SBle", 4) && std::memcmp(source.data(), "SBbe", 4))) {
                    return invalid_content(failure, "NewWave has no supported bank header");
                }
                swapped = source[2] == 'b';
                const auto extent = number<std::uint32_t>(source, 4);
                if (extent < 40 || extent > source.size()) {
                    return invalid_content(failure, "NewWave bank length exceeds its declared wrapper segment");
                }
                bytes = source.first(extent);
                const auto count = number<std::uint16_t>(bytes, 10);
                const auto table = number<std::uint32_t>(bytes, 24);
                data = number<std::uint32_t>(bytes, 32);
                if (!contains(bytes, table, 8ull * count) || data > bytes.size()) {
                    return invalid_content(failure, "NewWave dataset table exceeds the bank");
                }
                for (std::size_t n = 0; n < count; ++n) {
                    const auto at = number<std::uint32_t>(bytes, table + n * 8);
                    if (!contains(bytes, at, 72) || number<std::uint32_t>(bytes, at) != 0x44534554) {
                        return invalid_content(failure, "NewWave dataset header is outside the bank");
                    }
                    const auto length = number<std::uint32_t>(bytes, at + 4);
                    const auto key = number<std::uint32_t>(bytes, at + 8);
                    const auto rows = number<std::uint32_t>(bytes, at + 56);
                    const auto fields = number<std::uint16_t>(bytes, at + 60);
                    const auto field_offset = number<std::uint16_t>(bytes, at + 64);
                    if (!contains(bytes, at, length) || field_offset + fields * 24ull > length ||
                        !datasets.emplace(key, Dataset{bytes.subspan(at + field_offset, fields * 24ull), rows})
                            .second) {
                        return invalid_content(failure, "NewWave dataset field descriptors are inconsistent");
                    }
                }
                return true;
            }

            bool field(std::string_view table,
                std::string_view name,
                std::uint32_t index,
                std::uint32_t &output,
                diagnostics::Failure &failure) const {
                const auto dataset = datasets.find(name_hash(table));
                if (dataset == datasets.end() || dataset->second.rows <= index) {
                    return invalid_content(failure, "NewWave has no requested bank row");
                }
                const auto fields = dataset->second.fields;
                for (std::size_t at = 0; at < fields.size(); at += 24) {
                    if (number<std::uint32_t>(fields, at) != name_hash(name)) {
                        continue;
                    }
                    const auto store = fields[at + 5];
                    const auto param = number<std::uint16_t>(fields, at + 6);
                    const auto base = number<std::uint64_t>(fields, at + 8);
                    const auto target = number<std::uint32_t>(fields, at + 16);
                    return value(store, param, base, target, index, output, failure);
                }
                return invalid_content(failure, std::format("NewWave dataset {} has no {} field", table, name));
            }

            std::uint64_t packed(std::size_t at, std::size_t width, bool reverse) const {
                std::uint64_t result = 0;
                for (std::size_t n = 0; n < width; ++n) {
                    result |= std::uint64_t{bytes[at + (reverse ? width - n - 1 : n)]} << (8 * n);
                }
                return result;
            }

            bool value(std::uint8_t store,
                std::uint16_t param,
                std::uint64_t base,
                std::uint32_t at,
                std::uint32_t index,
                std::uint32_t &output,
                diagnostics::Failure &failure) const {
                if (store == 0) {
                    output = static_cast<std::uint32_t>(base);
                    return true;
                }
                if (store == 1) {
                    const auto step = std::bit_cast<std::int16_t>(param);
                    output = static_cast<std::uint32_t>(base + std::int64_t{step} * index);
                    return true;
                }
                const auto width = param >> 8;
                const auto bits = param & 255;
                if ((width != 1 && width != 2 && width != 4 && width != 8) || (store == 2 && bits > 63) ||
                    (store == 3 && (bits > 32 || base > bytes.size()))) {
                    return invalid_content(failure, "NewWave packed column has an invalid width or bit count");
                }
                if (store == 2) {
                    const auto slot = at + std::uint64_t{index} * width;
                    if (!contains(bytes, slot, width)) {
                        return invalid_content(failure, "NewWave packed value exceeds the bank");
                    }
                    output = static_cast<std::uint32_t>(base + (packed(slot, width, swapped) << bits));
                    return true;
                }
                if (store == 3) {
                    const auto bit = std::uint64_t{index} * bits;
                    const auto directory = at + base * width;
                    const auto count = (bit % 8 + bits + 7) / 8;
                    if (!contains(bytes, at, base * width) || !contains(bytes, directory + bit / 8, count)) {
                        return invalid_content(failure, "NewWave dictionary column exceeds the bank");
                    }
                    const auto mask = (1ull << bits) - 1;
                    const auto key = (packed(directory + bit / 8, count, false) >> (bit % 8)) & mask;
                    if (key >= base) {
                        return invalid_content(failure, "NewWave dictionary index is outside its values");
                    }
                    output = static_cast<std::uint32_t>(packed(at + key * width, width, swapped));
                    return true;
                }
                return unavailable_content(failure, "NewWave column storage is unsupported");
            }
        };

        struct ChunkPosition {
            std::string chunk;
            std::uint32_t offset = 0, chunk_size = 0;
        };

        struct Segment {
            ChunkPosition samples;
            std::optional<ChunkPosition> seek;
        };

        /** @brief 借用实际库区间及原始语言编号；语言中立库没有编号。 */
        struct BankRange {
            View bytes;
            std::optional<std::uint32_t> locale;
        };

        /** @brief 按实际 wrapper 目录解析有序库区间，空封装返回空数组。 */
        bool bank_ranges(
            View source, std::string_view resmeta, std::vector<BankRange> &output, diagnostics::Failure &failure) {
            Bytes meta;
            if (!decode_resmeta(resmeta, meta, failure)) {
                return false;
            }
            if (meta.size() != 16 || std::uint64_t{little<std::uint32_t>(meta, 0)} + 32 != source.size()) {
                return invalid_content(failure, "NewWave wrapper length differs from ResMeta");
            }
            const auto bank_size = little<std::uint32_t>(meta, 8);
            const auto content = little<std::uint32_t>(meta, 4);
            const auto localized = little<std::uint32_t>(meta, 12);
            if ((bank_size && localized) || bank_size > content || content > source.size() - 32) {
                return invalid_content(failure, "NewWave bank does not fit its wrapper");
            }
            if (bank_size) {
                output = {{source.first(bank_size), std::nullopt}};
                return true;
            }
            if (!localized) {
                output.clear();
                return true;
            }
            const auto payload = source.first(content);
            if (!contains(payload, localized, 12)) {
                return invalid_content(failure, "NewWave localized bank directory exceeds the serialized wrapper");
            }
            const auto ids = std::uint64_t{localized} + little<std::uint32_t>(payload, localized);
            const auto sizes = std::uint64_t{localized} + little<std::uint32_t>(payload, localized + 4);
            const auto count = little<std::uint32_t>(payload, localized + 8);
            const auto directory_size = std::uint64_t{count} * 4;
            if (!count || ids < std::uint64_t{localized} + 12 || sizes < ids + directory_size ||
                !contains(payload, sizes, directory_size)) {
                return invalid_content(failure, "NewWave localized bank tables do not fit the wrapper");
            }
            std::vector<BankRange> result;
            result.reserve(count);
            std::size_t bank_offset = 0;
            const auto banks = payload.first(localized);
            for (std::size_t index = 0; index < count; ++index) {
                const auto locale = little<std::uint32_t>(payload, ids + index * 4);
                const auto size = little<std::uint32_t>(payload, sizes + index * 4);
                if (size < 40 || !contains(banks, bank_offset, size)) {
                    return invalid_content(failure, "NewWave localized bank does not fit its declared region");
                }
                result.push_back({banks.subspan(bank_offset, size), locale});
                bank_offset += size;
            }
            output = std::move(result);
            return true;
        }

        /** @brief 缺省预听使用封装的第一项，显式选择使用原始 locale 编号。 */
        bool select_bank(const Body &body,
            std::optional<std::uint32_t> requested_locale,
            BankRange &output,
            diagnostics::Failure &failure) {
            std::vector<BankRange> ranges;
            if (!bank_ranges(body.bytes, body.location.metadata, ranges, failure)) {
                return false;
            }
            if (ranges.empty()) {
                return unavailable_content(failure, "This NewWave resource has no authored bank");
            }
            if (!requested_locale) {
                output = ranges.front();
                return true;
            }
            BankRange selected;
            for (const auto &range : ranges) {
                if (range.locale != requested_locale) {
                    continue;
                }
                if (!selected.bytes.empty()) {
                    failure = {"ambiguous_audio_locale", "NewWave declares multiple banks for the requested locale"};
                    return false;
                }
                selected = range;
            }
            if (selected.bytes.empty()) {
                failure = {"audio_locale_unavailable",
                    ranges.front().locale ? "NewWave does not declare the requested locale"
                                          : "This NewWave resource has a language-neutral bank"};
                return false;
            }
            output = selected;
            return true;
        }

        /** @brief 解开分段字段的原生位置标签，读出实际 Chunk 键、声明范围和相对偏移。 */
        bool chunk_position(const Bank &bank,
            std::uint32_t tagged,
            std::uint32_t memory,
            std::uint32_t stream,
            ChunkPosition &output,
            diagnostics::Failure &failure) {
            const auto chunk = tagged & 2 ? stream : memory;
            if (!(tagged & 1) || !(chunk & 1)) {
                return unavailable_content(failure, "NewWave segment has no authored Chunk position");
            }
            std::uint32_t reference, chunk_size;
            if (!bank.field("Chunks", "ChunkId", chunk >> 1, reference, failure) ||
                !bank.field("Chunks", "ChunkSize", chunk >> 1, chunk_size, failure)) {
                return false;
            }
            const auto at = std::uint64_t{bank.data} + reference - 1;
            const auto offset = tagged & ~3u;
            if (!reference || !contains(bank.bytes, at, 16) || offset >= chunk_size) {
                return invalid_content(failure, "NewWave segment Chunk reference exceeds its declared range");
            }
            output = {hex_bytes(bank.bytes.subspan(at, 16)), offset, chunk_size};
            return true;
        }

        bool bank_segments(
            const Bank &bank, std::uint32_t variation, std::vector<Segment> &output, diagnostics::Failure &failure) {
            const auto variations = bank.datasets.find(name_hash("Variations"));
            if (variations == bank.datasets.end() || variation >= variations->second.rows) {
                failure = {
                    "audio_variation_unavailable", "NewWave does not declare the requested variation in this bank"};
                return false;
            }
            std::uint32_t first, count, memory, stream;
            if (!bank.field("Variations", "FirstSegmentIndex", variation, first, failure) ||
                !bank.field("Variations", "SegmentCount", variation, count, failure) ||
                !bank.field("Variations", "MemoryChunkIndex", variation, memory, failure) ||
                !bank.field("Variations", "StreamChunkIndex", variation, stream, failure)) {
                return false;
            }
            const auto segments = bank.datasets.find(name_hash("Segments"));
            if (!count || segments == bank.datasets.end() || first > segments->second.rows ||
                count > segments->second.rows - first) {
                return invalid_content(failure, "NewWave variation has no bounded sample segment range");
            }
            for (std::uint32_t n = 0; n < count; ++n) {
                Segment segment;
                std::uint32_t samples, seek;
                if (!bank.field("Segments", "SamplesOffset", first + n, samples, failure) ||
                    !bank.field("Segments", "SeekTableOffset", first + n, seek, failure) ||
                    !chunk_position(bank, samples, memory, stream, segment.samples, failure)) {
                    return false;
                }
                if ((seek & 1) && !chunk_position(bank, seek, memory, stream, segment.seek.emplace(), failure)) {
                    return false;
                }
                output.push_back(std::move(segment));
            }
            return true;
        }

        /** @brief 核验实际 seek 表的四列及状态区，每行与原始媒体块边界对应。 */
        class SeekTable {
        public:
            bool open(View source, View format, diagnostics::Failure &failure) {
                if (!contains(source, 0, 20) || source[0] != 1 || source[1] >> 4 != 1) {
                    return unavailable_content(failure, "NewWave seek table format is unsupported");
                }
                const auto data = big<std::uint32_t>(source, 4);
                const auto states = big<std::uint32_t>(source, 8);
                const auto end = states ? states : source.size();
                if (data < 20 || data >= end || end > source.size() ||
                    !std::ranges::equal(source.subspan(12, 8), format)) {
                    return invalid_content(
                        failure, "NewWave seek table extents or audio format differ from their source");
                }
                values = source.subspan(data, end - data);
                if (states) {
                    state_bytes = source.size() - states;
                }
                return true;
            }

            bool row(std::size_t bytes, std::uint32_t frames, diagnostics::Failure &failure) {
                if (values.empty()) {
                    return true;
                }
                std::array<std::int32_t, 4> entries;
                for (std::size_t index = 0; index < columns.size(); ++index) {
                    if (!next(columns[index], entries[index], failure)) {
                        return false;
                    }
                }
                if (entries[0] < 0 || static_cast<std::uint32_t>(entries[0]) != bytes || entries[2] < 0 ||
                    static_cast<std::uint32_t>(entries[2]) != frames || entries[1] < 0 ||
                    static_cast<std::uint32_t>(entries[1]) > state_bytes) {
                    return invalid_content(failure, "NewWave seek row differs from its authored block or state range");
                }
                state_bytes -= static_cast<std::uint32_t>(entries[1]);
                return true;
            }

        private:
            struct Column {
                std::uint32_t value = 0, remaining = 0;
                bool repeat = false;
            };

            bool integer(std::int32_t &output, diagnostics::Failure &failure) {
                if (offset >= values.size()) {
                    return invalid_content(failure, "NewWave compact seek integer exceeds its source");
                }
                const auto first = values[offset];
                const std::size_t width = first < 0xc0 ? 1 : first < 0xf0 ? 2 : first < 0xfc ? 3 : first < 0xff ? 4 : 5;
                if (!contains(values, offset, width)) {
                    return invalid_content(failure, "NewWave compact seek integer is truncated");
                }
                if (width == 5) {
                    output = std::bit_cast<std::int32_t>(big<std::uint32_t>(values, offset + 1));
                    offset += width;
                    return true;
                }
                std::uint32_t bits = 0;
                for (std::size_t byte = 0; byte < width; ++byte) {
                    bits = (bits << 8) | values[offset + byte];
                }
                offset += width;
                const auto magnitude = width == 1 ? bits >> 1
                    : width == 2                  ? ((bits >> 1) & 0xffff9fffu) + 0x60u
                    : width == 3                  ? ((bits & 0xfffffu) >> 1) + 0x1860u
                                                  : ((bits & 0x3ffffffu) >> 1) + 0x61860u;
                output = std::bit_cast<std::int32_t>(bits & 1 ? ~magnitude : magnitude);
                return true;
            }

            bool next(Column &column, std::int32_t &output, diagnostics::Failure &failure) {
                bool begin = column.remaining == 0;
                if (begin) {
                    std::int32_t run;
                    if (!integer(run, failure)) {
                        return false;
                    }
                    column.repeat = run >= 0;
                    const auto length = column.repeat ? std::int64_t{run} + 1 : 1 - std::int64_t{run};
                    if (length > INT32_MAX) {
                        return invalid_content(failure, "NewWave seek column has an invalid run length");
                    }
                    column.remaining = static_cast<std::uint32_t>(length);
                }
                if (begin || !column.repeat) {
                    std::int32_t delta;
                    if (!integer(delta, failure)) {
                        return false;
                    }
                    column.value += static_cast<std::uint32_t>(delta);
                }
                --column.remaining;
                output = std::bit_cast<std::int32_t>(column.value);
                return true;
            }

            View values;
            std::array<Column, 4> columns;
            std::size_t offset = 0, state_bytes = 0;
        };

        std::int16_t pcm(float value) {
            return static_cast<std::int16_t>(std::lround((std::clamp)(value * 32768.0f, -32768.0f, 32767.0f)));
        }

        /** @brief XAS0 以四条独立预测轨道展开单声道 76 B 包，按逻辑帧截去尾部。 */
        bool xas(View packet, std::array<std::int16_t, 128> &frames, diagnostics::Failure &failure) {
            constexpr float coeff[4][2]{{0, 0}, {0.9375f, 0}, {1.796875f, -0.8125f}, {1.53125f, -0.859375f}};
            const auto seed = [](View bytes, std::size_t at) {
                return static_cast<float>(std::bit_cast<std::int16_t>(
                           static_cast<std::uint16_t>((bytes[at] & 0xf0) | (bytes[at + 1] << 8)))) /
                    32768.0f;
            };
            for (std::size_t lane = 0; lane < 4; ++lane) {
                const auto start = lane * 4;
                const auto predictor = packet[start] & 15;
                const auto shift = packet[start + 2] & 15;
                if (predictor > 3 || shift > 12) {
                    return invalid_content(failure, "XAS packet prediction or scale is out of range");
                }
                auto previous2 = seed(packet, start);
                auto previous = seed(packet, start + 2);
                const auto base = lane * 32;
                frames[base] = pcm(previous2);
                frames[base + 1] = pcm(previous);
                for (std::size_t n = 0; n < 15; ++n) {
                    const auto pair = packet[16 + n * 4 + lane];
                    const int hi = pair >> 4;
                    const int lo = pair & 15;
                    const auto scale = std::ldexp(1.0f, -3 - shift);
                    const float x = (hi > 7 ? hi - 16 : hi) * scale + coeff[predictor][0] * previous +
                        coeff[predictor][1] * previous2;
                    const float y =
                        (lo > 7 ? lo - 16 : lo) * scale + coeff[predictor][1] * previous + coeff[predictor][0] * x;
                    frames[base + 2 + n * 2] = pcm(x);
                    frames[base + 3 + n * 2] = pcm(y);
                    previous2 = x;
                    previous = y;
                }
            }
            return true;
        }

        bool decode_segment(View source,
            View seek,
            asset::AudioDecoded &result,
            std::size_t &length,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (source.size() < 12 || source[0] != 0x48 || source[4] >> 4 != 1) {
                return unavailable_content(failure, "NewWave has no supported EA audio stream header");
            }
            const auto codec = source[4] & 15;
            const std::uint32_t channels = (source[5] >> 2) + 1;
            const auto rate = std::uint32_t{source[5] & 3u} << 16 | big<std::uint16_t>(source, 6);
            const auto samples = big<std::uint32_t>(source, 8) & 0x1fffffffu;
            if (codec != 2 && codec != 4 && codec != 6) {
                return unavailable_content(failure, std::format("NewWave codec {} has no PCM preview decoder", codec));
            }
            if (channels > 8) {
                return unavailable_content(failure, "NewWave channel count is unsupported by the playback contract");
            }
            const auto at = big<std::uint32_t>(source, 0) & 0xffffff;
            if (!rate || !samples || at < 12 || at > source.size() ||
                (result.audio.channels && (result.audio.channels != channels || result.audio.sample_rate != rate))) {
                return invalid_content(failure, "NewWave stream header differs from its authored segment format");
            }
            if (std::uint64_t{samples} * channels + result.audio.samples.size() > (128ull << 20)) {
                failure = {"resource_limit", "NewWave decoded PCM exceeds the preview memory budget"};
                return false;
            }
            result.audio.sample_rate = rate;
            result.audio.channels = channels;
            SeekTable table;
            if (!seek.empty() && (!table.open(seek, source.subspan(4, 8), failure) || !table.row(at, 0, failure))) {
                return false;
            }
            std::optional<Layer3Read> layer3;
            if (codec == 6) {
                const auto base = result.audio.samples.size();
                result.audio.samples.resize(base + std::size_t{samples} * channels);
                layer3.emplace(channels, rate, std::span(result.audio.samples).subspan(base));
            }
            std::size_t cursor = at;
            std::uint32_t decoded = 0;
            while (contains(source, cursor, 4)) {
                const auto size = big<std::uint32_t>(source, cursor) & 0xffffff;
                if (!contains(source, cursor, size) || size < 4) {
                    break;
                }
                if (source[cursor] == 0x45 && size >= 4 && size <= 7 && decoded == samples) {
                    if (layer3 && !layer3->finish(result.packet_count, failure)) {
                        return false;
                    }
                    length = cursor + size;
                    result.decoded_samples += decoded;
                    return true;
                }
                if (source[cursor] != 0x44 || size < 8) {
                    break;
                }
                const auto frames = big<std::uint32_t>(source, cursor + 4);
                const auto groups = (std::uint64_t{frames} + 127) / 128;
                const auto chunk = source.subspan(cursor + 8, size - 8);
                if (!frames || frames > samples - decoded ||
                    (codec == 2 && chunk.size() != std::uint64_t{frames} * channels * 2) ||
                    (codec == 4 && chunk.size() != groups * channels * 76)) {
                    break;
                }
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (!table.row(size, frames, failure)) {
                    return false;
                }
                if (codec == 2) {
                    for (std::size_t n = 0; n < chunk.size(); n += 2) {
                        result.audio.samples.push_back(std::bit_cast<std::int16_t>(big<std::uint16_t>(chunk, n)));
                    }
                    ++result.packet_count;
                } else if (codec == 4) {
                    std::array<std::array<std::int16_t, 128>, 8> packets;
                    for (std::size_t group = 0; group < groups; ++group) {
                        for (std::size_t channel = 0; channel < channels; ++channel) {
                            if (!xas(chunk.subspan((group * channels + channel) * 76, 76), packets[channel], failure)) {
                                return false;
                            }
                        }
                        const auto valid = (std::min)(std::size_t{128}, frames - group * 128);
                        for (std::size_t frame = 0; frame < valid; ++frame) {
                            for (std::size_t channel = 0; channel < channels; ++channel) {
                                result.audio.samples.push_back(packets[channel][frame]);
                            }
                        }
                    }
                    result.packet_count += static_cast<std::uint32_t>(groups);
                } else if (!layer3->block(chunk, frames, failure, stop)) {
                    return false;
                }
                decoded += frames;
                cursor += size;
            }
            return invalid_content(failure, "NewWave sample blocks do not close at the declared frame count");
        }
    }

    bool newwave_banks(View source, std::string_view resmeta, asset::DataValue &output, diagnostics::Failure &failure) {
        std::vector<BankRange> ranges;
        if (!bank_ranges(source, resmeta, ranges, failure)) {
            return false;
        }
        asset::DataValue::Array values;
        values.reserve(ranges.size());
        for (const auto &range : ranges) {
            Bank bank;
            if (!bank.parse(range.bytes, failure)) {
                return false;
            }
            if (range.locale && bank.bytes.size() != range.bytes.size()) {
                return invalid_content(failure, "NewWave localized bank length differs from its wrapper table");
            }
            asset::DataValue::Array datasets;
            for (const auto &[key, dataset] : bank.datasets) {
                asset::DataValue value;
                value.value = asset::DataValue::Object{{"key", {std::format("0x{:08x}", key)}},
                    {"rows", {std::uint64_t{dataset.rows}}},
                    {"fields", {std::uint64_t{dataset.fields.size() / 24}}}};
                datasets.push_back(std::move(value));
            }
            asset::DataValue locale, tables, value;
            if (range.locale) {
                locale.value = std::uint64_t{*range.locale};
            }
            tables.value = std::move(datasets);
            value.value = asset::DataValue::Object{{"locale", std::move(locale)},
                {"offset", {static_cast<std::uint64_t>(bank.bytes.data() - source.data())}},
                {"bytes", {std::uint64_t{bank.bytes.size()}}},
                {"datasets", std::move(tables)}};
            values.push_back(std::move(value));
        }
        output.value = std::move(values);
        return true;
    }

    bool read_audio(ContentRead &read,
        const asset::AssetRef &ref,
        const asset::AudioReadOptions &options,
        asset::SourceAudio &output,
        diagnostics::Failure &failure) {
        Body body;
        BankRange selection;
        Bank bank;
        std::vector<Segment> segments;
        if (!read.root(ref, body, failure) || !select_bank(body, options.locale, selection, failure) ||
            !bank.parse(selection.bytes, failure)) {
            return false;
        }
        if (selection.locale && bank.bytes.size() != selection.bytes.size()) {
            return invalid_content(failure, "NewWave localized bank length differs from its wrapper table");
        }
        if (!bank_segments(bank, options.variation, segments, failure)) {
            return false;
        }
        asset::AudioDecoded decoded;
        decoded.logical_key = ref.native_key.value_or(ref.asset_id);
        decoded.stream_source = selection.locale
            ? std::format("frostbite-newwave/locale/{}/variation/{}", *selection.locale, options.variation)
            : std::format("frostbite-newwave/variation/{}", options.variation);
        crypto::Sha256 digest;
        if (!crypto::Sha256::open(digest, failure)) {
            return false;
        }
        std::string current_key;
        Body chunk;
        for (const auto &segment : segments) {
            const auto &samples = segment.samples;
            if (samples.chunk != current_key) {
                if (!read.body(body.ref, chunk_type, samples.chunk, chunk, failure, samples.chunk_size)) {
                    return false;
                }
                current_key = samples.chunk;
            }
            if (samples.chunk_size != chunk.bytes.size()) {
                return invalid_content(failure, "NewWave sample segments disagree about their shared Chunk extent");
            }
            const auto data = View(chunk.bytes).subspan(samples.offset);
            Body seek_chunk;
            View seek;
            if (segment.seek) {
                const auto &position = *segment.seek;
                const Body *location = &chunk;
                if (position.chunk != samples.chunk) {
                    if (!read.body(body.ref, chunk_type, position.chunk, seek_chunk, failure, position.chunk_size)) {
                        return false;
                    }
                    location = &seek_chunk;
                }
                if (position.chunk_size != location->bytes.size()) {
                    return invalid_content(failure, "NewWave seek table disagrees with its shared Chunk extent");
                }
                seek = View(location->bytes).subspan(position.offset);
            }
            std::size_t extent;
            if (!decode_segment(data, seek, decoded, extent, failure, read.stop()) ||
                !digest.append(std::as_bytes(data.first(extent)), failure, read.stop())) {
                return false;
            }
        }
        asset::SourceAudio result;
        result.asset = ref;
        decoded.end_trim_samples = decoded.decoded_samples;
        decoded.duration_secs = double(decoded.decoded_samples) / decoded.audio.sample_rate;
        if (!digest.finish(decoded.stream_sha256, failure, read.stop()) || !read.seal(ref, result, failure)) {
            return false;
        }
        result.data = std::move(decoded);
        output = std::move(result);
        return true;
    }
}
