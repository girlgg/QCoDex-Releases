#include "source_input.hpp"
#include "types.hpp"
#include "../name_rules.hpp"
#include <qcodex/asset_readers/iw_fastfile/read_builds.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/measurement/scope.hpp>
#include <chrono>
#include <algorithm>
#include <format>
#include <map>
#include <set>

namespace qcodex::asset_readers::ff24::catalog_detail {
    namespace {
        /** @brief 仅匹配遍历已经取得的文本，不读取正文或改变资产原始键。 */
        class Names final {
        public:
            explicit Names(const PreparedIndex &prepared) : prepared(prepared) {
                if (!prepared.records.names_complete) {
                    return;
                }
                for (const auto &text : prepared.records.strings) {
                    candidates[name_rules::hash(text)].insert(text);
                }
                std::string stem;
                diagnostics::Failure failure;
                if (io::encode_path(prepared.facts.path.stem(), stem, failure)) {
                    candidates[name_rules::hash(stem)].insert(std::move(stem));
                }
            }
            std::optional<asset::NameEvidence> at(std::size_t ordinal) const {
                const auto &record = prepared.records.assets[ordinal];
                const auto kind = prepared.source->input->directory->entries[ordinal].kind;
                if (!prepared.records.names_complete || !record.walked || !record.key || kind >= types.size()) {
                    return {};
                }
                const auto key = *record.key & 0x7fffffffffffffff;
                auto name = record.direct_name;
                if (!name) {
                    const auto found = candidates.find(key);
                    if (found != candidates.end() && found->second.size() == 1) {
                        name = *found->second.begin();
                    }
                }
                if (!name) {
                    return {};
                }
                return asset::NameEvidence{std::move(*name),
                    record.direct_name ? asset::NameKind::direct : asset::NameKind::verified_hash_match,
                    "native:24:asset",
                    std::format("{:016x}", key),
                    record.direct_name ? std::format("iwffa100-v24:{}.name+{}:utf8:v1",
                                             types[kind].name,
                                             *prepared.source->input->layouts->roots[kind].name_offset)
                                       : std::string(name_rules::rule),
                    prepared.facts.input_sha256};
            }

