#include "sound.hpp"
#include "content_lease.hpp"
#include "../native/cdn.hpp"
#include "../native/sndasset.hpp"
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <format>

namespace qcodex::asset_readers::ff24::catalog_detail {
    bool sound_preload(const native::serialization::Memory &memory,
        std::size_t header,
        native::ByteSpan root,
        native::ByteSpan &output,
        diagnostics::Failure &failure) {
        const auto &layout = memory.sound_layout().root;
        const auto slot = layout.at("inline_preload");
        const auto count = iw_fastfile::data_word(root.subspan(layout.count_at("inline_preload"), 4));
        if (!iw_fastfile::data_word(root.subspan(slot, 8)) || !count) {
            output = {};
            return true;
        }
        std::optional<std::size_t> target;
        if (!memory.resolve(header + slot, count, target, failure)) {
            return false;
        }
        if (!target) {
            failure = {"invalid_audio_preload", "FF24 sound preload has no bound source bytes"};
            return false;
        }
        return memory.bytes(*target, count, output, failure);
    }

    bool read_sound(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &installation,
        const asset::AssetRef &ref,
        const native::CdnStore &cdn,
        asset::SourceAudio &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace sound = native::sndasset;
        Occurrence selected;
        if (!occurrence(ref, selected, failure)) {
            return false;
        }
        if (selected.kind != 193) {
            failure = {"unsupported_asset", "FF24 sound playback requires an sndasset occurrence"};
            return false;
        }
        compression::Oodle decoder;
        std::shared_ptr<const LoadedSource> source;
        if (!compression::Oodle::open(decoder, failure, stop) ||
            !load_records(cpu_cache, installation, ref, decoder, source, failure, stop, selected.ordinal)) {
            return false;
        }
        const auto &layout = source->records.sound_layout();
        std::size_t header;
        native::Bytes raw(layout.root.size);
        if (!source->header(ref, header, failure) || !source->records.original_header(header, raw, failure)) {
            return false;
        }
        asset::SourceAudio result;
        static_cast<asset::SourceReceipt &>(result) = source->receipt;
        result.asset = ref;
        auto lease = std::make_shared<ContentLease>();
        lease->sources.push_back(source->receipt.lease);

        sound::RawOpus format;
        diagnostics::Failure unavailable;
        if (sound::raw_opus(raw, layout, format, unavailable)) {
            auto streams = std::make_shared<native::Streams>();
            if (!native::Streams::open(installation.dependency_root, *streams, failure, stop)) {
                return false;
            }
            lease->streams = streams;
            std::size_t extent;
            native::StreamData stream;
            const auto missing_stream = [&] {
                return unavailable.code == "missing_stream" || unavailable.code == "missing_cdn";
            };
            bool loaded = streams->resource_size(format.key, extent, unavailable, stop) &&
                streams->read(format.key, extent, decoder, stream, unavailable, stop);
            if (!loaded && !format.resident && missing_stream()) {
                const auto minimum = std::size_t(format.seek_bytes) + format.encoded_bytes;
                native::CdnData downloaded;
                unavailable = {};
                loaded = cdn.read_sound(*streams,
                    installation.dependency_root,
                    format.key,
                    {minimum, minimum + layout.max_stream_padding},
                    decoder,
                    downloaded,
                    unavailable,
                    stop);
                if (loaded) {
                    stream = std::move(downloaded.data);
                    lease->caches.push_back(std::move(downloaded.lease));
                }
            }
            if (loaded) {
                native::ByteSpan preload;
                if (!sound_preload(source->records, header, raw, preload, failure)) {
                    return false;
                }
                asset::AudioDecoded decoded;
                if (!sound::decode(format, layout, stream.bytes, preload, decoded, failure, stop) ||
                    !crypto::sha256(std::as_bytes(std::span(stream.bytes)), decoded.stream_sha256, failure, stop)) {
                    return false;
                }
                decoded.logical_key = std::format("{:016x}", format.key);
                decoded.stream_source = std::move(stream.source);
                result.data = std::move(decoded);
            } else if (!missing_stream()) {
                failure = std::move(unavailable);
                return false;
            }
        }
        if (!unavailable.code.empty()) {
            std::string hex;
            hex.reserve(raw.size() * 2);
            for (const auto byte : raw) {
                hex += std::format("{:02x}", byte);
            }
            result.data =
                asset::AudioUnavailable{std::move(unavailable.code), std::move(unavailable.message), std::move(hex)};
        }
        if (!asset::validate_audio(result.data, failure) || !stream_components(result, *lease, failure) ||
            !lease->verify(failure)) {
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        result.lease = std::move(lease);
        output = std::move(result);
        return true;
    }
}
