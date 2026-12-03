#include "animations.hpp"
#include "content_lease.hpp"
#include "dependencies.hpp"
#include "../native/xanim.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <format>
namespace qcodex::asset_readers::ff24::catalog_detail {
    bool animation_available(const asset::AssetRef &ref) {
        Occurrence selected;
        diagnostics::Failure failure;
        return occurrence(ref, selected, failure) && selected.kind == 7;
    }

    bool animation(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &installation,
        const asset::AssetRef &ref,
        const asset::AnimationReadOptions &options,
        const native::CdnStore &cdn,
        asset::SourceAnimation &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const catalog::IReferences *references) {
        Occurrence selected;
        if (!occurrence(ref, selected, failure)) {
            return false;
        }
        if (selected.kind != 7) {
            failure = {"unsupported_asset", "FF24 animation content requires an XAnim occurrence"};
            return false;
        }
        compression::Oodle decoder;
        if (!compression::Oodle::open(decoder, failure, stop)) {
            return false;
        }
        std::shared_ptr<const LoadedSource> source;
        if (!load_records(cpu_cache, installation, ref, decoder, source, failure, stop, selected.ordinal)) {
            return false;
        }
        std::size_t header;
        if (!source->header(ref, header, failure)) {
            return false;
        }
        Dependencies dependencies(cpu_cache, installation, references, decoder, stop);
        ResolvedRecord definition{source, header};
        if ((selected.key >> 63) && !dependencies.resolve(7, selected.key, definition, failure)) {
            return false;
        }
        asset::SourceAnimation result;
        static_cast<asset::SourceReceipt &>(result) = source->receipt;
        result.asset = ref;
        auto lease = std::make_shared<ContentLease>();
        lease->sources.push_back(source->receipt.lease);
        std::shared_ptr<native::Streams> streams;
        const auto read_stream =
            [&](std::uint64_t key, std::size_t, native::StreamData &stream, diagnostics::Failure &stream_failure) {
            if (!streams) {
                native::Streams opened;
                if (!native::Streams::open(installation.dependency_root, opened, stream_failure, stop)) {
                    return false;
                }
                streams = std::make_shared<native::Streams>(std::move(opened));
            }
            std::size_t size;
            if (!streams->resource_size(key, size, stream_failure, stop)) {
                return false;
            }
            if (streams->read(key, size, decoder, stream, stream_failure, stop)) {
                return true;
            }
            if (stream_failure.code != "missing_stream" && stream_failure.code != "missing_cdn") {
                return false;
            }
            native::CdnData downloaded;
            if (!cdn.read(*streams,
                    installation.dependency_root,
                    key,
                    size,
                    decoder,
                    downloaded,
                    stream_failure,
                    stop,
                    options.stream_progress)) {
                return false;
            }
            if (downloaded.lease) {
                lease->caches.push_back(std::move(downloaded.lease));
            }
            stream = std::move(downloaded.data);
            return true;
        };
        if (!native::animation(
                definition.source->records, definition.header, read_stream, result.data, failure, stop)) {
            return false;
        }
        for (const auto &[id, observed] : dependencies.observations()) {
            result.dependencies.push_back(observed.ref);
            if (!source_components(result, observed.receipt, failure)) {
                return false;
            }
            lease->sources.push_back(observed.receipt.lease);
        }
        if (options.discover_references) {
            asset::ReferenceDiscovery graph;
            graph.reader = "ff24.xanim-1";
            graph.part = "root";
            graph.coverage =
                "Declared XAnim component resources use the original 64-bit resource namespace; these are not asset keys";
            graph.nodes.push_back(
                {ref.asset_id, ref.native_key.value_or(""), "animation", ref.type_id, {}, {ref.ordinal}, ref});
            std::string owner = ref.asset_id;
            for (const auto &dependency : result.dependencies) {
                const auto id = "definition:" + dependency.asset_id;
                graph.nodes.push_back({id,
                    dependency.native_key.value_or(""),
                    "animation",
                    dependency.type_id,
                    {},
                    {dependency.ordinal},
                    dependency});
                graph.edges.push_back({ref.asset_id, id, "native-key.bit63-placeholder", "real-definition"});
                owner = id;
            }
            for (std::size_t index = 0; index < result.data.animation.streams.size(); ++index) {
                const auto &stream = result.data.animation.streams[index];
                const auto id = std::format("resource:{}:{}", index, stream.identifier);
                graph.nodes.push_back({id,
                    stream.identifier,
                    stream.required ? "stream-resource" : "unconsumed-stream-slot",
                    {},
                    stream.diagnostic ? std::optional(stream.diagnostic->message) : std::nullopt,
                    {},
                    {}});
                graph.edges.push_back({owner,
                    id,
                    std::format("header+0xc8[{}]", index),
                    stream.required ? "component-resource" : "unconsumed-native-slot"});
            }
            result.reference_discovery = std::move(graph);
        }
        lease->streams = std::move(streams);
        if (!stream_components(result, *lease, failure) || !lease->verify(failure)) {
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