        private:
            const PreparedIndex &prepared;
            std::map<std::uint64_t, std::set<std::string>> candidates;
        };
        /** @brief ordinal、类型与注册后真实来源位置组成 locator；目录槽地址不作资产地址。 */
        asset::SourceIdentityEntry identity(const PreparedIndex &prepared, std::size_t ordinal) {
            const auto &record = prepared.records.assets[ordinal];
            const auto kind = prepared.source->input->directory->entries[ordinal].kind;
            asset::SourceIdentityEntry item;
            item.ordinal = ordinal;
            item.type_id = std::format("native:24:{:08x}", kind);
            item.identity_verified = record.walked;
            if (record.walked && record.key) {
                item.native_key = std::format("0x{:016x}", *record.key);
                const auto key = *record.key & 0x7fffffffffffffff;
                item.normalized_name_key =
                    asset::NormalizedNameKey{"native:24:asset", std::format("{:016x}", key), 63, true, key};
            }
            if (record.walked) {
                item.payload = {"native", "ff24.zone-occurrence", 2, native::Bytes(9, 0)};
                item.payload.bytes[0] = record.origin.has_value();
                if (record.origin) {
                    for (std::size_t byte = 0; byte < 8; ++byte) {
                        item.payload.bytes[byte + 1] = static_cast<std::uint8_t>(*record.origin >> (8 * byte));
                    }
                }
            } else {
                item.payload = {"native", "ff24.pending-slot", 1, {}};
            }
            return item;
        }
        std::uint64_t index_cost(const PreparedIndex &prepared) {
            auto bytes = sizeof(PreparedIndex) +
                prepared.records.assets.capacity() * sizeof(native::serialization::Asset) +
                prepared.records.strings.capacity() * sizeof(std::string);
            for (const auto &record : prepared.records.assets) {
                if (record.direct_name) {
                    bytes += record.direct_name->capacity();
                }
            }
            for (const auto &text : prepared.records.strings) {
                bytes += text.capacity();
            }
            for (const auto &type : prepared.facts.types) {
                bytes += sizeof(asset::SourceTypeCount) + type.type_id.capacity() + type.native_id.capacity() +
                    type.display_name.capacity() + (type.native_name ? type.native_name->capacity() : 0);
            }
            return bytes;
        }
    }
    bool prepare_index(const std::shared_ptr<cache::ICache> &cache,
        const source::SourceContext &installation,
        const std::filesystem::path &path,
        std::shared_ptr<const PreparedIndex> &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const asset::SourceProgressSink &progress,
        bool *reused) {
        if (reused) {
            *reused = false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (progress) {
            progress({asset::SourcePhase::transport, 0, 0});
        }
        compression::Oodle decoder;
        if (!compression::Oodle::open(decoder, failure, stop)) {
            return false;
        }
        std::shared_ptr<const PreparedSource> source;
        bool physical_reused = false;
        if (!prepare_source(cache, installation, path, decoder, source, failure, stop, true, &physical_reused)) {
            return false;
        }
        std::string observation;
        if (!source->lease->verified_observation_key(observation, failure, stop)) {
            return false;
        }
        const auto descriptor = description();
        const auto key = "ff24.compact-index/1:" + descriptor.reader_revision + ":" + source->input->layouts->revision +
            ":" + observation;
        const auto scope = iw_fastfile::input_scope(installation.dependency_root);
        const auto epoch = cache->generation(scope);
        // 仅合并活动构建；结果由注入的运行时缓存拥有，不跨请求共享解析游标。
        static iw_fastfile::ReadBuilds builds;
        iw_fastfile::ReadBuilds::Read<PreparedIndex> build(
            builds, std::format("{}:{}", static_cast<const void *>(cache.get()), key), epoch, stop);
        if (!build.can_read(failure)) {
            return false;
        }
        if (auto cached = build.value ? build.value : cache->get<PreparedIndex>(key, scope)) {
            if (!cached->source->lease->verify(failure)) {
                return false;
            }
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            QCODEX_MEASURE_COUNT(Ff24::CompactIndexesReused, 1);
            if (reused) {
                *reused = true;
            }
            output = std::move(cached);
            build.publish(output);
            return true;
        }
        auto prepared = std::make_shared<PreparedIndex>();
        prepared->source = std::move(source);
        const auto &lease = prepared->source->lease;
        const auto &directory = *prepared->source->input->directory;
        native::Reader reader(lease->file, lease->patch, decoder, cache->budget(), stop, true, prepared->source->input);
        if (!reader.initialize(failure)) {
            return false;
        }
        auto &facts = prepared->facts;
        facts.identity = descriptor.identity;
        facts.adapter_revision = descriptor.adapter_revision;
        facts.reader_revision = descriptor.reader_revision;
        facts.path = lease->file->path();
        facts.format = "ff24-fastfile-iwffa100-v24";
        facts.input_sha256 = observation;
        facts.observation_key = std::move(observation);
        facts.components = lease->components();
        facts.patched = reader.patched();
        facts.lease = lease;
        facts.effective_body_bytes = reader.zone_size();
        facts.scriptstring_slots = directory.scriptstrings.size();
        facts.declared_asset_slots = directory.entries.size();
        const auto started = std::chrono::steady_clock::now();
        if (!native::serialization::index(
                reader, directory, prepared->records, failure, stop, [&](std::size_t done, std::size_t total) {
            if (progress) {
                progress({asset::SourcePhase::content, done, total});
            }
        })) {
            return false;
        }
        facts.timings.directory_ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        const auto statistics = reader.statistics();
        facts.timings.transport_ms = statistics.read_ns / 1e6;
        if (!physical_reused) {
            facts.timings.transport_ms += prepared->source->statistics.read_ns / 1e6;
            facts.timings.patch_ms = prepared->source->statistics.patch_ns / 1e6;
        }
        std::map<std::uint32_t, std::uint64_t> counts;
        for (const auto &entry : directory.entries) {
            ++counts[entry.kind];
        }
        for (const auto &[kind, count] : counts) {
            const auto known = kind < types.size();
            const auto name = known ? std::string(types[kind].name) : "Unknown native type " + std::to_string(kind);
            facts.types.push_back({std::format("native:24:{:08x}", kind),
                std::format("0x{:08x}", kind),
                known ? std::optional{std::string(types[kind].name)} : std::nullopt,
                name,
                count});
        }
        facts.indexed_body_bytes = prepared->records.consumed;
        if (prepared->records.diagnostic) {
            const auto &error = *prepared->records.diagnostic;
            facts.identity_diagnostic =
                asset::SourceWalkDiagnostic{error.code, error.message, error.ordinal, error.consumed};
        }
        facts.index_complete = !facts.identity_diagnostic && facts.indexed_body_bytes == reader.zone_size() &&
            std::ranges::all_of(prepared->records.assets, [](const auto &entry) {
            return entry.walked;
        });
        if (prepared->records.names_complete) {
            facts.file_name_reader_revision = descriptor.name_reader_revision;
        }
        facts.retained_memory_bytes = sizeof(SourceLease) + 8192;
        if (!lease->verify(failure)) {
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        const auto cost = index_cost(*prepared);
        if (!cache->manage(prepared, cost, failure)) {
            return false;
        }
        if (facts.index_complete) {
            cache->retain(key, prepared, cost + prepared->source->retained_memory_bytes, epoch, scope);
        }
        output = std::move(prepared);
        build.publish(output);
        return true;
    }
    bool index(const std::shared_ptr<cache::ICache> &cache,
        const source::SourceContext &installation,
        const std::filesystem::path &path,
        asset::ISourceIndexSink &sink,
        asset::SourceIndex &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const asset::SourceProgressSink &progress) {
        std::shared_ptr<const PreparedIndex> prepared;
        bool reused = false;
        if (!prepare_index(cache, installation, path, prepared, failure, stop, progress, &reused)) {
            return false;
        }
        auto result = prepared->facts;
        if (reused) {
            result.timings = {};
        }
        if (!sink.begin(result, failure)) {
            return false;
        }
        const Names names(*prepared);
        for (std::size_t ordinal = 0; ordinal < prepared->records.assets.size(); ++ordinal) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            auto item = identity(*prepared, ordinal);
            if (auto name = names.at(ordinal)) {
                item.file_names.push_back(std::move(*name));
            }
            if (!sink.entry(std::move(item), failure)) {
                return false;
            }
        }
        if (!prepared->source->lease->verify(failure)) {
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        output = std::move(result);
        if (progress) {
            progress({asset::SourcePhase::directory, output.declared_asset_slots, output.declared_asset_slots});
        }
        return true;
    }
    bool index_names(const PreparedIndex &prepared,
        asset::SourceNames &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (!prepared.records.names_complete) {
            if (prepared.records.name_diagnostic) {
                failure = *prepared.records.name_diagnostic;
            } else if (prepared.records.diagnostic) {
                failure = {prepared.records.diagnostic->code, prepared.records.diagnostic->message};
            } else {
                failure = {"semantic_unknown", "Name traversal did not consume the complete source"};
            }
            return false;
        }
        asset::SourceNames result;
        static_cast<asset::SourceReceipt &>(result) = prepared.facts;
        result.name_reader_revision = *prepared.facts.file_name_reader_revision;
        const Names names(prepared);
        for (std::size_t ordinal = 0; ordinal < prepared.records.assets.size(); ++ordinal) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (auto name = names.at(ordinal)) {
                const auto &record = prepared.records.assets[ordinal];
                result.names.push_back({ordinal,
                    std::format("native:24:{:08x}", prepared.source->input->directory->entries[ordinal].kind),
                    std::format("0x{:016x}", *record.key),
                    std::move(*name)});
            }
        }
        if (!prepared.source->lease->verify(failure)) {
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool inspect(const std::shared_ptr<cache::ICache> &cache,
        const source::SourceContext &installation,
        const std::filesystem::path &path,
        asset::SourceInspection &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const asset::SourceProgressSink &progress) {
        std::shared_ptr<const PreparedIndex> prepared;
        bool reused = false;
        if (!prepare_index(cache, installation, path, prepared, failure, stop, progress, &reused)) {
            return false;
        }
        asset::SourceInspection result;
        static_cast<asset::SourceIndex &>(result) = prepared->facts;
        if (reused) {
            result.timings = {};
        }
        const Names names(*prepared);
        result.native_entries.reserve(prepared->records.assets.size());
        for (std::size_t ordinal = 0; ordinal < prepared->records.assets.size(); ++ordinal) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            auto item = identity(*prepared, ordinal);
            if (auto name = names.at(ordinal)) {
                item.file_names.push_back(std::move(*name));
            }
            result.native_entries.push_back(std::move(item));
        }
        if (!prepared->source->lease->verify(failure)) {
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        *result.retained_memory_bytes += result.native_entries.capacity() * sizeof(asset::SourceIdentityEntry);
        for (const auto &entry : result.native_entries) {
            *result.retained_memory_bytes += entry.type_id.capacity() + entry.native_key.value_or("").size() +
                entry.payload.bytes.capacity() + entry.file_names.capacity() * sizeof(asset::NameEvidence);
            for (const auto &name : entry.file_names) {
                *result.retained_memory_bytes += name.name.capacity() + name.domain.capacity() +
                    name.logical_key.capacity() + name.rule.capacity() + name.input_sha256.capacity();
            }
        }
        if (progress) {
            progress({asset::SourcePhase::directory, result.declared_asset_slots, result.declared_asset_slots});
        }
        output = std::move(result);
        return true;
    }
}
