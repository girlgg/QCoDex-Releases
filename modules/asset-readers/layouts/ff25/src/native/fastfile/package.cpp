#include <qcodex/database/repositories.hpp>
#include "../model_record.hpp"
#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include "package.hpp"
#include "asset_directory.hpp"
#include "localized_strings.hpp"
#define XXH_INLINE_ALL
#include <xxhash.h>
#include "../../catalog/occurrence.hpp"
#include "../../name_exchange_rules.hpp"
#include "zone/tables.hpp"
#include "zone/source_requests.hpp"
#include "input_stamp.hpp"
#include "source_visibility.hpp"
#include "../images.hpp"
#include "../streams.hpp"
#include <tuple>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/asset/diagnostic.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/fields.hpp>
#include <glaze/cbor.hpp>
#include <format>
#include <map>
#include <list>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <new>
#include <system_error>
#include <thread>
#include <unordered_set>

namespace qcodex::asset_readers::ff25::native::fastfile::storage {
    /// @brief 缓存的单来源独立请求字段；来源租约在每次读取时重新绑定。
    struct SourceRequestArtifact {
        std::string revision, observation, reader, adapter, layout;
        std::vector<zone::SourceRequestField> records;
    };
}
template<> struct glz::meta<qcodex::asset_readers::ff25::native::fastfile::zone::SourceRequestField> {
    using T = qcodex::asset_readers::ff25::native::fastfile::zone::SourceRequestField;
    static constexpr auto value =
        glz::object("ordinal", &T::ordinal, "type", &T::type_hash, "key", &T::key, "names", &T::names);
};
template<> struct glz::meta<qcodex::asset_readers::ff25::native::fastfile::storage::SourceRequestArtifact> {
    using T = qcodex::asset_readers::ff25::native::fastfile::storage::SourceRequestArtifact;
    static constexpr auto value = glz::object("revision",
        &T::revision,
        "observation",
        &T::observation,
        "reader",
        &T::reader,
        "adapter",
        &T::adapter,
        "layout",
        &T::layout,
        "records",
        &T::records);
};

namespace qcodex::asset_readers::ff25::native::fastfile {

    namespace {
        constexpr std::uint64_t artifact_limit = 4 * 1024 * 1024;
        constexpr std::size_t sha256_text_bytes = 64;

        bool source_request_type(std::uint32_t type) {
            return type == 0x29c39002 || type == 0xe4ea2a5f;
        }

        /** @brief 借用资产仓库，按用途和物理来源定位缓存槽。 */
        struct ArtifactSlot {
            database::AssetRepository *repository = nullptr;
            database::AssetRepository::NativeKind kind = {};
            std::string key, layout;
            bool empty() const {
                return key.empty();
            }
        };
        ArtifactSlot source_slot(database::AssetRepository *root,
            database::AssetRepository::NativeKind kind,
            const SourceInput &input,
            std::stop_token stop,
            std::string_view layout = {}) {
            if (!root || !input.receipt.observation_key) {
                return {};
            }
            diagnostics::Failure ignored;
            std::string path;
            if (!io::encode_path(io::path_key(input.receipt.path), path, ignored)) {
                return {};
            }
            io::FieldWriter identity;
            identity.text(path);
            identity.text(input.receipt.identity.provider_id);
            identity.text(input.receipt.identity.family_id);
            identity.text(input.receipt.identity.format_version);
            identity.flag(input.embedded.has_value());
            if (input.embedded) {
                identity.number(input.embedded->ordinal);
                identity.number(input.embedded->key);
                identity.number(input.embedded->offset);
                identity.number(input.embedded->size);
            }
            std::string key;
            if (!crypto::sha256(std::as_bytes(std::span(identity.bytes)), key, ignored, stop)) {
                return {};
            }
            return {root, kind, std::move(key), std::string(layout)};
        }

        bool read_artifact(const ArtifactSlot &path, std::vector<std::byte> &wire, std::stop_token stop) {
            diagnostics::Failure ignored;
            auto bytes = path.repository->native_artifact(path.kind, path.key, stop);
            wire.resize(bytes.size());
            std::ranges::copy(std::as_bytes(std::span(bytes)), wire.begin());
            if (wire.size() <= sha256_text_bytes) {
                return false;
            }
            const auto body = std::span(wire).subspan(sha256_text_bytes);
            std::string digest;
            if (!crypto::sha256(body, digest, ignored, stop) ||
                digest != std::string_view(reinterpret_cast<const char *>(wire.data()), sha256_text_bytes)) {
                return false;
            }
            return true;
        }

        bool publish_artifact(const ArtifactSlot &path,
            const asset::SourceReceipt &receipt,
            std::string_view body,
            std::stop_token stop,
            PackageLoader::RequestBatch *pending = nullptr) {
            if (body.size() > artifact_limit - sha256_text_bytes) {
                return false;
            }
            diagnostics::Failure ignored;
            std::string wire;
            if (!crypto::sha256(std::as_bytes(std::span(body)), wire, ignored, stop)) {
                return false;
            }
            wire += body;
            if (pending) {
                pending->bytes += wire.size();
                pending->records.emplace_back(path.key, std::move(wire));
                pending->receipts.push_back(receipt);
                return true;
            }
            const std::pair record(path.key, std::move(wire));
            return receipt.lease->verify(ignored) &&
                path.repository->store_native_artifacts(path.kind, std::span(&record, 1), stop);
        }

        /** @brief 单物理来源按图像和组装分开保存布局重放证据。两者均不接受前置包和截断。 */
        struct LayoutArtifact {
            ArtifactSlot path;
            std::string revision;
        };

        LayoutArtifact layout_artifact(database::AssetRepository *root,
            const SourceInput &input,
            const zone::Scope &scope,
            const zone::RegistryDefaults *defaults,
            std::string_view layouts,
            bool has_header_reader,
            bool assembly,
            std::stop_token stop) {
            const auto &receipt = input.receipt;
            if (!root || !defaults || layouts.empty() || receipt.input_sha256.empty() ||
                (!assembly && (scope.type_hash != 0xb35135fa || !scope.additional_types.empty())) || scope.capture ||
                scope.observe_fields || scope.previous_unprepared || scope.last_ordinal ||
                scope.mode == zone::Scope::Mode::isolated) {
                return {};
            }
            auto path = source_slot(root, database::AssetRepository::NativeKind::layout, input, stop);
            if (path.empty()) {
                return {};
            }

            io::FieldWriter identity;
            identity.text("ff25.layout-replay/1");
            if (assembly) {
                path.key += ".assembly";
                identity.text("assembly");
                identity.number(scope.additional_types.size());
                for (const auto type : scope.additional_types) {
                    identity.number(type);
                }
            }
            identity.flag(has_header_reader);
            identity.text(layouts);
            identity.text(receipt.input_sha256);
            identity.text(*receipt.observation_key);
            identity.text(receipt.reader_revision);
            identity.text(receipt.adapter_revision);
            identity.number(static_cast<unsigned>(scope.mode));
            identity.flag(scope.isolate_failures);
            identity.number(scope.type_hash);
            identity.number(defaults->identities.size());
            for (auto key : defaults->identities) {
                identity.number(key);
            }
            for (auto bytes : defaults->header_bytes) {
                identity.number(bytes);
            }
            diagnostics::Failure ignored;
            std::string revision;
            if (!crypto::sha256(std::as_bytes(std::span(identity.bytes)), revision, ignored, stop)) {
                return {};
            }
            return {std::move(path), std::move(revision)};
        }

        zone::LayoutReplay read_layout(const LayoutArtifact &artifact, std::stop_token stop) {
            std::vector<std::byte> wire;
            if (!read_artifact(artifact.path, wire, stop)) {
                return {};
            }
            io::FieldReader fields(
                std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t *>(wire.data()) + sha256_text_bytes,
                    wire.size() - sha256_text_bytes));
            diagnostics::Failure ignored;
            std::string revision;
            zone::LayoutReplay replay;
            std::uint64_t count;
            if (!fields.text(revision, ignored) || revision != artifact.revision ||
                !fields.text(replay.verified, ignored) || !fields.number(count, ignored) || !count) {
                return {};
            }
            const auto mask = [](const std::string &bits) {
                return bits.size() == zone::WireLayoutMask{}.size() &&
                    bits.find_first_not_of("01") == std::string::npos;
            };
            for (std::uint64_t i = 0; i < count; ++i) {
                std::uint64_t kind;
                std::string known, values;
                if (!fields.number(kind, ignored) || kind > UINT32_MAX || !fields.text(known, ignored) ||
                    !fields.text(values, ignored) || !mask(known) || !mask(values)) {
                    return {};
                }
                zone::WireLayoutMask used(known), selected(values);
                if (used.none() || (selected & ~used).any() ||
                    !replay.hints.try_emplace(static_cast<std::uint32_t>(kind), used, selected).second) {
                    return {};
                }
            }
            if (!fields.finish(ignored)) {
                return {};
            }
            return replay;
        }

        void publish_layout(const LayoutArtifact &artifact,
            const asset::SourceReceipt &receipt,
            const zone::LayoutReplay &replay,
            std::stop_token stop) {
            io::FieldWriter fields;
            fields.text(artifact.revision);
            fields.text(replay.verified);
            fields.number(replay.hints.size());
            for (const auto &[kind, hint] : replay.hints) {
                fields.number(kind);
                fields.text(hint.first.to_string());
                fields.text(hint.second.to_string());
            }
            if (publish_artifact(artifact.path,
                    receipt,
                    std::string_view(reinterpret_cast<const char *>(fields.bytes.data()), fields.bytes.size()),
                    stop)) {
                QCODEX_MEASURE_COUNT(Ff25::LayoutArtifactWritten, 1);
            }
        }

        /** @brief 在本次有效 FF/FP 目录核对全部声明槽后才交付缓存值，包括正文 delta 的 metadata 目录。 */
        bool read_source_request_artifact(const ArtifactSlot &path,
            const SourceInput &input,
            std::vector<zone::SourceRequestField> &output,
            std::stop_token stop) {
            std::vector<std::byte> wire;
            if (!read_artifact(path, wire, stop)) {
                return false;
            }
            const auto body = std::span(wire).subspan(sha256_text_bytes);
            constexpr glz::opts cbor{.format = glz::CBOR, .error_on_missing_keys = true};
            storage::SourceRequestArtifact artifact;
            const auto error =
                glz::read<cbor>(artifact, std::string_view(reinterpret_cast<const char *>(body.data()), body.size()));
            if (error || error.count != body.size()) {
                return false;
            }
            const auto &receipt = input.receipt;
            if (artifact.revision != receipt.input_sha256 || artifact.observation != receipt.observation_key ||
                artifact.reader != receipt.reader_revision || artifact.adapter != receipt.adapter_revision ||
                artifact.layout != path.layout) {
                QCODEX_MEASURE_COUNT(Ff25::SourceRequestArtifactRevisionMismatch, 1);
                if (artifact.layout != path.layout) {
                    QCODEX_MEASURE_COUNT(Ff25::RequestLayoutChanged, 1);
                }
                if (artifact.revision != receipt.input_sha256) {
                    QCODEX_MEASURE_COUNT(Ff25::RequestRevisionChanged, 1);
                }
                if (artifact.observation != receipt.observation_key) {
                    QCODEX_MEASURE_COUNT(Ff25::RequestObservationChanged, 1);
                }
                if (artifact.reader != receipt.reader_revision) {
                    QCODEX_MEASURE_COUNT(Ff25::RequestReaderChanged, 1);
                }
                if (artifact.adapter != receipt.adapter_revision) {
                    QCODEX_MEASURE_COUNT(Ff25::RequestAdapterChanged, 1);
                }
                return false;
            }
            auto record = artifact.records.begin();
            for (std::size_t ordinal = 0; ordinal < input.directory.assets.size(); ++ordinal) {
                const auto &asset = input.directory.assets[ordinal];
                if (!source_request_type(asset.type_hash)) {
                    continue;
                }
                if (record == artifact.records.end() || record->ordinal != ordinal ||
                    record->type_hash != asset.type_hash || record->key != asset.key) {
                    return false;
                }
                ++record;
            }
            if (record != artifact.records.end()) {
                return false;
            }
            output = std::move(artifact.records);
            return true;
        }

        /** @brief 可重建缓存的写入失败不替代真实请求的来源校验结果。 */
        void stage_source_request_artifact(PackageLoader::RequestBatch &pending,
            const ArtifactSlot &path,
            const asset::SourceReceipt &receipt,
            const std::vector<zone::SourceRequestField> &records,
            std::stop_token stop) {
            std::string body;
            const storage::SourceRequestArtifact artifact{receipt.input_sha256,
                *receipt.observation_key,
                receipt.reader_revision,
                receipt.adapter_revision,
                path.layout,
                records};
            if (glz::write_cbor(artifact, body)) {
                return;
            }
            publish_artifact(path, receipt, body, stop, &pending);
        }

        /** @brief 拥有型来源名称结果的实际向量与字符串容量，不含已析构的临时原生图。 */
        std::uint64_t source_request_bytes(const std::vector<zone::SourceRequestField> &records) {
            std::uint64_t bytes = records.capacity() * sizeof(zone::SourceRequestField);
            for (const auto &record : records) {
                bytes += record.names.capacity() * sizeof(std::string);
                for (const auto &name : record.names) {
                    bytes += name.capacity();
                }
            }
            return bytes;
        }
        std::uint64_t session_cost(const zone::Session &session) {
            const auto &storage = session.storage();
            std::uint64_t bytes = sizeof(storage) + storage.assets.capacity() * 512;
            bytes += session.allocated_bytes();
            bytes += (storage.bindings.size() + storage.asset_references.size() + storage.name_pool.size() +
                         storage.shared_cache.size() + storage.script_string_sources.size()) *
                512;
            bytes += storage.script_strings.capacity() * sizeof(zone::View) + storage.map_script_fields.size() * 128;
            bytes += storage.observed_fields.size() * (sizeof(zone::ObservedField) + sizeof(zone::BindingKey) + 48);
            for (const auto &[_, fields] : storage.observed_structures) {
                bytes += sizeof(zone::ObservedStructures::value_type) + 48 +
                    fields.size() * (sizeof(zone::ObservedStructure) + sizeof(std::size_t) + 48);
            }
            bytes += storage.observed_initializations.size() * (sizeof(std::size_t) + 48);
            bytes += storage.observed_layouts.size() * (sizeof(zone::ObservedLayouts::value_type) + 48);
            if (storage.native) {
                bytes += storage.native->spans.capacity() * sizeof(zone::NativeSpan);
            }
            if (storage.script_table) {
                bytes +=
                    sizeof(zone::ScriptTable) + storage.script_table->slots.capacity() * sizeof(zone::ScriptTableSlot);
            }
            return bytes;
        }
        /** @brief 原生 arena 构建前登记正文工作集估计；完成后把同一租约转给 arena。 */
        bool reserve_session(
            cache::ICache &cache, std::size_t body_bytes, memory::Lease &workspace, diagnostics::Failure &failure) {
            const auto budget = cache.budget();
            const auto &policy = budget->policy();
            const auto estimate = std::max<std::uint64_t>(policy.batch, body_bytes * 4);
            if (!budget->reserve(estimate, workspace, failure)) {
                return false;
            }
            workspace.observe(estimate, true);
            return true;
        }
        bool manage_session(cache::ICache &cache,
            std::shared_ptr<const zone::Session> &session,
            memory::Lease &workspace,
            diagnostics::Failure &failure) {
            return cache.budget()->manage(session, session_cost(*session), workspace, failure);
        }
    }
    /** @brief 本次图实际消费的物理输入；添加依赖后沿用同一个发布租约。 */
    class PackageInputs final : public asset::ISourceLease {
    public:
        std::vector<std::shared_ptr<const asset::ISourceLease>> leases;
        /// @brief 完整值等价组保留所有发生项；此组不能在合并时丢失来源身份。
        std::vector<asset::AssetRef> occurrences;
        void append(std::shared_ptr<const asset::ISourceLease> lease) {
            if (const auto combined = std::dynamic_pointer_cast<const PackageInputs>(lease);
                combined && (combined.get() == this || combined->occurrences.empty())) {
                if (combined.get() != this) {
                    for (const auto &input : combined->leases) {
                        append(input);
                    }
                }
                return;
            }
            if (lease && std::ranges::find(leases, lease) == leases.end()) {
                leases.push_back(std::move(lease));
            }
        }
        /** @brief 展开拥有的等值来源组；普通物理租约不承载资产引用，仍由原 verify 核验。 */
        void append_occurrences(std::vector<asset::AssetRef> &output) const {
            for (const auto &reference : occurrences) {
                if (std::ranges::find(output, reference) == output.end()) {
                    output.push_back(reference);
                }
            }
            for (const auto &lease : leases) {
                if (const auto combined = std::dynamic_pointer_cast<const PackageInputs>(lease)) {
                    combined->append_occurrences(output);
                }
            }
        }
        bool relation_inputs(asset::RelationInputs &inputs) const override {
            for (const auto &lease : leases) {
                if (!inputs.collect(lease)) {
                    return false;
                }
            }
            return true;
        }
        bool verify(diagnostics::Failure &failure) const override {
            std::unordered_set<const asset::ISourceLease *> verified;
            return verify_inputs(verified, failure);
        }

    private:
        /**
         * @brief 本次核验按租约对象身份去重，沿原顺序展开已知输入组，首个失败立即返回。
         * @note 仅在当前同步调用内保留指针；各租约仍由输入组拥有，不按来源路径或值合并。
         */
        friend class PackageGraph;
        bool verify_inputs(std::unordered_set<const asset::ISourceLease *> &verified,
            diagnostics::Failure &failure,
            std::vector<std::shared_ptr<const asset::ISourceLease>> *visibility = nullptr) const {
            if (!verified.insert(this).second) {
                return true;
            }
            for (const auto &lease : leases) {
                if (const auto *combined = dynamic_cast<const PackageInputs *>(lease.get())) {
                    if (!combined->verify_inputs(verified, failure, visibility)) {
                        return false;
                    }
                } else if (visibility && frozen_visibility_input(*lease)) {
                    if (std::ranges::find(*visibility, lease) != visibility->end()) {
                        QCODEX_MEASURE_COUNT(Ff25::ReusedPartitionVisibility, 1);
                        continue;
                    }
                    if (!verify_visibility_input(*lease, verified, failure)) {
                        return false;
                    }
                    visibility->push_back(lease);
                } else if (!verify_visibility_input(*lease, verified, failure)) {
                    return false;
                }
            }
            return true;
        }
    };
    bool verify_partition_inputs(
        std::span<const std::shared_ptr<const asset::ISourceLease>> leases, diagnostics::Failure &failure) {
        QCODEX_MEASURE_SCOPE(Ff25::VerifyPartitionInputs);
        PackageInputs group;
        group.leases.reserve(leases.size());
        for (const auto &lease : leases) {
            if (lease) {
                group.leases.push_back(lease);
            }
        }
        return group.verify(failure);
    }
    /** @brief 不含目录借用或可变请求图的原生准备；共享会话和已解析依赖均已核验。 */
    struct PreparedPackage {
        explicit PreparedPackage(const PackageGraph &graph)
            : native_zones(graph.native_zones), loaded_zones(graph.loaded_zones),
              dependency_chains(graph.dependency_chains), resolved_assets(graph.resolved_assets),
              inputs(std::make_shared<const PackageInputs>(*graph.inputs)), cpu(graph.cpu),
              structure_headers_consulted(graph.structure_headers_consulted) {}
        std::uint64_t metadata_cost() const {
            std::uint64_t bytes = sizeof(PreparedPackage) +
                (native_zones.size() + loaded_zones.size()) * (sizeof(LoadedZone) + 2048) +
                resolved_assets.size() * (sizeof(PackageGraph::ResolvedAsset) + 2048);
            for (const auto &chain : dependency_chains) {
                bytes += chain.size() * (sizeof(LoadedZone) + 2048);
            }
            return bytes;
        }
        std::uint64_t retained_cost() const {
            auto bytes = metadata_cost();
            for (const auto &loaded : loaded_zones) {
                bytes += session_cost(*loaded.session);
            }
            return bytes;
        }
        bool bind(const std::shared_ptr<const PreparedPackage> &owner,
            PackageGraph::IndexSource index,
            const std::shared_ptr<PackageRequestState> &request,
            std::shared_ptr<const PackageGraph> &output,
            diagnostics::Failure &failure) const {
            QCODEX_MEASURE_SCOPE(Ff25::BindPreparedPackage);
            if (!inputs->verify(failure)) {
                return false;
            }
            std::vector<LoadedZone> providers(native_zones.begin() + 1, native_zones.end());
            auto graph = std::make_shared<PackageGraph>(native_zones.front(), std::move(providers), inputs);
            graph->derived_index = std::move(index);
            graph->loaded_zones = loaded_zones;
            graph->dependency_chains = dependency_chains;
            graph->resolved_assets = resolved_assets;
            graph->structure_headers_consulted = structure_headers_consulted;
            graph->cpu = cpu;
            graph->request = request;
            const auto retain = [&](auto &zones) {
                for (auto &loaded : zones) {
                    loaded.session = std::shared_ptr<const zone::Session>(owner, loaded.session.get());
                }
            };
            retain(graph->native_zones);
            retain(graph->loaded_zones);
            for (auto &chain : graph->dependency_chains) {
                retain(chain);
            }
            if (!cpu->manage(graph, metadata_cost(), failure)) {
                return false;
            }
            output = std::move(graph);
            return true;
        }
        std::deque<LoadedZone> native_zones, loaded_zones;
        std::vector<std::deque<LoadedZone>> dependency_chains;
        std::map<PackageGraph::ResolutionKey, PackageGraph::ResolvedAsset> resolved_assets;
        std::shared_ptr<const PackageInputs> inputs;
        std::shared_ptr<memory::Budget> cpu;
        bool structure_headers_consulted;
    };
    /// @brief 只供采样关联，截到导出浮点能精确表达的范围。实际命中始终比较完整键。
    static std::uint64_t sample_identity(std::string_view value) {
        return std::hash<std::string_view>{}(value) & 0xffffffffffffull;
    }

    /** @brief 每种来源/解析边界只保留当前修订；退休者在独立释放线程结清，不借用目录或读取回调。
     * @note 显式回收只移除无绑定读取者的准备；析构等待退休队列结清。账本沿共享所有权继续计费。
     */
    class NativePreparations {
        struct Entry {
            std::string revision;
            std::shared_ptr<const PreparedPackage> value;
            std::uint64_t bytes = 0, touched = 0;
        };
        struct Retired {
            std::vector<std::shared_ptr<const void>> values;
            measurement::Correlation origin;
        };

    public:
        explicit NativePreparations(const std::shared_ptr<memory::Budget> &cpu)
            : target(cpu->policy().cache), pressure(cpu->reclaimer([this] {
                  trim_idle();
              })) {}
        ~NativePreparations() {
            pressure = {};
            {
                const std::lock_guard lock(mutex);
                closing = true;
            }
            ready.notify_one();
            if (worker.joinable()) {
                worker.join();
            }
        }
        std::shared_ptr<const PreparedPackage> find(const std::string &key, const std::string &revision) {
            const std::lock_guard lock(mutex);
            const auto found = entries.find(key);
            if (found == entries.end() || found->second.revision != revision) {
                return nullptr;
            }
            found->second.touched = ++clock;
            return found->second.value;
        }
        /// @brief 首扫和组装读取器可以独立装配，交接一次后由消费图保留会话。
        std::shared_ptr<const PreparedPackage> take_indexed(const std::string &key) {
            const std::lock_guard lock(mutex);
            const auto found = entries.find(key);
            if (found == entries.end()) {
                return {};
            }
            retained_bytes -= found->second.bytes;
            auto value = std::move(found->second.value);
            entries.erase(found);
            return value;
        }
        void retain(std::string key, std::string revision, std::shared_ptr<const PreparedPackage> value) {
            {
                const std::lock_guard lock(mutex);
                auto &entry = entries[std::move(key)];
                if (entry.value) {
                    QCODEX_MEASURE_QUEUE(Ff25::PreparationSuperseded, sample_identity(entry.revision));
                    retained_bytes -= entry.bytes;
                    enqueue({std::move(entry.value)});
                }
                const auto bytes = value->retained_cost();
                entry = {std::move(revision), std::move(value), bytes, ++clock};
                retained_bytes += bytes;
                // 只淘汰空闲准备以接近既有软目标；超大单项和活动读取均可超过目标。
                while (retained_bytes > target) {
                    auto victim = entries.end();
                    for (auto at = entries.begin(); at != entries.end(); ++at) {
                        if (at->second.value.use_count() == 1 &&
                            (victim == entries.end() || at->second.touched < victim->second.touched)) {
                            victim = at;
                        }
                    }
                    if (victim == entries.end()) {
                        break;
                    }
                    QCODEX_MEASURE_QUEUE(Ff25::PreparationCapacityDrop, sample_identity(victim->second.revision));
                    QCODEX_MEASURE_COUNT(Ff25::PreparationCapacityBytes, victim->second.bytes);
                    retained_bytes -= victim->second.bytes;
                    enqueue({std::move(victim->second.value)});
                    entries.erase(victim);
                }
            }
            ready.notify_one();
        }
        void retire(std::vector<std::shared_ptr<const void>> values) {
            {
                const std::lock_guard lock(mutex);
                enqueue(std::move(values));
            }
            ready.notify_one();
        }

        /// @brief 在调用线程释放尚未交给释放线程的队列及已无读取者的准备。
        void release_under_pressure() {
            std::deque<Retired> retiring;
            {
                const std::lock_guard lock(mutex);
                retiring.swap(pending);
            }
            retiring.clear();

            std::vector<std::shared_ptr<const void>> idle;
            {
                const std::lock_guard lock(mutex);
                extract_idle(idle);
            }
        }

    private:
        /// @brief 调用方持索引锁，仅转交拥有者；真实析构始终在锁外的释放线程执行。
        void enqueue(std::vector<std::shared_ptr<const void>> values) {
            if (values.empty()) {
                return;
            }
            Retired batch{std::move(values), {}};
            measurement::Association capture([&] {
                batch.origin = measurement::correlation();
                return batch.origin;
            });
            if (!worker.joinable()) {
                worker = std::jthread([this] {
                    release();
                });
            }
            pending.push_back(std::move(batch));
        }
        void trim_idle() {
            {
                const std::lock_guard lock(mutex);
                std::vector<std::shared_ptr<const void>> retired;
                extract_idle(retired);
                enqueue(std::move(retired));
            }
            ready.notify_one();
        }
        /// @brief 调用方持准备索引锁，将空闲拥有者转交给锁外释放方。
        void extract_idle(std::vector<std::shared_ptr<const void>> &retired) {
            for (auto at = entries.begin(); at != entries.end();) {
                if (at->second.value.use_count() == 1) {
                    QCODEX_MEASURE_QUEUE(Ff25::PreparationPressureDrop, sample_identity(at->second.revision));
                    QCODEX_MEASURE_COUNT(Ff25::PreparationPressureBytes, at->second.bytes);
                    retired.push_back(std::move(at->second.value));
                    retained_bytes -= at->second.bytes;
                    at = entries.erase(at);
                } else {
                    ++at;
                }
            }
        }
        void release() {
            for (;;) {
                Retired batch;
                {
                    std::unique_lock lock(mutex);
                    ready.wait(lock, [&] {
                        return closing || !pending.empty();
                    });
                    if (pending.empty()) {
                        return;
                    }
                    batch = std::move(pending.front());
                    pending.pop_front();
                }
                measurement::Association association([&] {
                    return std::move(batch.origin);
                });
                QCODEX_MEASURE_SCOPE(Ff25::ReleaseRetiredPackages);
                batch.values.clear();
            }
        }
        std::mutex mutex;
        std::condition_variable ready;
        std::map<std::string, Entry> entries;
        std::deque<Retired> pending;
        std::uint64_t target = 0, retained_bytes = 0, clock = 0;
        bool closing = false;
        std::jthread worker;
        memory::Reclaimer pressure;
    };
    namespace {
        std::string source_key(
            const std::filesystem::path &path, std::string_view revision, const std::optional<EmbeddedRegion> &region) {
            return io::path_scope(path) + ":" + std::string(revision) + ":" +
                (region ? std::format("{}:{}:{}:{}", region->ordinal, region->key, region->offset, region->size) : "");
        }
        bool material_dependency(std::uint32_t kind, bool material_image) {
            return kind == 10u || kind == 13u || (kind == zone::image_kind && material_image);
        }
    }
    /** @brief 在固定目录修订内共享完整的有序候选列表。只在查找和发布时加锁。 */
    struct CatalogCandidates {
        using Rows = std::vector<asset::AssetRef>;
        using Key = std::tuple<std::filesystem::path, std::uint32_t, std::uint64_t>;
        std::string revision;
        std::mutex mutex;
        // 有修订的地图索引才跨请求滚动。链表借用稳定的 map 键，删除节点前先摘链。
        using Order = std::list<const Key *>;
        struct Entry {
            std::shared_ptr<const Rows> rows;
            std::size_t cost;
            Order::iterator position;
        };
        Order order;
        std::map<Key, Entry> entries;
        std::size_t bytes = 0;
        static constexpr std::size_t limit = 8 * 1024 * 1024;
        static constexpr std::size_t entry_cost = sizeof(asset::AssetRef) + 2048;

        std::shared_ptr<const Rows> find(const Key &key) {
            const std::lock_guard lock(mutex);
            const auto it = entries.find(key);
            if (it == entries.end()) {
                return nullptr;
            }
            if (!revision.empty()) {
                order.splice(order.end(), order, it->second.position);
            }
            return it->second.rows;
        }

        void retain(const Key &key, std::shared_ptr<const Rows> rows) {
            const auto cost = sizeof(Key) + 128 +
                std::get<0>(key).native().size() * sizeof(std::filesystem::path::value_type) +
                rows->size() * entry_cost;
            if (cost > limit) {
                QCODEX_MEASURE_COUNT(Ff25::CandidateOversize, 1);
                return;
            }
            const std::lock_guard lock(mutex);
            if (entries.contains(key)) {
                return;
            }
            const bool full = cost > limit - bytes;
            if (full && revision.empty()) {
                QCODEX_MEASURE_COUNT(Ff25::CandidateCapacityMiss, 1);
                return;
            }
            while (cost > limit - bytes) {
                const auto victim = entries.find(*order.front());
                order.pop_front();
                bytes -= victim->second.cost;
                entries.erase(victim);
                QCODEX_MEASURE_COUNT(Ff25::CandidateReplaced, 1);
            }
            Order incoming;
            if (!revision.empty()) {
                incoming.push_back(nullptr);
            }
            auto it = entries.emplace(key, Entry{std::move(rows), cost, {}}).first;
            if (!incoming.empty()) {
                // 先分配节点再发布，顺序扫描的新键只试占冷端，命中后才提升。
                incoming.front() = &it->first;
                it->second.position = incoming.begin();
                order.splice(order.begin(), incoming);
            }
            bytes += cost;
            QCODEX_MEASURE_QUEUE(Ff25::CandidateIndexBytes, bytes);
        }
    };

    /** @brief 同步请求内的按类型引用决议；不把共享池 token 或外部流键作为资产身份。 */
    struct PackageRequestState {
        const PackageLoader &loader;
        source::SourceContext game;
        const catalog::IReferences *references;
        std::stop_token cancel;
        PackageRequest *owner;
        asset::GeometryReadProgressSink read_progress;
        PackageRequest::DependencySelection dependency_selection;
        bool capture = false;
        bool visibility_upgraded = false;
        /// @brief 仅在比较不同存储表示时打开，普通同流键选择仍由实际解码取得流租约。
        std::optional<Streams> comparison_streams;
        std::optional<asset::SourceReceipt> map_root;
        std::optional<EmbeddedRegion> map_region;
        /// @brief 本次同步请求保留已读图，避免导入会话后辅助图销毁而重复解析同一来源。
        /// 图只弱引用本请求；请求结束即释放该索引，不延长冻结目录或取消令牌寿命。
        std::map<std::string, std::shared_ptr<const PackageGraph>> sources;
        /// @brief 图像完成范围独立于同一 FF 当前用于依赖解析的图，只随本次请求持有。
        std::map<std::string, std::shared_ptr<const PackageGraph>> image_sources;
        std::set<std::string> resolving;
        std::optional<catalog::CatalogStatus> directory_status;
        /// @brief 当前冻结目录和查询范围的拥有型复用身份，不缓存 IReferences 借用。
        std::optional<std::string> reference_revision;
        /// @brief 按完整来源身份固定已核验的原生请求边，不把目录同名集合当作可见集合。
        std::map<std::string, std::shared_ptr<const SourceVisibility>> visibility;
        /// @brief 仅复用本请求完整地图范围的布局拒绝，不缓存候选键或调用方诊断。
        struct LayoutRejection {
            std::shared_ptr<const asset::ISourceLease> inputs;
            diagnostics::Failure issue;
        };
        std::map<std::string, LayoutRejection> rejected_layouts;
        std::map<std::pair<std::uint32_t, std::uint64_t>, std::vector<asset::AssetRef>> selection_dependencies;
        std::shared_ptr<CatalogCandidates> candidates_index = std::make_shared<CatalogCandidates>();
        std::uint32_t query_pages = 0, query_hits = 0;
        /// @brief 本读取会话的脚本文本值索引；不持有原生图或 BODY。
        std::map<std::string, std::map<std::uint64_t, std::string>> script_texts;
        memory::Lease script_text_memory;
        /// @brief 按真实文件和嵌入区域分开保存模型字段证据，不能混入通用脚本表。
        struct ModelTexts {
            std::map<std::uint64_t, std::string> values;
            std::shared_ptr<const asset::ISourceLease> lease;
        };
        std::map<std::string, ModelTexts> model_texts;
        /// @brief 同一物理修订下的不同脚本键共用目录及租约，不重复打开名称来源。
        std::map<std::string, std::shared_ptr<const RangedSource>> name_sources;

        /** @brief 比较同一来源范围内两个图像发生项的原生描述、完整流表和常驻像素。
         * @note 只接受没有可选缓冲的文件域。流表完全相同时，随后仍由当前安装解析实际流并核验其租约。
         */
        bool equal_images(const PackageGraph &left_graph,
            zone::View left,
            const PackageGraph &right_graph,
            zone::View right,
            diagnostics::Failure &failure) {
            ImageInput left_image, right_image;
            if (!image_input(left_graph, left, left_image, failure, cancel) ||
                !image_input(right_graph, right, right_image, failure, cancel)) {
                return false;
            }
            const ByteSpan left_header = left_image.header;
            const ByteSpan right_header = right_image.header;
            const auto closed = [](const ImageInput &image, ByteSpan header) {
                return (header[20] & 0x40u) == 0u && zone::decode<std::uint64_t>(header.subspan(8, 8)) == 0u &&
                    (!image.streams.empty() || zone::decode<std::uint64_t>(header.subspan(48, 8)) == 0u) &&
                    (!image.resident.empty() || zone::decode<std::uint64_t>(header.subspan(56, 8)) == 0u);
            };
            const auto reject = [&](std::string_view detail) {
                failure = {"ambiguous_dependency", detail};
                return false;
            };
            // 仅忽略已完整读取的流表与常驻体的包内地址，保留全部其他原始头字节。
            if (!closed(left_image, left_header) || !closed(right_image, right_header)) {
                return reject("Image occurrences have native pointer fields outside the verified image input");
            }
            if (!std::ranges::equal(left_header.first(48), right_header.first(48))) {
                return reject("Image occurrences have different native header fields");
            }
            if (left_image.streams != right_image.streams) {
                return reject("Image occurrences have different full native stream tables");
            }
            if (left_image.resident != right_image.resident) {
                return reject("Image occurrences have different native resident bytes");
            }
            asset::ImageData description;
            return describe_image(left_image, description, failure);
        }
        /**
         * @brief 核对已证 XModelSurfs 布局的完整记录、子节点别名和原几何缓冲。
         * @note 只移除两端已闭合的 FastFile 指针地址。流键、期望长度和驻留字节均参与核验。
         */
        bool equal_surface_sets(const PackageGraph &left_graph,
            zone::View left,
            const PackageGraph &right_graph,
            zone::View right,
            diagnostics::Failure &failure) {
            struct Edge {
                std::size_t slot, target;
            };

            const auto *left_profile = left_graph.model_layouts(left, failure);
            if (!left_profile) {
                return false;
            }
            const auto *right_profile = right_graph.model_layouts(right, failure);
            if (!right_profile) {
                return false;
            }
            const auto &layouts = *left_profile;
            const auto &set = layouts.surface_set;
            const auto &surface_layout = layouts.surface;
            const auto &shared = layouts.shared_buffer;
            const auto surface_bytes = surface_layout.size;
            constexpr std::size_t resident_node = 4u;
            Edge root_edges[]{{set.at("surfaces"), 1}, {set.at("geometry_buffer"), 2}, {set.at("instance_buffer"), 3}};
            std::vector<std::optional<zone::View>> left_nodes(6), right_nodes(6);
            left_nodes[0] = left;
            right_nodes[0] = right;
            const auto reject = [&]() {
                failure = {"ambiguous_dependency",
                    "XModelSurfs occurrences require identical closed surface bindings and stream values in a verified layout"};
                return false;
            };
            const auto read_node = [&](const PackageGraph &graph,
                                       auto &nodes,
                                       std::size_t index,
                                       std::size_t extent,
                                       std::span<const Edge> edges,
                                       ByteSpan &bytes) {
                const auto view = nodes[index];
                if (!view || view->size != extent) {
                    return reject();
                }
                const LoadedZone *origin;
                if (!graph.origin(*view, origin, failure) || !graph.bytes(*view, bytes, failure)) {
                    return false;
                }
                const auto &storage = origin->session->storage();
                const zone::BindingKey low{view->allocation, view->offset};
                const zone::BindingKey high{view->allocation, view->offset + view->size};
                const auto external = storage.asset_references.lower_bound(low);
                const auto unresolved = storage.unresolved_bindings.lower_bound(low);
                if ((external != storage.asset_references.end() && external->first < high) ||
                    (unresolved != storage.unresolved_bindings.end() && unresolved->first < high) ||
                    storage.default_clones.contains(*view)) {
                    return reject();
                }
                auto binding = storage.bindings.lower_bound(low);
                const auto end = storage.bindings.lower_bound(high);
                for (const auto &[slot, target] : edges) {
                    if (binding == end || binding->first.second != view->offset + slot) {
                        return reject();
                    }
                    std::optional<zone::View> child;
                    if (!graph.resolve(*view, slot, child, failure)) {
                        return false;
                    }
                    if (!child || (nodes[target] && nodes[target] != child)) {
                        return reject();
                    }
                    nodes[target] = child;
                    ++binding;
                }
                return binding == end || reject();
            };
            ByteSpan left_fields;
            const auto compare_node = [&](std::size_t index, std::size_t extent, std::span<const Edge> edges) {
                if (cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                ByteSpan right_fields;
                if (!read_node(left_graph, left_nodes, index, extent, edges, left_fields) ||
                    !read_node(right_graph, right_nodes, index, extent, edges, right_fields)) {
                    return false;
                }
                std::size_t start = 0;
                for (const auto &edge : edges) {
                    if (!std::ranges::equal(left_fields.subspan(start, edge.slot - start),
                            right_fields.subspan(start, edge.slot - start))) {
                        return reject();
                    }
                    start = edge.slot + 8;
                }
                return std::ranges::equal(left_fields.subspan(start), right_fields.subspan(start)) || reject();
            };
            if (left.size != set.size || layouts.revision != right_profile->revision) {
                return reject();
            }
            if (!left_graph.bytes(left, left_fields, failure)) {
                return false;
            }
            const bool primary_only =
                zone::decode<std::uint64_t>(left_fields.subspan(set.at("instance_buffer"), 8)) == 0u;
            const auto root_bindings = std::span(root_edges).first(primary_only ? 2u : 3u);
            std::ranges::sort(root_bindings, {}, &Edge::slot);
            if (!compare_node(0u, set.size, root_bindings)) {
                return false;
            }
            const std::size_t surface_count =
                zone::decode<std::uint16_t>(left_fields.subspan(set.count_at("surfaces"), 2));
            if (!surface_count || left_nodes[1]->size != surface_count * surface_bytes) {
                return reject();
            }
            ByteSpan surfaces;
            if (!left_graph.bytes(*left_nodes[1], surfaces, failure)) {
                return false;
            }
            // 由原生数量和实际绑定形成边。相同的子体在两侧都必须保持相同的别名关系。
            std::vector<Edge> edges;
            std::vector<std::size_t> extents;
            for (std::size_t i = 0; i < surface_count; ++i) {
                const auto base = i * surface_bytes;
                const auto present = [&](auto name) {
                    return zone::decode<std::uint64_t>(surfaces.subspan(base + surface_layout.at(name), 8)) != 0;
                };
                if (present("geometry_buffer")) {
                    edges.push_back({base + surface_layout.at("geometry_buffer"), 2});
                }
                if (present("instance_buffer")) {
                    if (primary_only) {
                        return reject();
                    }
                    edges.push_back({base + surface_layout.at("instance_buffer"), 3});
                }
                const auto rigid = surfaces[base + surface_layout.count_at("rigid_groups")];
                for (const auto &[name, stride] : {std::pair{"rigid_groups", layouts.rigid_group.size},
                         std::pair{"rigid_auxiliary", layouts.rigid_auxiliary.size}}) {
                    if (present(name)) {
                        if (!rigid) {
                            return reject();
                        }
                        edges.push_back({base + surface_layout.at(name), 6 + extents.size()});
                        extents.push_back(rigid * stride);
                    }
                }
            }
            left_nodes.resize(6 + extents.size());
            right_nodes.resize(left_nodes.size());
            std::ranges::sort(edges, {}, &Edge::slot);
            if (!compare_node(1, surfaces.size(), edges)) {
                return false;
            }
            for (std::size_t i = 0; i < extents.size(); ++i) {
                if (!compare_node(6 + i, extents[i], {})) {
                    return false;
                }
            }
            for (std::size_t node = 2; node < (primary_only ? 3u : 4u); ++node) {
                ByteSpan a, b;
                if (!left_graph.bytes(*left_nodes[node], a, failure) ||
                    !right_graph.bytes(*right_nodes[node], b, failure)) {
                    return false;
                }
                if (a.size() != shared.size || b.size() != shared.size) {
                    return reject();
                }
                const auto word = [&](ByteSpan bytes, auto name) {
                    return zone::decode<std::uint64_t>(bytes.subspan(shared.at(name), 8));
                };
                const auto count = [&](ByteSpan bytes, auto name) {
                    return zone::decode<std::uint32_t>(bytes.subspan(shared.at(name), 4));
                };
                const auto length = count(a, "buffer_byte_count");
                const bool local_a = word(a, "inline_data") != 0;
                const bool local_b = word(b, "inline_data") != 0;
                const auto valid = [&](ByteSpan bytes, bool local) {
                    return local ? count(bytes, "inline_byte_count") == length &&
                            (count(bytes, "flags") & layouts.shared_buffer_inline_mask) != 0
                                 : word(bytes, "geometry_stream_key") != 0;
                };
                if (!length || count(b, "buffer_byte_count") != length || !valid(a, local_a) || !valid(b, local_b)) {
                    return reject();
                }
                const auto payload = resident_node + (node - 2);
                const Edge edge[]{{shared.at("inline_data"), payload}};
                if (local_a == local_b) {
                    if (!compare_node(node, shared.size, std::span(edge).first(local_a ? 1 : 0)) ||
                        (local_a && !compare_node(payload, length, {}))) {
                        return false;
                    }
                    continue;
                }
                // 同一逻辑流的驻留表示与外流表示必须实际解码比较，不能只核对声明长度。
                const auto &resident = local_a ? left_graph : right_graph;
                const auto &external = local_a ? right_graph : left_graph;
                auto &local_nodes = local_a ? left_nodes : right_nodes;
                auto &stream_nodes = local_a ? right_nodes : left_nodes;
                ByteSpan header, remote, bytes;
                if (!read_node(resident, local_nodes, node, shared.size, edge, header) ||
                    !read_node(external, stream_nodes, node, shared.size, {}, remote) ||
                    !read_node(resident, local_nodes, payload, length, {}, bytes)) {
                    return false;
                }
                if (count(header, "flags") != layouts.shared_buffer_inline_mask ||
                    !std::ranges::equal(header.subspan(shared.at("buffer_byte_count")),
                        remote.subspan(shared.at("buffer_byte_count")))) {
                    return reject();
                }
                if (!comparison_streams) {
                    Streams streams;
                    if (!Streams::open(game, streams, failure, cancel)) {
                        return false;
                    }
                    comparison_streams.emplace(std::move(streams));
                }
                StreamData data;
                if (!comparison_streams->read(word(remote, "geometry_stream_key"), length, data, failure, cancel)) {
                    return false;
                }
                if (!std::ranges::equal(bytes, data.bytes)) {
                    return reject();
                }
                external.inputs->append(
                    fastfile::source_lease(comparison_streams->leases(), comparison_streams->bind_lease({})));
            }
            std::map<zone::View, zone::View> aliases;
            std::set<zone::View> targets;
            for (std::size_t i = 0; i < left_nodes.size(); ++i) {
                if (!left_nodes[i] || !right_nodes[i]) {
                    continue;
                }
                const auto [it, inserted] = aliases.emplace(*left_nodes[i], *right_nodes[i]);
                if (it->second != *right_nodes[i] || (inserted && !targets.insert(*right_nodes[i]).second)) {
                    return reject();
                }
            }
            return true;
        }
        /** @brief 仅在原生记录、绑定图像头和完整常驻 PQ 体数据相同时允许复用任一发生项。 */
        bool equal_resident_color_grades(const PackageGraph &left_graph,
            zone::View left,
            const PackageGraph &right_graph,
            zone::View right,
            diagnostics::Failure &failure) {
            const auto reject = [&]() {
                failure = {"ambiguous_dependency", "Color grade occurrences do not have identical resident PQ volumes"};
                return false;
            };
            ByteSpan left_fields, right_fields;
            if (!left_graph.bytes(left, left_fields, failure) || !right_graph.bytes(right, right_fields, failure)) {
                return false;
            }
            const auto *left_profile = left_graph.model_layouts(left, failure);
            if (!left_profile) {
                return false;
            }
            const auto *right_profile = right_graph.model_layouts(right, failure);
            if (!right_profile) {
                return false;
            }
            const auto *left_layout = left_profile->features.root_for_extent(44, left_fields.size());
            const auto *right_layout = right_profile->features.root_for_extent(44, right_fields.size());
            if (!left_layout || !right_layout || !std::ranges::equal(left_fields, right_fields)) {
                return reject();
            }
            const auto encoding = [](ByteSpan fields, const FeatureRecord &layout) {
                return fields[layout.wire.at("color_encoding")];
            };
            const auto resolution = [](ByteSpan fields, const FeatureRecord &layout) {
                return zone::decode<std::uint32_t>(fields.subspan(layout.wire.at("resolution"), 4));
            };
            const auto width = resolution(left_fields, *left_layout);
            const auto &packing = left_layout->constants;
            if (packing != right_layout->constants ||
                encoding(left_fields, *left_layout) != packing.at("pq_encoding") ||
                encoding(right_fields, *right_layout) != packing.at("pq_encoding") ||
                width != packing.at("pq_resolution") || width != resolution(right_fields, *right_layout)) {
                return reject();
            }
            const auto &left_slot = *left_layout->child("image");
            const auto &right_slot = *right_layout->child("image");
            std::optional<zone::View> left_texture, right_texture;
            if (!left_graph.asset_field(left, left_slot.offset, left_slot.kind, left_texture, failure) ||
                !right_graph.asset_field(right, right_slot.offset, right_slot.kind, right_texture, failure)) {
                return false;
            }
            if (!left_texture || !right_texture) {
                return reject();
            }
            ImageInput left_image, right_image;
            if (!image_input(left_graph, *left_texture, left_image, failure, cancel) ||
                !image_input(right_graph, *right_texture, right_image, failure, cancel)) {
                return false;
            }
            const auto volume_bytes = std::size_t(width) * width * width * packing.at("pq_voxel_bytes");
            if (left_image.header != right_image.header || !left_image.streams.empty() ||
                !right_image.streams.empty() || left_image.resident.size() != volume_bytes ||
                left_image.resident != right_image.resident) {
                return reject();
            }
            asset::ImageData description;
            if (!describe_image(left_image, description, failure)) {
                return false;
            }
            if (description.dimension != asset::ImageDimension::d3 ||
                description.dxgi_format != packing.at("pq_dxgi") || description.srgb || description.width != width ||
                description.height != width || description.depth != width || description.array_layers != 1 ||
                description.mip_count != 1) {
                return reject();
            }
            return true;
        }
        /** @brief 比较模型的原生字段和子体。跨包未命中还须逐层展开材质、图像和表面。 */
        bool equal_model_inputs(const PackageGraph &left_graph,
            zone::View left,
            const PackageGraph &right_graph,
            zone::View right,
            diagnostics::Failure &failure,
            bool expand_dependencies) {
            using ObjectPair = std::pair<zone::View, zone::View>;
            std::vector<ObjectPair> pending{{left, right}};
            std::set<ObjectPair> compared;
            const auto reject = [&](std::string_view reason) {
                failure = {"ambiguous_dependency", reason};
                return false;
            };
            const auto fields = [](const zone::Storage &storage, zone::View object) {
                const zone::BindingKey begin{object.allocation, object.offset};
                const zone::BindingKey end{object.allocation, object.offset + object.size};
                std::vector<std::size_t> offsets;
                for (auto binding = storage.bindings.lower_bound(begin);
                    binding != storage.bindings.end() && binding->first < end;
                    ++binding) {
                    offsets.push_back(binding->first.second - object.offset);
                }
                for (auto ref = storage.asset_references.lower_bound(begin);
                    ref != storage.asset_references.end() && ref->first < end;
                    ++ref) {
                    offsets.push_back(ref->first.second - object.offset);
                }
                std::ranges::sort(offsets);
                offsets.erase(std::ranges::unique(offsets).begin(), offsets.end());
                return offsets;
            };
            const auto ready = [](const zone::Storage &storage, zone::View object) {
                const auto unresolved = storage.unresolved_bindings.lower_bound({object.allocation, object.offset});
                return !storage.default_clones.contains(object) &&
                    (unresolved == storage.unresolved_bindings.end() ||
                        unresolved->first >= zone::BindingKey{object.allocation, object.offset + object.size});
            };
            const auto literal_key = [](const zone::AssetReference &ref, ByteSpan field) {
                const auto wire = zone::decode<std::uint64_t>(field);
                const auto key = wire & zone::name_mask;
                return !ref.name && !ref.address_query && ref.key == wire && key != 0u && key != zone::name_mask &&
                    key != 0x3fffffffffffffffull;
            };
            while (!pending.empty()) {
                if (cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto pair = pending.back();
                pending.pop_back();
                if (!compared.insert(pair).second) {
                    continue;
                }
                const auto [left_object, right_object] = pair;
                const LoadedZone *left_owner, *right_owner;
                ByteSpan left_bytes, right_bytes;
                if (!left_graph.origin(left_object, left_owner, failure) ||
                    !right_graph.origin(right_object, right_owner, failure) ||
                    !left_graph.bytes(left_object, left_bytes, failure) ||
                    !right_graph.bytes(right_object, right_bytes, failure)) {
                    return false;
                }
                const auto &left_storage = left_owner->session->storage();
                const auto &right_storage = right_owner->session->storage();
                if (left_bytes.size() != right_bytes.size() || !ready(left_storage, left_object) ||
                    !ready(right_storage, right_object)) {
                    return reject("XModel occurrences have different object lengths or unresolved native bindings");
                }
                const auto offsets = fields(left_storage, left_object);
                if (offsets != fields(right_storage, right_object)) {
                    return reject("XModel occurrences have different native binding layouts");
                }
                std::size_t start = 0;
                for (const auto offset : offsets) {
                    if (offset < start || offset + 8u > left_bytes.size() ||
                        !std::ranges::equal(
                            left_bytes.subspan(start, offset - start), right_bytes.subspan(start, offset - start))) {
                        return reject("XModel occurrences have different native object fields");
                    }
                    start = offset + 8u;
                    const auto left_ref =
                        left_storage.asset_references.find({left_object.allocation, left_object.offset + offset});
                    const auto right_ref =
                        right_storage.asset_references.find({right_object.allocation, right_object.offset + offset});
                    const bool asset_field = left_ref != left_storage.asset_references.end();
                    if (asset_field != (right_ref != right_storage.asset_references.end()) ||
                        (asset_field && left_ref->second.kind != right_ref->second.kind)) {
                        return reject("XModel occurrences bind different native asset types");
                    }
                    std::optional<zone::View> left_child, right_child;
                    if (asset_field) {
                        const auto kind = left_ref->second.kind;
                        const bool native_name_pair = literal_key(left_ref->second, left_bytes.subspan(offset, 8u)) &&
                            literal_key(right_ref->second, right_bytes.subspan(offset, 8u));
                        if (native_name_pair && left_ref->second.key != right_ref->second.key) {
                            return reject("XModel occurrences reference different native asset keys");
                        }
                        if (!expand_dependencies && native_name_pair && kind != 7u) {
                            continue;
                        }
                        const auto use = expand_dependencies ? PackageGraph::NameReference::model_input
                                                             : PackageGraph::NameReference::regular;
                        if (!left_graph.asset_field(
                                left_object, offset, kind, left_child, failure, kind == zone::image_kind, use) ||
                            !right_graph.asset_field(
                                right_object, offset, kind, right_child, failure, kind == zone::image_kind, use)) {
                            return false;
                        }
                        if (expand_dependencies && left_child && right_child) {
                            if (kind == 7u) {
                                if (!equal_surface_sets(left_graph, *left_child, right_graph, *right_child, failure)) {
                                    return false;
                                }
                                continue;
                            }
                            if (kind == zone::image_kind) {
                                if (!equal_images(left_graph, *left_child, right_graph, *right_child, failure)) {
                                    return false;
                                }
                                continue;
                            }
                        }
                        if (!expand_dependencies && kind == 10u && left_child && right_child) {
                            ByteSpan left_material, right_material;
                            std::uint64_t left_key, right_key;
                            if (!left_graph.bytes(*left_child, left_material, failure) ||
                                !right_graph.bytes(*right_child, right_material, failure) ||
                                !u64(left_material, 0, left_key, failure) ||
                                !u64(right_material, 0, right_key, failure)) {
                                return false;
                            }
                            if (!left_key || left_key != right_key) {
                                return reject("XModel occurrences bind different native material keys");
                            }
                            continue;
                        }
                    } else if (!left_graph.resolve(left_object, offset, left_child, failure) ||
                        !right_graph.resolve(right_object, offset, right_child, failure)) {
                        return false;
                    }
                    if (!left_child || !right_child) {
                        return reject("XModel occurrence has no verified value for a native binding");
                    }
                    pending.emplace_back(*left_child, *right_child);
                }
                if (!std::ranges::equal(left_bytes.subspan(start), right_bytes.subspan(start))) {
                    return reject("XModel occurrences have different native object fields");
                }
            }
            return true;
        }
        /** @brief 核验被选来源；选择约束随引用交给消费者，不附到独立依赖源。
         * @param[out] selection_inputs 成功引用的拥有型选择租约；无目标或未建立来源策略时为空。
         * @note 消费者必须在绑定或其准备缓存发布前纳入该租约；本函数仍核验依赖源本身。
         */
        bool resolve(std::uint32_t kind,
            std::uint64_t key,
            const LoadedZone &origin,
            std::shared_ptr<const PackageGraph> &graph,
            std::optional<zone::View> &output,
            asset::AssetRef &reference,
            std::shared_ptr<const asset::ISourceLease> &selection_inputs,
            diagnostics::Failure &failure,
            bool material_image = false,
            PackageGraph::NameReference use = PackageGraph::NameReference::regular,
            PackageGraph::ReferenceBatch *batch = nullptr) {
            QCODEX_MEASURE_SCOPE(Ff25::ResolvePackageDependency);
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (!references) {
                failure = {"dependency_index_pending", "FastFile asset dependency requires a frozen catalog view"};
                return false;
            }
            const auto type = std::ranges::find(zone::native_types, kind, &zone::NativeType::kind);
            if (type == std::end(zone::native_types)) {
                failure = {"semantic_unknown", "FastFile asset reference has no declared native type"};
                return false;
            }
            const auto raw_key = std::format("{:016x}", key);
            const auto native_key = "0x" + raw_key;
            const auto origin_path = io::path_key(origin.source.path);
            catalog::CatalogQuery query;
            query.type_ids = {std::format("native:25:{:08x}", type->hash)};
            query.source_directory = origin.source.path.parent_path();
            query.name_key = catalog::NameKeyFilter{"asset", raw_key, 63};
            query.native_key = native_key;
            query.limit = 500;
            query.references_only = true;
            const bool map_catalog = dependency_selection == PackageRequest::DependencySelection::map_catalog;
            const bool model_value = dependency_selection != PackageRequest::DependencySelection::unique &&
                (use == PackageGraph::NameReference::verified_miss || use == PackageGraph::NameReference::model_input);
            // 独立粒子没有地图上下文。地图的跨包模型及其子依赖沿用同一根的请求范围。
            const bool scoped = !map_catalog || (model_value && map_root.has_value());
            const auto &root = map_catalog && scoped ? *map_root : origin.source;
            const auto &region = map_catalog && scoped ? map_region : origin.region;
            const auto origin_identity = scoped ? source_key(root.path, root.input_sha256, region) : std::string{};
            const CatalogCandidates::Key catalog_key{io::path_key(query.source_directory), kind, key};
            const bool preparing = batch && batch->phase != PackageGraph::ReferenceBatch::Phase::consume;
            if (preparing) {
                // 前看仅使用已建立的地图范围，不能提前展开请求、改变来源资格或失败次序。
                const auto known = visibility.find(origin_identity);
                if (!map_catalog || known == visibility.end() || known->second->proof_origin ||
                    batch->expected.size() >= 128) {
                    return true;
                }
                if (batch->phase == PackageGraph::ReferenceBatch::Phase::collect) {
                    batch->pending.push_back({&origin, kind, key, use});
                    return true;
                }
                // 窗口截断的尾部留给正式读取，不把半组或超出窗口的行保存在预读批次。
                if (!batch->pages.contains(catalog_key)) {
                    return true;
                }
            }
            const auto candidate_identity = [&] {
                return sample_identity(std::format("{}:{}:{}:{}",
                    candidates_index->revision,
                    std::filesystem::hash_value(std::get<0>(catalog_key)),
                    kind,
                    key));
            };
            std::shared_ptr<const CatalogCandidates::Rows> hit;
            if (batch) {
                if (const auto cached = batch->pages.find(catalog_key); cached != batch->pages.end()) {
                    hit = cached->second;
                }
            }
            const bool window_hit = bool(hit);
            if (!hit) {
                hit = candidates_index->find(catalog_key);
            }
            catalog::CatalogPage first_page;
            auto next_page = [&](catalog::CatalogPage &page) {
                QCODEX_MEASURE_COUNT(Ff25::DependencyCatalogQueries, 1);
                ++query_pages;
                return references->query(page, failure, query);
            };
            if (!hit && !next_page(first_page)) {
                return false;
            }
            const bool registered_model = !map_catalog && use == PackageGraph::NameReference::operator_model && kind == 8u;
            std::filesystem::path target_path;
            if (dependency_selection == PackageRequest::DependencySelection::assembly) {
                const auto count = hit ? hit->size() : first_page.entries.size();
                if (count && (registered_model || (count == 1 && !first_page.next_cursor))) {
                    target_path =
                        io::path_key(hit ? hit->front().source_path : first_page.entries.front().ref.source_path);
                    // 同一文件内还有其他嵌入区或本地发生项时，不能按路径证明首个外部项。
                    if (target_path == origin_path) {
                        target_path.clear();
                    }
                }
            }
            auto visible = visibility.find(origin_identity);
            const bool partial = visible != visibility.end() && visible->second->proof_origin.has_value();
            if (visible == visibility.end() || (partial && visible->second->proof_target != target_path)) {
                const bool full_map = map_catalog && scoped && !partial && target_path.empty();
                if (full_map) {
                    const auto rejected = rejected_layouts.find(origin_identity);
                    if (rejected != rejected_layouts.end()) {
                        if (!rejected->second.inputs->verify(failure)) {
                            return false;
                        }
                        if (cancel.stop_requested()) {
                            failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        QCODEX_MEASURE_COUNT(Ff25::VisibilityLayoutReused, 1);
                        failure = rejected->second.issue;
                        return false;
                    }
                }
                SourceVisibility prepared;
                std::shared_ptr<const asset::ISourceLease> rejected_inputs;
                if (scoped &&
                    !source_visibility(game,
                        loader,
                        *references,
                        partial ? *visible->second->proof_origin : root,
                        partial ? std::nullopt : region,
                        prepared,
                        failure,
                        cancel,
                        read_progress,
                        target_path,
                        rejected_inputs)) {
                    if (full_map && rejected_inputs && !cancel.stop_requested()) {
                        rejected_layouts.emplace(origin_identity, LayoutRejection{std::move(rejected_inputs), failure});
                    }
                    return false;
                }
                visible = visibility
                              .insert_or_assign(
                                  origin_identity, std::make_shared<const SourceVisibility>(std::move(prepared)))
                              .first;
            }
            const auto source_scope = visible->second;
            if (dependency_selection == PackageRequest::DependencySelection::assembly && source_scope->established) {
                auto &dependencies = selection_dependencies[{kind, key}];
                if (source_scope->map_owner) {
                    dependencies.push_back(*source_scope->map_owner);
                }
                dependencies.insert(
                    dependencies.end(), source_scope->declarations.begin(), source_scope->declarations.end());
            }
            bool selected_ready = false;
            std::optional<asset::AssetRef> selected;
            std::vector<asset::AssetRef> candidates;
            const bool first_material = !model_value && material_dependency(kind, material_image);
            const bool compare_color_grades = kind == 44 && source_scope->established;
            const bool compare_preview_inputs =
                source_scope->established && dependency_selection == PackageRequest::DependencySelection::equal_values;
            const bool compare_images =
                kind == zone::image_kind && (model_value || (compare_preview_inputs && !material_image));
            const bool compare_surfaces = (compare_preview_inputs || model_value) && kind == 7u;
            const bool compare_models = (model_value && (kind == 8u || kind == 10u || kind == 13u || kind == 115u)) ||
                registered_model;
            const bool compare_values = compare_color_grades || compare_images || compare_surfaces || compare_models;
            std::set<std::pair<std::filesystem::path, std::uint64_t>> declared, indexed;
            for (const auto &match : source_scope->declared(type->hash, key)) {
                declared.emplace(source_scope->directory_paths[match.source], match.ordinal);
            }
            const auto consider = [&](const asset::AssetRef &entry) {
                if (selected_ready) {
                    return true;
                }
                const auto entry_path = io::path_key(entry.source_path);
                if ((source_scope->established && !source_scope->permitted_paths.contains(entry_path)) ||
                    entry.native_key != native_key) {
                    return true;
                }
                catalog_detail::Occurrence candidate;
                if (!catalog_detail::occurrence(entry, candidate, failure)) {
                    return false;
                }
                if (entry_path == origin_path && candidate.region == origin.region) {
                    return true;
                }
                if (source_scope->established) {
                    const auto identity = std::pair{entry_path, candidate.ordinal};
                    if (!declared.contains(identity)) {
                        failure = {"source_changed", "Frozen dependency differs from its native request directory"};
                        return false;
                    }
                    indexed.insert(identity);
                }
                // 子系统必须有唯一的实际外部发生项。粒子键相同不能证明组件及其依赖相同。
                if (map_catalog && kind != 58u && !model_value && use != PackageGraph::NameReference::verified_miss) {
                    // 同键可在多个 FF 重复打包。优先复用已物化的记录，否则按冻结目录顺序取首项。
                    const auto identity = source_key(entry.source_path, entry.source_revision, candidate.region);
                    const auto found = sources.find(identity);
                    if (found != sources.end()) {
                        const auto &records = found->second->zones().front().session->records();
                        if (candidate.ordinal < records.size() && records[candidate.ordinal].header &&
                            !records[candidate.ordinal].diagnostic) {
                            selected = entry;
                            selected_ready = true;
                            return true;
                        }
                    }
                    if (!selected) {
                        selected = entry;
                    }
                    return true;
                }
                if (selected && *selected != entry && !first_material && !compare_values) {
                    const auto describe = [](const asset::AssetRef &ref) {
                        return std::format("{} (source={}, path={}, object={}, ordinal={})",
                            ref.asset_id,
                            ref.source_id,
                            io::path_scope(ref.source_path),
                            ref.object_key.value_or("<none>"),
                            ref.ordinal);
                    };
                    failure = {"ambiguous_dependency",
                        std::format(
                            "FastFile type {:08x} key {:016x} has conflicting frozen occurrences: {}; {}. Source policy {} for origin {} does not establish a canonical winner",
                            type->hash,
                            key,
                            describe(*selected),
                            describe(entry),
                            source_scope->established ? source_scope->policy : "unavailable",
                            io::path_scope(origin.source.path))};
                    return false;
                }
                if (!selected) {
                    selected = entry;
                }
                if (std::ranges::find(candidates, entry) == candidates.end()) {
                    candidates.push_back(entry);
                }
                return true;
            };
            if (hit) {
                if (window_hit) {
                    QCODEX_MEASURE_COUNT(Ff25::WindowCandidateHits, 1);
                } else {
                    QCODEX_MEASURE_QUEUE(Ff25::CandidateHit, candidate_identity());
                    QCODEX_MEASURE_COUNT(Ff25::DependencyCatalogQueryHits, 1);
                    ++query_hits;
                }
                for (const auto &entry : *hit) {
                    if (!consider(entry)) {
                        return false;
                    }
                }
                if (cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
            } else {
                // 固定成本上限只约束复用，不影响当前目录读取与来源选择。
                QCODEX_MEASURE_QUEUE(Ff25::CandidateMiss, candidate_identity());
                bool retain = true;
                std::vector<asset::AssetRef> matches;
                do {
                    catalog::CatalogPage page;
                    if (!query.cursor) {
                        page = std::move(first_page);
                    } else if (!next_page(page)) {
                        return false;
                    }
                    for (auto &entry : page.entries) {
                        if (!consider(entry.ref)) {
                            return false;
                        }
                        if (retain && matches.size() < CatalogCandidates::limit / CatalogCandidates::entry_cost) {
                            matches.push_back(std::move(entry.ref));
                        } else {
                            retain = false;
                        }
                    }
                    query.cursor = std::move(page.next_cursor);
                    if (cancel.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                } while (query.cursor);
                if (retain) {
                    QCODEX_MEASURE_QUEUE(Ff25::CandidateRows, matches.size());
                    // 当前窗口直接借用本次完整结果。共享缓存可拒收或淘汰，不应触发窗口内重复选页。
                    hit = std::make_shared<const CatalogCandidates::Rows>(std::move(matches));
                    candidates_index->retain(catalog_key, hit);
                } else {
                    QCODEX_MEASURE_COUNT(Ff25::CandidateOversize, 1);
                }
            }
            if (preparing) {
                if (selected && batch->expected.size() < 128) {
                    batch->expected.push_back(*selected);
                }
                return true;
            }
            if (source_scope->established && (!first_material || !selected)) {
                for (const auto &identity : declared) {
                    if (identity.first == origin_path) {
                        continue;
                    }
                    if (!indexed.contains(identity)) {
                        QCODEX_MEASURE_QUEUE(Ff25::DirectoryMissingDeclaration, kind);
                        failure = {"dependency_index_incomplete",
                            std::format(
                                "Native request source {} ordinal {} declares type {:08x} key {:016x} absent from the frozen catalog",
                                io::path_scope(identity.first),
                                identity.second,
                                type->hash,
                                key)};
                        return false;
                    }
                }
            }
            if (!selected) {
                // 成功的精确引用不需要整个安装的统计；只有判定缺失原因时读取一次冻结目录状态。
                if (!directory_status) {
                    query.include_summary = true;
                    query.count_only = true;
                    query.cursor.reset();
                    catalog::CatalogPage summary;
                    QCODEX_MEASURE_COUNT(Ff25::DependencyCatalogQueries, 1);
                    if (!references->query(summary, failure, query)) {
                        return false;
                    }
                    directory_status = std::move(summary.status);
                }
                const auto &status = *directory_status;
                const auto missing = std::format(
                    "No real FastFile definition for type {:08x} key {:016x} was found in frozen directory {}",
                    type->hash,
                    key,
                    io::path_scope(origin.source.path.parent_path()));
                if (!status.generation) {
                    failure = {"dependency_index_pending", missing + "; identity index is not ready"};
                } else if (status.freshness == "changed") {
                    failure = {"dependency_index_stale", missing + "; identity index requires refresh"};
                } else if (!status.complete || status.source_errors || status.identity_pending_sources) {
                    QCODEX_MEASURE_QUEUE(Ff25::DirectoryUnselectedKind, kind);
                    QCODEX_MEASURE_QUEUE(Ff25::DirectoryIncomplete, !status.complete);
                    QCODEX_MEASURE_QUEUE(Ff25::DirectoryErrors, status.source_errors);
                    QCODEX_MEASURE_QUEUE(Ff25::DirectoryPending, status.identity_pending_sources);
                    QCODEX_MEASURE_QUEUE(Ff25::DirectoryScoped, source_scope->established);
                    failure = {"dependency_index_incomplete",
                        missing +
                            std::format(
                                "; catalog complete={}, full_scan={}, failed_sources={}, pending_identity_sources={}; the required source occurrence is not established",
                                status.complete,
                                status.full_scan,
                                status.source_errors,
                                status.identity_pending_sources)};
                } else {
                    output.reset();
                    selection_inputs.reset();
                    return true;
                }
                return false;
            }
            const auto load_candidate =
                [&](const asset::AssetRef &candidate, std::shared_ptr<const PackageGraph> &loaded, zone::View &target) {
                if (batch && std::ranges::find(batch->expected, candidate) != batch->expected.end()) {
                    QCODEX_MEASURE_QUEUE(Ff25::BatchHit, 1);
                } else {
                    asset::AssetRef current;
                    if (!references->reference(candidate.asset_id, current, failure)) {
                        return false;
                    }
                    if (current != candidate) {
                        failure = {"source_changed", "FastFile dependency occurrence changed during selection"};
                        return false;
                    }
                }
                catalog_detail::Occurrence occurrence;
                if (!catalog_detail::occurrence(candidate, occurrence, failure)) {
                    return false;
                }
                if (!resolving.insert(candidate.asset_id).second) {
                    failure = {"cyclic_dependency", "FastFile structure headers form a cyclic dependency"};
                    return false;
                }
                struct Resolution final {
                    std::set<std::string> &active;
                    std::string asset;
                    ~Resolution() {
                        active.erase(asset);
                    }
                } resolution{resolving, candidate.asset_id};
                const auto identity = source_key(candidate.source_path, candidate.source_revision, occurrence.region);
                if (source_scope->established) {
                    // 此完整发生项刚通过闭包实际 metadata 的 path/ordinal 核验；在打开依赖前传递同一场景，
                    // 因为结构读取中的下一次引用可能同步发生，不能等 graph 发布后才补来源资格。
                    auto inherited = visibility.find(identity);
                    if (inherited == visibility.end()) {
                        visibility.emplace(identity, source_scope);
                    } else if (!inherited->second->established) {
                        inherited->second = source_scope;
                        visibility_upgraded = true;
                    } else if (inherited->second->policy != source_scope->policy ||
                        inherited->second->map_owner != source_scope->map_owner) {
                        failure = {"dependency_visibility_unavailable",
                            "FastFile dependency belongs to different established scene request contexts"};
                        return false;
                    }
                }
                const auto found = sources.find(identity);
                const auto saved = found != sources.end() ? found->second : nullptr;
                if (saved && occurrence.ordinal < saved->zones()[0].session->records().size() &&
                    saved->zones()[0].session->records()[occurrence.ordinal].header) {
                    loaded = saved;
                } else {
                    zone::Scope scope{.mode = zone::Scope::Mode::through,
                        .type_hash = occurrence.type,
                        .capture = capture,
                        .ordinal = static_cast<std::size_t>(occurrence.ordinal),
                        .isolate_failures = true};
                    if (!owner->open(candidate.source_path, scope, true, loaded, failure, {}, occurrence.region)) {
                        return false;
                    }
                }
                const auto &source = loaded->zones()[0];
                if (source.source.identity != candidate.identity ||
                    source.source.adapter_revision != candidate.adapter_revision ||
                    source.source.reader_revision != candidate.reader_revision ||
                    source.source.input_sha256 != candidate.source_revision ||
                    (candidate.source_observation && source.source.observation_key != candidate.source_observation)) {
                    failure = {"source_changed",
                        std::format(
                            "FastFile dependency source {} differs from its frozen reference (type {:08x}, ordinal {})",
                            io::path_scope(candidate.source_path),
                            occurrence.type,
                            occurrence.ordinal)};
                    return false;
                }
                const auto &records = source.session->records();
                if (occurrence.ordinal >= records.size()) {
                    failure = {"source_changed", "FastFile dependency ordinal is absent"};
                    return false;
                }
                const auto &record = records[occurrence.ordinal];
                if (record.diagnostic) {
                    failure = {record.diagnostic->code, record.diagnostic->message};
                    return false;
                }
                if (record.type_hash != occurrence.type || record.kind != kind || record.name_key != key ||
                    !record.header) {
                    failure = {
                        "source_changed", "FastFile dependency native identity differs from its frozen reference"};
                    return false;
                }
                target = *record.header;
                if (first_material) {
                    bool visible;
                    localization::Text reason;
                    if (!source.session->registry_visible(target, visible, reason, failure)) {
                        return false;
                    }
                    if (!visible || source.session->storage().default_clones.contains(target)) {
                        failure = {"dependency_unresolved", visible ? "FastFile material definition is a default clone"
                                                                     : std::move(reason)};
                        return false;
                    }
                }
                if (compare_values && candidates.size() > 1) {
                    if (source.session->storage().default_clones.contains(target)) {
                        failure = {"ambiguous_dependency", "FastFile occurrence is an unresolved default clone"};
                        return false;
                    }
                    std::optional<zone::View> registered;
                    if (!source.session->assets_by_identity(kind, key, registered, failure, {}, true)) {
                        return false;
                    }
                    if (!registered) {
                        failure = {"ambiguous_dependency", "FastFile occurrence has no unique registered header"};
                        return false;
                    }
                    zone::View actual, expected;
                    if (!loaded->registered_target(target, actual, failure) ||
                        !loaded->registered_target(*registered, expected, failure)) {
                        return false;
                    }
                    if (actual != expected) {
                        failure = {
                            "ambiguous_dependency", "FastFile occurrence differs from its owning registered header"};
                        return false;
                    }
                }
                if (!loaded->verify(failure)) {
                    return false;
                }
                return true;
            };
            // 名称注册命中已有条目即取其头。离线没有运行时区包驻留顺序，使用冻结目录的首个可见项。
            // 仍核验所属包注册头，记录全部候选以跟踪失效；不要求其他发生项内容等价。
            zone::View selected_header;
            std::shared_ptr<const PackageGraph> selected_graph;
            if (!load_candidate(*selected, selected_graph, selected_header)) {
                return false;
            }
            if (compare_values && candidates.size() > 1) {
                const auto group_key = std::format("value/{}/{}", kind, native_key);
                if (!resolving.insert(group_key).second) {
                    failure = {"ambiguous_dependency", "Circular external model dependency"};
                    return false;
                }
                struct Comparison {
                    std::set<std::string> &active;
                    const std::string &key;
                    ~Comparison() {
                        active.erase(key);
                    }
                } comparison{resolving, group_key};
                std::vector<std::shared_ptr<const PackageGraph>> compared{selected_graph};
                for (std::size_t index = 1; !registered_model && index < candidates.size(); ++index) {
                    std::shared_ptr<const PackageGraph> other;
                    zone::View other_header;
                    if (!load_candidate(candidates[index], other, other_header)) {
                        return false;
                    }
                    bool equal;
                    if (compare_images) {
                        equal = equal_images(*selected_graph, selected_header, *other, other_header, failure);
                    } else if (compare_surfaces) {
                        equal = equal_surface_sets(*selected_graph, selected_header, *other, other_header, failure);
                    } else if (compare_models) {
                        equal = equal_model_inputs(
                            *selected_graph, selected_header, *other, other_header, failure, model_value);
                    } else {
                        equal = equal_resident_color_grades(
                            *selected_graph, selected_header, *other, other_header, failure);
                    }
                    if (!equal) {
                        if (failure.code != "cancelled" && failure.code != "source_changed") {
                            failure = {"ambiguous_dependency",
                                localization::Text(std::format(
                                    "FastFile kind{} key {:016x} has {} admitted frozen occurrences whose complete values cannot be equated: {}: ",
                                    kind,
                                    key,
                                    candidates.size(),
                                    failure.code)) +
                                    failure.message};
                        }
                        return false;
                    }
                    compared.push_back(std::move(other));
                }
                auto group = std::make_shared<PackageInputs>();
                group->occurrences = candidates;
                group->append(source_scope->lease);
                // 选择完成后复制当前输入值；后续导入可追加 live graph，不能反向捕获它。
                for (const auto &candidate_graph : compared) {
                    auto snapshot = std::make_shared<const PackageInputs>(*candidate_graph->inputs);
                    const auto snapshot_cost = sizeof(PackageInputs) +
                        snapshot->leases.capacity() * sizeof(decltype(snapshot->leases)::value_type) +
                        snapshot->occurrences.capacity() * (sizeof(asset::AssetRef) + 2048);
                    if (!candidate_graph->cpu->manage(snapshot, snapshot_cost, failure)) {
                        return false;
                    }
                    group->append(snapshot);
                }
                if (cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (!group->verify(failure)) {
                    return false;
                }
                const auto cost = sizeof(PackageInputs) +
                    group->leases.capacity() * sizeof(decltype(group->leases)::value_type) +
                    group->occurrences.capacity() * (sizeof(asset::AssetRef) + 2048);
                if (!selected_graph->cpu->manage(group, cost, failure)) {
                    return false;
                }
                graph = std::move(selected_graph);
                output = selected_header;
                reference = *selected;
                selection_inputs = std::move(group);
                return true;
            }
            graph = std::move(selected_graph);
            output = selected_header;
            reference = *selected;
            if (!graph->verify(failure)) {
                return false;
            }
            selection_inputs = source_scope->established ? source_scope->lease : nullptr;
            return true;
        }
    };
    namespace {
        struct StructureDependency {
            std::uint32_t kind;
            std::uint64_t key;
            asset::AssetRef reference;
            zone::View header;
            std::shared_ptr<const PackageGraph> graph;
            /// @brief 该引用选择所需的输入，随消费头字段的图保留并在其发布前核验。
            std::shared_ptr<const asset::ISourceLease> selection_inputs;
        };
        struct StructureDependencies {
            std::vector<StructureDependency> resolved;
            bool consulted = false;
        };
        zone::AssetHeaderReader structure_headers(std::shared_ptr<PackageRequestState> request,
            LoadedZone origin,
            StructureDependencies &dependencies) {
            if (!request) {
                return {};
            }
            return [request = std::move(request), origin = std::move(origin), &dependencies](std::uint32_t kind,
                       std::uint64_t key,
                       zone::AssetHeader &output,
                       diagnostics::Failure &failure) -> bool {
                dependencies.consulted = true;
                std::shared_ptr<const PackageGraph> dependency;
                std::optional<zone::View> target;
                asset::AssetRef reference;
                std::shared_ptr<const asset::ISourceLease> selection_inputs;
                if (!request->resolve(kind, key, origin, dependency, target, reference, selection_inputs, failure)) {
                    return false;
                }
                if (!target) {
                    output = {};
                    return true;
                }
                if (!dependency->bytes(*target, output.bytes, failure) ||
                    !(output.layouts = dependency->model_layouts(*target, failure))) {
                    return false;
                }
                dependencies.resolved.push_back(
                    {kind, key, std::move(reference), *target, std::move(dependency), std::move(selection_inputs)});
                return true;
            };
        }
    }
    PackageRequest::PackageRequest(const PackageLoader &loader,
        const source::SourceContext &game,
        const catalog::IReferences *references,
        std::stop_token cancel,
        asset::GeometryReadProgressSink read_progress,
        DependencySelection dependency_selection)
        : state(std::make_shared<PackageRequestState>(loader,
              game,
              references,
              cancel,
              this,
              std::move(read_progress),
              dependency_selection)) {}
    bool PackageGraph::use_map_candidates(
        std::shared_ptr<CatalogCandidates> &index, diagnostics::Failure &failure) const {
        const auto state = request.lock();
        if (!state || !state->references ||
            state->dependency_selection != PackageRequest::DependencySelection::map_catalog) {
            return true;
        }
        if (!state->reference_revision) {
            std::string revision;
            if (!state->references->reference_revision(revision, failure)) {
                return false;
            }
            state->reference_revision = std::move(revision);
        }
        if (state->reference_revision->empty()) {
            return true;
        }
        if (!index || index->revision != *state->reference_revision) {
            index = std::make_shared<CatalogCandidates>();
            index->revision = *state->reference_revision;
        }
        state->candidates_index = index;
        return true;
    }

    void PackageRequest::report_queries(std::uint32_t &pages, std::uint32_t &hits) const {
        pages = state->query_pages;
        hits = state->query_hits;
    }

    std::function<void(asset::SourceReceipt &)> PackageGraph::model_read_checkpoint() const {
        const auto active = request.lock();
        if (!active) {
            return {};
        }
        // 仅保留进入读取阶段之前的借用。阶段输出必须已转为拥有型数据。
        return [this,
                   active,
                   sources = active->sources,
                   resolutions = resolved_assets,
                   zones = loaded_zones.size(),
                   chains = dependency_chains.size(),
                   bytes = dependency_metadata.bytes()](asset::SourceReceipt &receipt) mutable {
            if (loaded_zones.size() == zones && active->sources.size() == sources.size()) {
                return;
            }
            QCODEX_MEASURE_SCOPE(Ff25::RetireModelReads);
            QCODEX_MEASURE_QUEUE(Ff25::RetiredZones, loaded_zones.size() - zones);
            for (auto i = zones; i < loaded_zones.size(); ++i) {
                const auto &parts = loaded_zones[i].source.components;
                receipt.components.insert(receipt.components.end(), parts.begin(), parts.end());
            }
            resolved_assets = std::move(resolutions);
            dependency_chains.resize(chains);
            loaded_zones.resize(zones);
            active->sources = std::move(sources);
            if (dependency_metadata.bytes() > bytes) {
                dependency_metadata.observe(bytes, true);
                dependency_metadata.shrink(bytes);
            }
            active->loader.preparations->release_under_pressure();
            measure_owners();
        };
    }

    void PackageGraph::measure_owners() const {
        if (!measurement::detail::recording.load(std::memory_order_relaxed)) {
            return;
        }
        std::unordered_set<const zone::Session *> sessions;
        std::unordered_set<const SparseBody *> bodies;
        std::uint64_t arena = 0, sparse = 0, cost = 0;
        const auto collect = [&](const PackageGraph &graph) {
            for (const auto &loaded : graph.zones()) {
                const auto *session = loaded.session.get();
                if (!sessions.insert(session).second) {
                    continue;
                }
                arena += session->allocated_bytes();
                cost += session_cost(*session);
                if (const auto *body = session->sparse_body(); body && bodies.insert(body).second) {
                    sparse += body->retained_bytes();
                }
            }
        };
        collect(*this);
        QCODEX_MEASURE_QUEUE(Ff25::RootSessions, sessions.size());
        QCODEX_MEASURE_QUEUE(Ff25::RootSessionCost, cost);
        QCODEX_MEASURE_QUEUE(Ff25::RootResolutions, resolved_assets.size());
        if (const auto active = request.lock()) {
            for (const auto &[_, graph] : active->sources) {
                collect(*graph);
            }
            QCODEX_MEASURE_QUEUE(Ff25::RequestReadGraphs, active->sources.size());
        }
        QCODEX_MEASURE_QUEUE(Ff25::ReadSessions, sessions.size());
        QCODEX_MEASURE_QUEUE(Ff25::ReadArenaBytes, arena);
        QCODEX_MEASURE_QUEUE(Ff25::ReadSparseBytes, sparse);
        QCODEX_MEASURE_QUEUE(Ff25::ReadSessionCost, cost);
    }

    void PackageRequest::release_read_graphs() noexcept {
        QCODEX_MEASURE_SCOPE(Ff25::ReleaseReadGraphs);
        QCODEX_MEASURE_COUNT(Ff25::ReleasedRequestGraphs, state->sources.size());
        state->sources.clear();
        state->image_sources.clear();
    }
    bool PackageRequest::stable_dependency_resolution() const noexcept {
        return !state->visibility_upgraded && !state->capture;
    }
    PackageRequest::~PackageRequest() {
        QCODEX_MEASURE_SCOPE(Ff25::ReleasePackageRequest);
        state->loader.retire(std::move(state->sources));
        state->loader.retire(std::move(state->image_sources));
        state.reset();
    }
    PackageLoader::PackageLoader(std::shared_ptr<cache::ICache> cache,
        std::shared_ptr<const ModelLayouts> layouts,
        database::AssetRepository *request_cache)
        : source_inputs(cache), model_layouts(std::move(layouts)), cache(std::move(cache)),
          request_cache(request_cache) {
        if (!this->cache) {
            diagnostics::fatal("Package cache is required");
        }
        preparations = std::make_shared<NativePreparations>(this->cache->budget());
    }
    std::shared_ptr<const ModelLayouts> PackageLoader::model_configuration(
        const source::SourceContext &installation) const {
        if (auto selected = std::dynamic_pointer_cast<const ModelLayouts>(installation.format_layout)) {
            return selected;
        }
        return model_layouts;
    }
    /** @brief 用准备退役的不同会话及 BODY 实际成本估计后台释放期间的重叠占用。
     * @note 共享活跃读取仍可持有这些拥有者；估计只选择释放时机，不确认可回收字节数。
     */
    static bool should_release_read_graphs_now(const std::map<std::string, std::shared_ptr<const PackageGraph>> &graphs) {
        memory::SystemHeadroom headroom;
        if (!memory::system_headroom(headroom)) {
            return false;
        }
        auto remaining = std::min(headroom.commit, headroom.physical);
        std::unordered_set<const zone::Session *> sessions;
        std::unordered_set<const SparseBody *> bodies;
        for (const auto &[_, graph] : graphs) {
            for (const auto &zone : graph->zones()) {
                const auto *session = zone.session.get();
                if (!sessions.insert(session).second) {
                    continue;
                }
                auto bytes = session_cost(*session);
                const auto *body = session->sparse_body();
                if (body && bodies.insert(body).second) {
                    bytes += body->retained_bytes();
                }
                if (bytes > remaining) {
                    return true;
                }
                remaining -= bytes;
            }
        }
        return false;
    }

    void PackageLoader::retire(std::map<std::string, std::shared_ptr<const PackageGraph>> graphs) const noexcept try {
        if (graphs.empty()) {
            return;
        }
        if (should_release_read_graphs_now(graphs)) {
            QCODEX_MEASURE_SCOPE(Ff25::ReleasePackagesUnderPressure);
            QCODEX_MEASURE_COUNT(Ff25::PressureRetiredRequestGraphs, graphs.size());
            graphs.clear();
            preparations->release_under_pressure();
            return;
        }
        std::vector<std::shared_ptr<const void>> values;
        values.reserve(graphs.size());
        for (auto &[_, graph] : graphs) {
            values.push_back(std::move(graph));
        }
        preparations->retire(std::move(values));
    } catch (const std::bad_alloc &) {
        // 资源不足时让局部拥有者同步释放，析构不传播队列分配失败。
    } catch (const std::system_error &) {
        // 无法创建释放线程时沿用同步销毁；调用方借用仍在本线程结清。
    }
    void PackageRequest::set_map_root(const LoadedZone &root) {
        state->map_root = root.source;
        state->map_region = root.region;
    }
    bool PackageRequest::open(const std::filesystem::path &path,
        zone::Scope scope,
        bool dependencies,
        std::shared_ptr<const PackageGraph> &output,
        diagnostics::Failure &failure,
        const asset::SourceProgressSink &progress,
        std::optional<EmbeddedRegion> region,
        PackageReuse *reuse,
        std::vector<asset::SourceReceipt> *observed) {
        return state->loader.read(state->game,
            path,
            scope,
            dependencies,
            output,
            failure,
            state->cancel,
            progress,
            region,
            reuse,
            observed,
            this);
    }
    bool PackageRequest::open_image_records(const asset::AssetRef &ref,
        std::size_t ordinal,
        std::optional<EmbeddedRegion> region,
        std::shared_ptr<const PackageGraph> &output,
        diagnostics::Failure &failure) {
        QCODEX_MEASURE_SCOPE(Ff25::OpenEnvironmentImageRecords);
        if (state->cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        auto identity = source_key(ref.source_path, ref.source_revision, region);
        if (stable_dependency_resolution()) {
            const auto found = state->image_sources.find(identity);
            if (found != state->image_sources.end()) {
                if (!found->second->verify(failure)) {
                    return false;
                }
                state->sources.insert_or_assign(identity, found->second);
                QCODEX_MEASURE_COUNT(Ff25::EnvironmentImagePrefixHits, 1);
                output = found->second;
                return true;
            }
        }
        const zone::Scope scope{.mode = zone::Scope::Mode::available,
            .type_hash = 0xb35135fa,
            .ordinal = ordinal,
            .isolate_failures = true};
        std::shared_ptr<const PackageGraph> graph;
        if (!state->loader.read(state->game,
                ref.source_path,
                scope,
                true,
                graph,
                failure,
                state->cancel,
                {},
                region,
                nullptr,
                nullptr,
                this,
                state->dependency_selection == DependencySelection::map_catalog && stable_dependency_resolution())) {
            return false;
        }
        if (graph->zones().front().source.input_sha256 != ref.source_revision) {
            failure = {"source_changed", "FF25 companion input changed after the catalog was frozen"};
            return false;
        }
        QCODEX_MEASURE_COUNT(Ff25::EnvironmentImagePrefixReads, 1);
        if (stable_dependency_resolution()) {
            state->image_sources.insert_or_assign(std::move(identity), graph);
        }
        output = std::move(graph);
        return true;
    }
    bool PackageRequest::bind(
        const PackageGraph &prepared, std::shared_ptr<const PackageGraph> &output, diagnostics::Failure &failure) {
        if (!prepared.verify(failure)) {
            return false;
        }
        std::vector<LoadedZone> providers(prepared.native_zones.begin() + 1, prepared.native_zones.end());
        auto graph = std::make_shared<PackageGraph>(
            prepared.native_zones.front(), std::move(providers), prepared.source_lease());
        graph->cpu = prepared.cpu;
        graph->structure_headers_consulted = prepared.structure_headers_consulted;
        graph->request = state;
        state->capture |= bool(prepared.native_zones.front().native_body);
        if (!graph->append(prepared, failure) ||
            !graph->cpu->manage(graph, sizeof(PackageGraph) + graph->zones().size() * sizeof(LoadedZone), failure)) {
            return false;
        }
        output = std::move(graph);
        return true;
    }
    bool PackageGraph::script_string(
        const LoadedZone &origin, std::uint64_t identity, std::string &output, diagnostics::Failure &failure) const {
        const auto active = request.lock();
        if (!active) {
            failure = {"dependency_index_pending", "Script string resolution requires its active read session"};
            return false;
        }
        const auto source = source_key(origin.source.path, origin.source.input_sha256, origin.region);
        auto found = active->script_texts.find(source);
        if (found == active->script_texts.end()) {
            std::vector<strings::Codec> codecs;
            if (!active->game.text_encoding.empty()) {
                strings::Codec selected;
                if (!strings::codec(active->game.text_encoding, selected, failure)) {
                    return false;
                }
                codecs.push_back(selected);
            } else {
                // 这些是已取得来源的数学规则候选。接受条件是字段的完整原生哈希，不能按 UTF-8 猜码域。
                codecs = {strings::Codec::r13_legacy,
                    strings::Codec::r13_a6,
                    strings::Codec::mp_46198,
                    strings::Codec::cod25_29648188};
            }
            std::map<std::uint64_t, std::string> texts;
            std::uint64_t cost = source.size() + 128;
            for (const auto view : origin.session->storage().script_strings) {
                if (active->cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                ByteSpan wire;
                if (!bytes(view, wire, failure)) {
                    return false;
                }
                if (wire.empty() || wire.back() != 0) {
                    failure = {"invalid_content", "Script string source has no physical terminator"};
                    return false;
                }
                for (const auto codec : codecs) {
                    std::string text;
                    diagnostics::Failure decoded_failure;
                    if (!strings::decode(wire.first(wire.size() - 1), text, decoded_failure, active->cancel, codec)) {
                        if (decoded_failure.kind == diagnostics::FailureKind::cancelled ||
                            !strings::isolatable_decode_error(decoded_failure.code)) {
                            failure = std::move(decoded_failure);
                            return false;
                        }
                        continue;
                    }
                    // StoreScriptString 的实际身份来源：XXH3，完整 64 位，seed 0x100000001b3。
                    const auto key = XXH3_64bits_withSeed(text.data(), text.size(), 0x100000001b3ull);
                    const auto [entry, inserted] = texts.try_emplace(key, std::move(text));
                    if (inserted) {
                        cost += entry->second.capacity() + 96;
                    } else if (entry->second != text) {
                        failure = {"ambiguous_script_string", "Complete script identity has conflicting decoded text"};
                        return false;
                    }
                    if (wire.front() < 0x80 || wire.front() >= 0xc0) {
                        break;
                    }
                }
            }
            if (!cpu->grow(active->script_text_memory, active->script_text_memory.bytes() + cost, failure)) {
                return false;
            }
            active->script_text_memory.observe(active->script_text_memory.bytes(), true);
            found = active->script_texts.emplace(source, std::move(texts)).first;
        }
        const auto text = found->second.find(identity);
        if (text == found->second.end()) {
            failure = {"script_string_missing",
                std::format("No decoded script string matches the declared full identity {:016x}", identity)};
            return false;
        }
        output = text->second;
        return true;
    }
    bool PackageGraph::character_model_text(
        const LoadedZone &origin, std::uint64_t identity, std::string &output, diagnostics::Failure &failure) const {
        const auto active = request.lock();
        if (!active) {
            failure = {"dependency_index_pending", "Character model names require an active read session"};
            return false;
        }
        const auto script_key = [](std::string_view text) -> std::uint64_t {
            return XXH3_64bits_withSeed(text.data(), text.size(), 0x100000001b3ull);
        };
        // 读取原生模型名字段，不使用面板名、词库标签或脚本哈希的截断值。
        const auto read_source = [&](const std::filesystem::path &path,
                                     const std::string &revision,
                                     const std::string &reader,
                                     const std::optional<EmbeddedRegion> &region) {
            const auto key = source_key(path, revision, region);
            auto found = active->model_texts.find(key);
            if (found == active->model_texts.end()) {
                std::shared_ptr<const RangedSource> source;
                ModelNames fields;
                if (!active->loader.inputs().range_source(
                        active->game, path, revision, source, failure, active->cancel, {}, region) ||
                    !active->loader.open_names(active->game, source, fields, failure, active->cancel)) {
                    return false;
                }
                if (fields.source.input_sha256 != revision || fields.source.reader_revision != reader ||
                    !fields.source.lease) {
                    failure = {"source_changed", "Character model name source changed"};
                    return false;
                }
                PackageRequestState::ModelTexts index;
                index.lease = fields.source.lease;
                std::uint64_t cost = key.size() + 128;
                for (auto &field : fields.names) {
                    if (active->cancel.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (field.name.empty() || name_exchange::asset_hash(field.name) != (field.key & zone::name_mask)) {
                        continue;
                    }
                    const auto hash = script_key(field.name);
                    const auto [entry, inserted] = index.values.try_emplace(hash, std::move(field.name));
                    if (inserted) {
                        cost += entry->second.capacity() + 96;
                    } else if (field.name != entry->second) {
                        failure = {"ambiguous_script_string", "Model names conflict for the same script identity"};
                        return false;
                    }
                }
                if (!cpu->grow(active->script_text_memory, active->script_text_memory.bytes() + cost, failure)) {
                    return false;
                }
                active->script_text_memory.observe(active->script_text_memory.bytes(), true);
                found = active->model_texts.emplace(key, std::move(index)).first;
            }
            const auto text = found->second.values.find(identity);
            if (text != found->second.values.end()) {
                if (!found->second.lease->verify(failure)) {
                    return false;
                }
                include_inputs(found->second.lease);
                output = text->second;
            }
            return true;
        };
        output.clear();
        // 首扫已发布的原生名称与冻结发生项关联，核验租约及目录，不再二次运行名称解析器。
        if (active->references) {
            const auto directory = origin.source.path.parent_path();
            std::vector<std::string> ids;
            const auto matches = [&](std::string_view name) {
                return script_key(name) == identity;
            };
            if (!active->references->match_direct_names(
                    directory, "native:25:ddc67364", script_key, identity, ids, failure)) {
                return false;
            }
            std::optional<asset::AssetRef> candidate;
            std::string expected;
            for (const auto &id : ids) {
                catalog::CatalogEntry entry;
                if (!active->references->asset(id, entry, failure)) {
                    return false;
                }
                if (entry.ref.type_id != "native:25:ddc67364" ||
                    io::path_key(entry.ref.source_path.parent_path()) != io::path_key(directory)) {
                    failure = {"source_changed", "Model name occurrence changed"};
                    return false;
                }
                for (const auto &evidence : entry.name_evidence) {
                    if (evidence.kind != asset::NameKind::direct || !matches(evidence.name) ||
                        entry.ref.native_key != std::format("0x{:016x}", name_exchange::asset_hash(evidence.name))) {
                        continue;
                    }
                    if (candidate && expected != evidence.name) {
                        failure = {"ambiguous_script_string", "Conflicting native model names"};
                        return false;
                    }
                    candidate = entry.ref;
                    expected = evidence.name;
                }
            }
            if (candidate) {
                catalog_detail::Occurrence occurrence;
                if (!catalog_detail::occurrence(*candidate, occurrence, failure)) {
                    return false;
                }
                const auto name_source =
                    source_key(candidate->source_path, candidate->source_revision, occurrence.region);
                auto &source = active->name_sources[name_source];
                if (!source &&
                    !active->loader.inputs().range_source(active->game,
                        candidate->source_path,
                        candidate->source_revision,
                        source,
                        failure,
                        active->cancel,
                        {},
                        occurrence.region)) {
                    return false;
                }
                const auto &receipt = source->input.receipt;
                const auto &assets = source->input.directory.assets;
                if (receipt.identity != candidate->identity || receipt.reader_revision != candidate->reader_revision ||
                    receipt.adapter_revision != candidate->adapter_revision ||
                    receipt.input_sha256 != candidate->source_revision ||
                    (candidate->source_observation && receipt.observation_key != candidate->source_observation) ||
                    occurrence.ordinal >= assets.size() || assets[occurrence.ordinal].type_hash != occurrence.type ||
                    assets[occurrence.ordinal].key != name_exchange::asset_hash(expected) || !receipt.lease) {
                    failure = {"source_changed", "Native model name differs from the indexed candidate"};
                    return false;
                }
                if (!receipt.lease->verify(failure)) {
                    return false;
                }
                include_inputs(receipt.lease);
                output = std::move(expected);
                QCODEX_MEASURE_COUNT(Ff25::IndexedModelText, 1);
                return true;
            }
        }
        if (!read_source(
                origin.source.path, origin.source.input_sha256, origin.source.reader_revision, origin.region)) {
            return false;
        }
        if (!output.empty()) {
            return true;
        }
        failure = {
            "script_string_missing", std::format("No script text or native model field matches {:016x}", identity)};
        return false;
    }
    const std::deque<LoadedZone> &PackageGraph::native_chain(zone::View view) const {
        if (std::ranges::any_of(native_zones, [&](const auto &loaded) {
            return loaded.session->owns(view);
        })) {
            return native_zones;
        }
        const auto found = std::ranges::find_if(dependency_chains, [&](const auto &chain) {
            return std::ranges::any_of(chain, [&](const auto &loaded) {
                return loaded.session->owns(view);
            });
        });
        return found == dependency_chains.end() ? native_zones : *found;
    }
    bool PackageGraph::append(const PackageGraph &dependency, diagnostics::Failure &failure) const {
        if (&dependency == this) {
            return true;
        }
        const auto estimate = dependency_metadata.bytes() + dependency.zones().size() * (sizeof(LoadedZone) * 2 + 2048);
        if (!cpu->grow(dependency_metadata, estimate, failure)) {
            return false;
        }
        dependency_metadata.observe(estimate, true);
        const auto add = [&](const std::deque<LoadedZone> &chain) {
            if (chain.empty() || std::ranges::any_of(loaded_zones, [&](const auto &loaded) {
                return loaded.session == chain.front().session;
            })) {
                return;
            }
            dependency_chains.push_back(chain);
            for (const auto &loaded : chain) {
                if (!std::ranges::any_of(loaded_zones, [&](const auto &present) {
                    return present.session == loaded.session;
                })) {
                    loaded_zones.push_back(loaded);
                    inputs->append(loaded.source.lease);
                }
            }
        };
        add(dependency.native_zones);
        for (const auto &chain : dependency.dependency_chains) {
            add(chain);
        }
        resolved_assets.insert(dependency.resolved_assets.begin(), dependency.resolved_assets.end());
        inputs->append(dependency.source_lease());
        return true;
    }
    PackageGraph::ReferenceBatch::ReferenceBatch(const PackageGraph &graph) : graph(graph) {}
    void PackageGraph::ReferenceBatch::finish() {
        const auto active = graph.request.lock();
        if (!active || !active->references || pending.empty()) {
            phase = Phase::consume;
            return;
        }

        // 同一窗口只前看同目录、同类型的唯一键。未完整返回的键继续走原来的单键分页。
        const auto kind = pending.front().kind;
        const auto directory = pending.front().origin->source.path.parent_path();
        const auto scope = io::path_key(directory);
        std::size_t rows = 0;
        std::vector<catalog::ReferenceKey> keys;
        for (const auto &item : pending) {
            if (item.kind != kind || item.origin->source.path.parent_path() != directory ||
                std::ranges::find(keys, item.key, &catalog::ReferenceKey::name) != keys.end()) {
                continue;
            }
            const CatalogCandidates::Key identity{scope, kind, item.key};
            if (auto cached = active->candidates_index->find(identity)) {
                if (rows + cached->size() <= 1024 && pages.emplace(identity, cached).second) {
                    rows += cached->size();
                }
                continue;
            }
            keys.push_back({item.key, std::format("0x{:016x}", item.key)});
            if (keys.size() == 128) {
                break;
            }
        }
        const auto type = std::ranges::find(zone::native_types, kind, &zone::NativeType::kind);
        std::vector<std::vector<asset::AssetRef>> window;
        diagnostics::Failure hint;
        if (type != std::end(zone::native_types) && !keys.empty() && rows < 1024 &&
            active->references->reference_window(directory,
                std::format("native:25:{:08x}", type->hash),
                "asset",
                keys,
                static_cast<std::uint32_t>(1024 - rows),
                window,
                hint)) {
            for (std::size_t i = 0; i < window.size(); ++i) {
                const CatalogCandidates::Key identity{scope, kind, keys[i].name};
                auto complete = std::make_shared<const CatalogCandidates::Rows>(std::move(window[i]));
                active->candidates_index->retain(identity, complete);
                pages.emplace(identity, complete);
                rows += complete->size();
            }
        }
        QCODEX_MEASURE_QUEUE(Ff25::ReferenceWindowRows, rows);
        QCODEX_MEASURE_QUEUE(Ff25::ReferenceWindowKeys, pages.size());
        phase = Phase::select;
        for (const auto &item : pending) {
            if (active->cancel.stop_requested()) {
                break;
            }
            std::optional<zone::View> ignored;
            graph.external_asset(item.kind, item.key, ignored, hint, item.origin, false, item.use, this);
        }
        phase = Phase::consume;
        pending.clear();
        if (expected.empty() || active->cancel.stop_requested()) {
            return;
        }
        diagnostics::Failure issue;
        if (!active->references->verify_references(expected, issue)) {
            // 只是预读。批量核验无证明时，实际读取仍按原顺序逐项核验并给出诊断。
            expected.clear();
        }
    }
    bool PackageGraph::external_asset(std::uint32_t kind,
        std::uint64_t key,
        std::optional<zone::View> &output,
        diagnostics::Failure &failure,
        const LoadedZone *origin,
        bool material_image,
        NameReference use,
        ReferenceBatch *batch) const {
        key &= zone::name_mask;
        const ResolutionKey identity{
            (origin ? origin->session : native_zones.front().session)->storage().owner, kind, key, use};
        if (const auto found = resolved_assets.find(identity); found != resolved_assets.end()) {
            output = found->second.target;
            return true;
        }
        const auto active = request.lock();
        if (!active) {
            failure = {"dependency_index_pending", "FastFile asset dependency has no active frozen catalog request"};
            return false;
        }
        std::shared_ptr<const PackageGraph> dependency;
        asset::AssetRef reference;
        std::shared_ptr<const asset::ISourceLease> selection_inputs;
        if (!active->resolve(kind,
                key,
                origin ? *origin : native_zones.front(),
                dependency,
                output,
                reference,
                selection_inputs,
                failure,
                material_image,
                use,
                batch)) {
            return false;
        }
        if (output) {
            if (!append(*dependency, failure)) {
                return false;
            }
            inputs->append(std::move(selection_inputs));
            resolved_assets.emplace(
                identity, ResolvedAsset{std::make_shared<const asset::AssetRef>(std::move(reference)), *output});
        }
        return true;
    }
    PackageGraph::PackageGraph(
        LoadedZone primary, std::vector<LoadedZone> providers, std::shared_ptr<const asset::ISourceLease> parent) {
        loaded_zones.push_back(std::move(primary));
        for (auto &provider : providers) {
            loaded_zones.push_back(std::move(provider));
        }
        native_zones = loaded_zones;
        auto guards = std::make_shared<PackageInputs>();
        guards->append(std::move(parent));
        for (const auto &zone : loaded_zones) {
            guards->append(zone.source.lease);
        }
        inputs = std::move(guards);
    }
    bool PackageGraph::verify(diagnostics::Failure &failure) const {
        QCODEX_MEASURE_SCOPE(Ff25::VerifyPackageInputs);
        QCODEX_MEASURE_QUEUE(Ff25::PackageInputCount, inputs->leases.size());
        return inputs->verify(failure);
    }
    bool PackageGraph::verify_partition(
        std::vector<std::shared_ptr<const asset::ISourceLease>> &visibility, diagnostics::Failure &failure) const {
        QCODEX_MEASURE_SCOPE(Ff25::VerifyPartitionGraph);
        std::unordered_set<const asset::ISourceLease *> verified;
        const auto prior = visibility.size();
        if (!inputs->verify_inputs(verified, failure, &visibility)) {
            visibility.resize(prior);
            return false;
        }
        QCODEX_MEASURE_QUEUE(Ff25::PartitionVerifiedInputs, verified.size());
        return true;
    }
    std::shared_ptr<const asset::ISourceLease> PackageGraph::freeze_inputs() const {
        return std::make_shared<const PackageInputs>(*inputs);
    }
    void PackageGraph::include_inputs(const std::shared_ptr<const asset::ISourceLease> &source) const {
        inputs->append(source);
    }
    std::shared_ptr<const asset::ISourceLease> PackageGraph::source_lease() const {
        return inputs;
    }
    void PackageGraph::append_selection_dependencies(
        std::uint32_t kind, std::uint64_t key, std::vector<asset::AssetRef> &output) const {
        if (const auto active = request.lock()) {
            const auto found = active->selection_dependencies.find({kind, key});
            if (found != active->selection_dependencies.end()) {
                for (const auto &ref : found->second) {
                    if (std::ranges::find(output, ref) == output.end()) {
                        output.push_back(ref);
                    }
                }
            }
        }
    }
    std::vector<asset::AssetRef> PackageGraph::equivalent_dependencies() const {
        std::vector<asset::AssetRef> result;
        append_equivalent_dependencies(result);
        return result;
    }
    void PackageGraph::append_equivalent_dependencies(std::vector<asset::AssetRef> &dependencies) const {
        inputs->append_occurrences(dependencies);
    }
    bool PackageGraph::origin(
        zone::View view, const LoadedZone *&operation_output, diagnostics::Failure &operation_failure) const {
        const auto owner = std::ranges::find_if(loaded_zones, [&](const auto &z) {
            return z.session->owns(view);
        });
        if (owner == loaded_zones.end()) {
            operation_failure = diagnostics::Failure{"invalid_view",
                qcodex::localization::message("message.package.object_belongs_to_no_session_in_this_package")};
            return false;
        }
        operation_output = &*owner;
        return true;
    }
    const ModelLayouts *PackageGraph::model_layouts(
        zone::View view, diagnostics::Failure &failure, std::uint32_t *changelist) const {
        const LoadedZone *owner;
        if (!origin(view, owner, failure)) {
            return nullptr;
        }
        const auto &wire = owner->session->wire_body();
        if (changelist) {
            *changelist = wire.source_changelist;
        }
        return wire.model_layouts.get();
    }
    bool PackageGraph::bytes(zone::View v, ByteSpan &operation_output, diagnostics::Failure &operation_failure) const {
        for (const auto &state : native_chain(v)) {
            if (!state.session->storage_verified(v)) {
                operation_failure = diagnostics::Failure{"dependency_unresolved",
                    qcodex::localization::message("message.context.unverified_state_dependency",
                        {"mutable_storage",
                            std::format("{}:{}", v.owner, v.allocation),
                            state.session->storage().state_gap.value_or("")})};
                return false;
            }
        }
        const LoadedZone *owner;
        if (!origin(v, owner, operation_failure)) {
            return false;
        }
        const auto current_request = request.lock();
        return owner->session->bytes(
            v, operation_output, operation_failure, current_request ? current_request->cancel : std::stop_token{});
    }
    bool PackageGraph::subview(zone::View v,
        std::size_t at,
        std::size_t size,
        zone::View &operation_output,
        diagnostics::Failure &operation_failure) const {
        const LoadedZone *owner;
        if (!origin(v, owner, operation_failure)) {
            return false;
        }
        return owner->session->subview(v, at, size, operation_output, operation_failure);
    }
    bool PackageGraph::resolve(zone::View v,
        std::size_t at,
        std::optional<zone::View> &operation_output,
        diagnostics::Failure &operation_failure) const {
        const qcodex::asset_readers::ff25::native::fastfile::LoadedZone *owner;
        if (!origin(v, owner, operation_failure)) {
            return false;
        }
        const auto &session = *owner->session;
        std::optional<zone::View> target;
        const auto current_request = request.lock();
        if (!session.resolve(
                v, at, target, operation_failure, current_request ? current_request->cancel : std::stop_token{})) {
            return false;
        }
        if (target) {
            for (const auto &state : native_chain(v)) {
                if (!state.session->storage_verified(*target)) {
                    operation_failure = diagnostics::Failure{"dependency_unresolved",
                        qcodex::localization::message("message.context.unverified_state_dependency",
                            {"mutable_storage",
                                std::format("{}:{}", target->owner, target->allocation),
                                state.session->storage().state_gap.value_or("")})};
                    return false;
                }
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan validation;
            if (!bytes(*target, validation, operation_failure)) {
                return false;
            }
        }
        operation_output = std::move(target);
        return true;
    }
    bool PackageGraph::assets_by_name(std::uint32_t kind,
        std::uint64_t key,
        std::optional<zone::View> &operation_output,
        diagnostics::Failure &operation_failure,
        NameReference use) const {
        const auto &chain = native_zones;
        const bool material_image = use == NameReference::material_image;
        std::vector<const LoadedZone *> newer;
        const auto unresolved = [&](localization::Text reason) {
            return diagnostics::Failure{"dependency_unresolved",
                qcodex::localization::message("message.context.unverified_state_dependency",
                    {"asset_registry", std::format("{:016x}", key), reason})};
        };
        /** @brief 已加载和按冻结引用新取得的真实头共用注册/存储资格；候选来源不改变缺口判定。 */
        const auto qualify = [&](const LoadedZone &loaded,
                                 zone::View target,
                                 bool &clone,
                                 diagnostics::Failure &operation_failure) -> bool {
            const auto &data = loaded.session->storage();
            if (data.state_gap) {
                bool visible;
                localization::Text reason;
                if (!loaded.session->registry_visible(target, visible, reason, operation_failure)) {
                    return false;
                }
                if (!visible) {
                    operation_failure = unresolved(std::move(reason));
                    return false;
                }
            }
            clone = data.default_clones.contains(target);
            for (const auto prior : newer) {
                if (const auto &later = prior->session->storage(); later.state_gap) {
                    if (clone || !prior->session->storage_verified(target)) {
                        operation_failure = unresolved(*later.state_gap);
                        return false;
                    }
                    if (const auto reason = zone::registry_entry_gap(later, key, {}, kind)) {
                        operation_failure = unresolved(*reason);
                        return false;
                    }
                }
            }
            return true;
        };
        const bool require_unique = !material_dependency(kind, material_image);
        const auto lookup = [&](const LoadedZone &loaded,
                                std::optional<zone::View> &operation_output,
                                diagnostics::Failure &operation_failure) -> bool {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> target;
            if (!loaded.session->assets_by_identity(kind, key, target, operation_failure, {}, require_unique)) {
                return false;
            }
            if (!target) {
                newer.push_back(&loaded);
                operation_output = std::move(target);
                return true;
            }
            bool clone;
            if (!qualify(loaded, *target, clone, operation_failure)) {
                return false;
            }
            if (clone && !request.expired()) {
                std::optional<zone::View> real;
                if (!external_asset(kind, key, real, operation_failure, &loaded, material_image, use)) {
                    return false;
                }
                if (real) {
                    target = real;
                }
            }
            operation_output = std::move(target);
            return true;
        };
        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> primary_input_value;
        if (!lookup(chain[0], primary_input_value, operation_failure)) {
            return false;
        }
        auto primary = std::move(primary_input_value);
        if (primary) {
            operation_output = std::move(primary);
            return true;
        }
        for (std::size_t n = chain.size(); n-- > 1;) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> target_input_value;
            if (!lookup(chain[n], target_input_value, operation_failure)) {
                return false;
            }
            auto target = std::move(target_input_value);
            if (target) {
                operation_output = std::move(target);
                return true;
            }
        }
        std::optional<zone::View> external;
        if (!external_asset(kind, key, external, operation_failure, nullptr, material_image, use)) {
            return false;
        }
        if (external) {
            const LoadedZone *owner;
            if (!origin(*external, owner, operation_failure)) {
                return false;
            }
            if (require_unique) {
                std::optional<zone::View> registered;
                if (!owner->session->assets_by_identity(kind, key, registered, operation_failure, {}, true)) {
                    return false;
                }
                if (registered != external) {
                    operation_failure = {"invalid_view",
                        "Frozen FastFile definition is not the unique registered header of its owning session"};
                    return false;
                }
            }
            bool clone;
            if (!qualify(*owner, *external, clone, operation_failure)) {
                return false;
            }
            if (clone) {
                operation_failure = unresolved("Asset registry view is an unresolved default clone");
                return false;
            }
            operation_output = external;
            return true;
        }
        for (const auto zone : newer) {
            if (zone->session->storage().state_gap) {
                operation_failure = unresolved(*zone->session->storage().state_gap);
                return false;
            }
        }
        operation_output.reset();
        return true;
    }
    bool PackageGraph::registered_target(
        zone::View view, zone::View &operation_output, diagnostics::Failure &operation_failure) const {
        const auto &chain = native_chain(view);
        for (const auto &z : chain) {
            if (z.session->storage().default_clones.contains(view)) {
                for (const auto &state : chain) {
                    if (state.session->storage().state_gap) {
                        operation_failure = diagnostics::Failure{"dependency_unresolved",
                            qcodex::localization::message("message.context.unverified_state_dependency",
                                {"default_redirect",
                                    std::format("{}:{}", view.owner, view.allocation),
                                    *state.session->storage().state_gap})};
                        return false;
                    }
                }
            }
        }
        std::set<zone::View> seen;
        for (unsigned n = 0; n < 64; ++n) {
            if (!seen.insert(view).second) {
                operation_failure = diagnostics::Failure{"initialization_defect",
                    qcodex::localization::message("message.package.native_default_replacement_alias_cycle")};
                return false;
            }
            auto next = chain[0].session->default_redirect(view);
            if (!next) {
                for (std::size_t i = chain.size(); i-- > 1;) {
                    if ((next = chain[i].session->default_redirect(view))) {
                        break;
                    }
                }
            }
            if (!next) {
                operation_output = view;
                return true;
            }
            view = *next;
        }
        operation_failure = diagnostics::Failure{"resource_limit",
            qcodex::localization::message("message.package.native_default_replacement_alias_depth_exceeded")};
        return false;
    }
    bool PackageGraph::asset_reference(
        zone::View view, std::optional<asset::AssetRef> &output, diagnostics::Failure &failure) const {
        std::optional<asset::AssetRef> selected;
        for (const auto &[identity, resolved] : resolved_assets) {
            if (resolved.target != view) {
                continue;
            }
            if (selected && *selected != *resolved.reference) {
                failure = {"ambiguous_dependency", "Materialized FastFile asset has different frozen occurrences"};
                return false;
            }
            selected = *resolved.reference;
        }
        output = std::move(selected);
        return true;
    }
    bool PackageGraph::asset_field(zone::View parent,
        std::size_t at,
        std::uint32_t kind,
        std::optional<zone::View> &operation_output,
        diagnostics::Failure &operation_failure,
        bool material_image,
        NameReference use,
        ReferenceBatch *batch) const {
        if (batch && &batch->graph != this) {
            batch = nullptr;
        }
        const qcodex::asset_readers::ff25::native::fastfile::LoadedZone *owner_ptr;
        if (!origin(parent, owner_ptr, operation_failure)) {
            return false;
        }
        const auto &owner = *owner_ptr;
        const auto &chain = native_chain(parent);
        const auto &s = *owner.session;
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan wire;
        if (!s.bytes(parent, wire, operation_failure)) {
            return false;
        }
        if (at > wire.size() || 8 > wire.size() - at) {
            operation_failure = diagnostics::Failure{
                "invalid_view", qcodex::localization::message("message.package.asset_field_exceeds_its_parent")};
            return false;
        }
        const auto &refs = s.storage().asset_references;
        const auto found = refs.find({parent.allocation, parent.offset + at});
        const auto *ref = found == refs.end() ? nullptr : &found->second;
        if (ref && ref->address_query) {
            operation_failure = diagnostics::Failure{"semantic_unknown",
                qcodex::localization::message(
                    "message.package.revisited_asset_slot_requires_a_native_address_registry_lookup")};
            return false;
        }
        const auto raw = zone::decode<std::uint64_t>(wire.subspan(at, 8));
        if (!raw) {
            operation_output = std::optional<zone::View>{};
            return true;
        }
        if (ref && ref->kind != kind) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.package.asset_field_kind_differs_from_its_physical_reader")};
            return false;
        }
        const auto masked = raw & zone::name_mask;
        const bool require_unique = !material_dependency(kind, material_image);
        if (ref && ref->unresolved) {
            // 字面量引用保留原生类型与键，冻结目录可以独立核验真正的注册头。
            // 内嵌、名称及原生地址查找仍需要原加载状态。
            const bool literal = !ref->name && ref->key == raw && masked && masked != zone::name_mask &&
                masked != 0x3fffffffffffffffull;
            // MP 26884249 的 Scriptable、MaterialAnimation 和 WeatherLayerMask 包装均以类型和
            // 低 63 位键调用 0x22235d0。未命中时可能先取得默认头。离线读取仅解析最终的真实
            // 定义，不把默认头视为成功，也不改变加载时的注册顺序或推定运行时发生了原位替换。
            if (literal && (kind == 73 || kind == 221 || kind == 375) &&
                owner.session == native_zones.front().session) {
                std::optional<zone::View> definition;
                if (!assets_by_name(kind, masked, definition, operation_failure)) {
                    return false;
                }
                if (definition) {
                    const LoadedZone *source;
                    if (!origin(*definition, source, operation_failure)) {
                        return false;
                    }
                    if (!source->session->storage().default_clones.contains(*definition)) {
                        operation_output = definition;
                        return true;
                    }
                }
            }
            if (literal && !require_unique) {
                for (const auto &loaded : chain) {
                    std::optional<zone::View> target;
                    if (!loaded.session->assets_by_identity(kind, masked, target, operation_failure, {}, false)) {
                        return false;
                    }
                    if (!target || loaded.session->storage().default_clones.contains(*target)) {
                        continue;
                    }
                    bool visible;
                    localization::Text reason;
                    if (!loaded.session->registry_visible(*target, visible, reason, operation_failure)) {
                        return false;
                    }
                    if (visible) {
                        operation_output = target;
                        return true;
                    }
                }
            }
            if (literal && !require_unique && !request.expired()) {
                std::optional<zone::View> target;
                if (!external_asset(kind, raw, target, operation_failure, &owner, material_image, use, batch)) {
                    return false;
                }
                if (target) {
                    operation_output = target;
                    return true;
                }
            }
            operation_failure = diagnostics::Failure{ref->unresolved->code, ref->unresolved->message};
            return false;
        }
        if ((!ref || !ref->name) && (masked == zone::name_mask || masked == 0x3fffffffffffffff)) {
            std::optional<zone::View> target;
            if (!resolve(parent, at, target, operation_failure)) {
                return false;
            }
            if (!target) {
                operation_failure = diagnostics::Failure{"input_missing",
                    qcodex::localization::message("message.package.inline_asset_has_no_materialized_binding")};
                return false;
            }
            operation_output = std::move(target);
            return true;
        }
        if (!ref) {
            operation_failure = diagnostics::Failure{"semantic_unknown",
                qcodex::localization::message("message.package.asset_field_has_no_proven_physical_pointer_read")};
            return false;
        }
        std::optional<zone::View> assigned;
        if (!s.assigned_asset(parent, at, assigned, operation_failure)) {
            return false;
        }
        const bool assigned_clone = assigned && std::ranges::any_of(chain, [&](const auto &loaded) {
            return loaded.session->storage().default_clones.contains(*assigned);
        });
        if (assigned_clone && !request.expired()) {
            std::optional<zone::View> real;
            if (!external_asset(kind, ref->key, real, operation_failure, &owner, material_image, use, batch)) {
                return false;
            }
            if (real) {
                operation_output = real;
                return true;
            }
        }
        if (assigned) {
            zone::View target;
            if (!registered_target(*assigned, target, operation_failure)) {
                return false;
            }
            operation_output = std::optional{target};
            return true;
        }
        std::optional<zone::View> target;
        if (!s.assets_by_identity(kind, ref->key, target, operation_failure, ref->before, require_unique)) {
            return false;
        }
        const auto found_owner = std::ranges::find_if(chain, [&](const auto &loaded) {
            return loaded.session == owner.session;
        });
        const auto index = static_cast<std::size_t>(std::distance(chain.begin(), found_owner));
        const auto end = index == 0 ? chain.size() : index;
        if (!target) {
            for (std::size_t n = end; n-- > 1;) {
                std::optional<zone::View> previous;
                if (!chain[n].session->assets_by_identity(kind, ref->key, previous, operation_failure, {}, require_unique)) {
                    return false;
                }
                target = std::move(previous);
                if (target) {
                    break;
                }
            }
        }
        if (ref->verified_miss) {
            use = NameReference::verified_miss;
        }
        const auto identity = ref->verified_miss ? ref->key & zone::name_mask : ref->key;
        if (!target && !external_asset(kind, identity, target, operation_failure, &owner, material_image, use, batch)) {
            if (ref->verified_miss) {
                operation_failure.message = std::format("External model reference [kind={}, key={:016x}, form={}]: ",
                                                kind,
                                                identity,
                                                ref->name ? "name" : "key") +
                    operation_failure.message;
            }
            return false;
        }
        if (batch && batch->phase != PackageGraph::ReferenceBatch::Phase::consume) {
            operation_output.reset();
            return true;
        }
        if (!target) {
            operation_failure = diagnostics::Failure{"input_missing",
                qcodex::localization::message("message.package.asset_was_missing_at_field_load_type_key_field_before",
                    {kind, std::format("{:016x}", ref->key), std::format("{:x}", at), ref->before})};
            return false;
        }
        zone::View registered;
        if (!registered_target(*target, registered, operation_failure)) {
            return false;
        }
        operation_output = std::optional{registered};
        return true;
    }
    void PackageLoader::flush_requests(RequestBatch &pending, std::stop_token stop) const {
        if (pending.records.empty()) {
            return;
        }
        diagnostics::Failure ignored;
        if (request_cache &&
            std::ranges::all_of(pending.receipts,
                [&](const auto &receipt) {
            return !stop.stop_requested() && receipt.lease->verify(ignored);
        }) &&
            request_cache->store_native_artifacts(
                database::AssetRepository::NativeKind::requests, pending.records, stop)) {
            QCODEX_MEASURE_COUNT(Ff25::SourceRequestArtifactWritten, pending.records.size());
        } else {
            QCODEX_MEASURE_COUNT(Ff25::RequestWriteSkipped, pending.records.size());
        }
        pending = {};
    }
    bool PackageLoader::open_source_requests(const source::SourceContext &installation,
        std::shared_ptr<const RangedSource> ranged,
        RequestBatch &pending,
        SourceRequestFields &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        QCODEX_MEASURE_SCOPE(Ff25::OpenRequestFields);
        QCODEX_MEASURE_COUNT(Ff25::RequestPackages, 1);
        if (!ranged) {
            operation_failure = {"invalid_input", "Source request fields require a frozen input"};
            return false;
        }
        zone::VerifiedDefaults verified_defaults;
        if (!defaults.load(installation, verified_defaults, operation_failure, stop)) {
            return false;
        }
        const auto layouts = model_configuration(installation);
        const auto artifact = source_slot(layouts->revision.empty() ? nullptr : request_cache,
            database::AssetRepository::NativeKind::requests,
            ranged->input,
            stop,
            layouts->revision);
        const auto cpu = cache->budget();
        SourceRequestFields cached;
        if (!artifact.empty() && read_source_request_artifact(artifact, ranged->input, cached.records, stop)) {
            const auto retained = source_request_bytes(cached.records);
            cached.source = ranged->input.receipt;
            cached.lease = cached.source.lease;
            if (!cpu->reserve(retained, cached.memory, operation_failure) || !cached.lease->verify(operation_failure)) {
                return false;
            }
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            cached.memory.observe(retained, true);
            cached.memory.retain();
            QCODEX_MEASURE_COUNT(Ff25::SourceRequestArtifactHit, 1);
            operation_output = std::move(cached);
            return true;
        }
        if (stop.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        std::shared_ptr<const SourceInput> full;
        const SourceInput *input = &ranged->input;
        WireInput wire;
        if (ranged->available) {
            if (!ranged_wire(ranged, wire, operation_failure)) {
                return false;
            }
        } else {
            if (!source_inputs.read(installation,
                    input->receipt.path,
                    full,
                    operation_failure,
                    stop,
                    {},
                    input->embedded,
                    nullptr,
                    ranged)) {
                return false;
            }
            input = full.get();
            wire = WireInput(input->payload);
        }
        if (input->receipt.input_sha256 != ranged->input.receipt.input_sha256 ||
            input->receipt.observation_key != ranged->input.receipt.observation_key || !input->prepared_directory) {
            operation_failure = {"source_changed", "Source request input differs from its frozen directory"};
            return false;
        }
        const auto &directory = input->directory;
        const auto count = std::ranges::count_if(directory.assets, [&](const auto &asset) {
            return source_request_type(asset.type_hash);
        });
        std::uint64_t target_bytes = 0;
        for (const auto &asset : directory.assets) {
            if (source_request_type(asset.type_hash)) {
                target_bytes += asset.size;
            }
        }
        const auto estimate = cpu->policy().batch + input->prepared_directory->bytes +
            std::uint64_t(count) * (sizeof(zone::SourceRequestField) + 128) + target_bytes * 4;
        memory::Lease workspace;
        if (!cpu->reserve(estimate, workspace, operation_failure)) {
            return false;
        }
        workspace.observe(estimate, true);
        SourceRequestFields result;
        result.source = input->receipt;
        bool independent;
        wire.model_layouts = layouts;
        if (!zone::Session::read_source_request_fields(wire,
                directory,
                *input->prepared_directory,
                result.records,
                independent,
                operation_failure,
                stop,
                verified_defaults.metadata)) {
            return false;
        }
        // 纯 streaminginfo 来源也可能依赖前序池；其名称与模式376使用同一完整有序闭包。
        if (independent) {
            QCODEX_MEASURE_COUNT(Ff25::RequestDirectProjection, 1);
        }
        if (!independent && count != 0) {
            QCODEX_MEASURE_SCOPE(Ff25::RequestNameClosure);
            // 名称闭包按 BODY、精确 StateKeyGap 与位图估计工作区；仅在独立字段真实失败后计费，
            // 不让本可独立完成的小字段读取因整个文件估计而失去原先准入。
            const auto closure_bytes = estimate + std::uint64_t(wire.size()) * 3;
            if (!cpu->grow(workspace, closure_bytes, operation_failure)) {
                return false;
            }
            workspace.observe(closure_bytes, true);
            if (!zone::Session::read_source_request_names(wire,
                    directory,
                    *input->prepared_directory,
                    result.records,
                    independent,
                    operation_failure,
                    stop,
                    verified_defaults.metadata,
                    *cpu,
                    workspace,
                    estimate)) {
                return false;
            }
            // 所有闭包 Context / gap 证据已析构；后续原有有序 fallback 独立计费。
            workspace.shrink(std::max(estimate, source_request_bytes(result.records)));
        }
        auto leases = std::make_shared<PackageInputs>();
        leases->append(input->receipt.lease);
        bool single_source = independent;
        if (!independent) {
            QCODEX_MEASURE_SCOPE(Ff25::RequestOrderedFallback);
            const auto first = std::ranges::find_if(directory.assets, [&](const auto &asset) {
                return source_request_type(asset.type_hash);
            });
            if (first == directory.assets.end()) {
                operation_failure = {"initialization_defect", "Source request projection lost its declared target"};
                return false;
            }
            // 命名资产、shared/default 或地址查询依赖原登记完成边界。只在字段不能独立闭合时，
            // 对376/378/76合并执行一次原available读取；不把其它类型的池准备当作快路径前提。
            zone::Scope scope{.mode = zone::Scope::Mode::available,
                .type_hash = first->type_hash,
                .ordinal = static_cast<std::size_t>(first - directory.assets.begin()),
                .isolate_failures = true,
                .additional_types = {0x29c39002, 0xbeafb199, 0xe4ea2a5f}};
            std::shared_ptr<const PackageGraph> graph;
            if (!open(installation, input->receipt.path, scope, false, graph, operation_failure, stop)) {
                return false;
            }
            if (graph->zones().front().source.input_sha256 != input->receipt.input_sha256) {
                operation_failure = {"source_changed", "Ordered source request input changed"};
                return false;
            }
            result.ordered = true;
            for (const auto &record : graph->zones().front().session->records()) {
                if (!source_request_type(record.type_hash)) {
                    continue;
                }
                if (record.diagnostic || !record.header) {
                    operation_failure = record.diagnostic
                        ? diagnostics::Failure{record.diagnostic->code, record.diagnostic->message}
                        : diagnostics::Failure{"dependency_visibility_unavailable",
                              "Source request occurrence has no prepared native header"};
                    return false;
                }
                if (record.ordinal >= directory.assets.size() ||
                    directory.assets[record.ordinal].type_hash != record.type_hash) {
                    operation_failure = {"source_changed", "Ordered source request occurrence changed"};
                    return false;
                }
                zone::SourceRequestField field{
                    record.ordinal, record.type_hash, directory.assets[record.ordinal].key, {}};
                const bool decoded = record.type_hash == 0x29c39002
                    ? read_source_mode_names(*graph, *record.header, field.names, operation_failure)
                    : read_source_transient_names(*graph, *record.header, field.names, operation_failure, stop);
                if (!decoded) {
                    return false;
                }
                result.records.push_back(std::move(field));
            }
            if (!graph->verify(operation_failure)) {
                return false;
            }
            leases->append(graph->source_lease());
            // 有序准备也可仅依赖本文件的前序记录。仅在原生图完全闭合于同一输入时
            // 复用已核验的名称结果，跨来源结构、外部引用及容器仍保留原有读取路径。
            const auto &primary = graph->zones().front().source;
            single_source = !input->embedded && graph->zones().size() == 1 && !graph->structure_headers_consulted &&
                graph->resolved_assets.empty() && primary.dependencies.empty() && input->receipt.dependencies.empty() &&
                primary.observation_key == input->receipt.observation_key &&
                primary.reader_revision == input->receipt.reader_revision &&
                primary.adapter_revision == input->receipt.adapter_revision;
        }
        if (result.records.size() != static_cast<std::size_t>(count)) {
            operation_failure = {
                "dependency_visibility_unavailable", "Source request fields do not cover every declared occurrence"};
            return false;
        }
        if (single_source && !artifact.empty()) {
            stage_source_request_artifact(pending, artifact, result.source, result.records, stop);
            if (pending.records.size() >= 64 || pending.bytes >= artifact_limit) {
                flush_requests(pending, stop);
            }
        }
        const auto retained = source_request_bytes(result.records);
        if (!cpu->grow(workspace, std::max(workspace.bytes(), retained), operation_failure) ||
            !leases->verify(operation_failure)) {
            return false;
        }
        if (stop.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        // 临时原生 Context / ordered 图已销毁；仅按结果实际容量保留字段成本，
        // 直到调用方完成模式与流式声明消费，不把 arena 估计提前结清或长期保留。
        workspace.shrink(retained);
        workspace.observe(retained, true);
        workspace.retain();
        result.memory = std::move(workspace);
        result.lease = std::move(leases);
        operation_output = std::move(result);
        return true;
    }
    namespace {
        // 使用实际有序完成边界，名称和组装请求的目标类型可以不同。
        std::string ordered_key(const SourceInput &input,
            const ModelLayouts &layouts,
            const zone::RegistryDefaults &defaults,
            std::size_t end) {
            io::FieldWriter fields;
            fields.text("ff25.ordered-index/1");
            fields.text(input.receipt.input_sha256);
            fields.text(input.receipt.observation_key.value_or(""));
            fields.text(input.receipt.reader_revision);
            fields.text(input.receipt.adapter_revision);
            fields.text(layouts.revision);
            fields.number(end);
            fields.number(defaults.identities.size());
            for (auto id : defaults.identities) {
                fields.number(id);
            }
            for (auto bytes : defaults.header_bytes) {
                fields.number(bytes);
            }
            return {fields.bytes.begin(), fields.bytes.end()};
        }
    }

    bool PackageLoader::open_names(const source::SourceContext &installation,
        const std::shared_ptr<const RangedSource> &ranged,
        ModelNames &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool prepare_assembly) const {
        QCODEX_MEASURE_SCOPE(Ff25::OpenModelNames);
        // Names consume this body/patch and known format defaults. They do not
        // resolve other packages or stream objects through the preview graph.
        qcodex::asset_readers::ff25::native::fastfile::zone::VerifiedDefaults defaults;
        if (!this->defaults.load(installation, defaults, operation_failure, stop)) {
            return false;
        }
        bool reused = true;
        std::shared_ptr<const SourceInput> full;
        const SourceInput *input = &ranged->input;
        WireInput wire;
        if (ranged->available) {
            if (!ranged_wire(ranged, wire, operation_failure)) {
                return false;
            }
        } else {
            if (!source_inputs.read(installation,
                    input->receipt.path,
                    full,
                    operation_failure,
                    stop,
                    {},
                    input->embedded,
                    &reused,
                    ranged)) {
                return false;
            }
            input = full.get();
            wire = WireInput(input->payload);
            wire.owner = full;
        }
        const auto &directory = input->directory;
        const auto &native_directory = input->prepared_directory;
        auto timings = reused ? asset::SourceIndexTimings{} : input->timings;
        const auto since = std::chrono::steady_clock::now();
        const auto cpu = cache->budget();
        const auto &policy = cpu->policy();
        const auto model_count =
            std::ranges::count(directory.assets, std::uint32_t{0xddc67364}, &AssetRange::type_hash);
        const auto field_estimate =
            policy.batch + native_directory->bytes + std::uint64_t(model_count) * (sizeof(zone::ModelNameField) + 128);
        memory::Lease workspace;
        if (!cpu->reserve(field_estimate, workspace, operation_failure)) {
            return false;
        }
        workspace.observe(field_estimate, true);
        ModelNames result;
        result.source = input->receipt;
        result.declared_slots = directory.assets.size();
        std::vector<zone::ModelNameField> fields;
        wire.model_layouts = model_configuration(installation);
        // 不含外部结构的原生会话与物理目录同寿命，目录发布只清理依赖冻结视图的图。
        const auto cache_scope = iw_fastfile::input_scope(installation.dependency_root);
        const auto epoch = cache->generation(cache_scope);
        std::string joint_key;
        std::shared_ptr<const zone::Session> joint;
        const auto prepare_ordered =
            [&](std::size_t last_needed, std::shared_ptr<const zone::Session> &prefix, diagnostics::Failure &failure) {
            const auto estimate = field_estimate + std::uint64_t(wire.size()) * 4;
            if (!cpu->grow(workspace, estimate, failure)) {
                return false;
            }
            workspace.observe(estimate, true);
            // 若模型名已要求有序前缀，同一轮覆盖后续组装根。任何外部结构查询均交回冻结目录阶段。
            if (prepare_assembly && !input->embedded && defaults.metadata && !wire.model_layouts->revision.empty()) {
                zone::Scope combined{.mode = zone::Scope::Mode::through,
                    .type_hash = 0x8b3aa710u,
                    .isolate_failures = true,
                    .additional_types = {0xfbd4eefdu, 0x6f332041u}};
                const auto end = zone::Session::ordered_end(native_directory->records, combined);
                if (end > last_needed) {
                    bool consulted = false;
                    const auto unavailable =
                        [&](std::uint32_t, std::uint64_t, zone::AssetHeader &, diagnostics::Failure &issue) {
                        consulted = true;
                        issue = {"dependency_index_pending", "Ordered prefix needs external structure headers"};
                        return false;
                    };
                    std::string origin;
                    diagnostics::Failure issue;
                    if (!io::encode_path(input->receipt.path, origin, failure)) {
                        return false;
                    }
                    if (zone::Session::parse(wire,
                            directory,
                            joint,
                            issue,
                            combined,
                            {},
                            stop,
                            defaults.metadata,
                            origin,
                            native_directory,
                            unavailable) &&
                        !consulted) {
                        joint_key = ordered_key(*input, *wire.model_layouts, *defaults.metadata, end);
                        prefix = joint;
                        return true;
                    }
                    joint.reset();
                    if (stop.stop_requested() || issue.kind == diagnostics::FailureKind::cancelled ||
                        issue.code == "source_changed") {
                        failure = stop.stop_requested() ? diagnostics::cancellation_failure() : std::move(issue);
                        return false;
                    }
                }
            }
            return zone::Session::parse(wire,
                directory,
                prefix,
                failure,
                {.mode = zone::Scope::Mode::through,
                    .type_hash = 0xddc67364,
                    .isolate_failures = true,
                    .last_ordinal = last_needed},
                {},
                stop,
                defaults.metadata,
                {},
                native_directory);
        };
        if (!zone::Session::read_model_names(wire,
                directory,
                native_directory,
                fields,
                operation_failure,
                stop,
                defaults.metadata,
                prepare_ordered)) {
            return false;
        }
        auto retained = fields.capacity() * sizeof(zone::ModelNameField);
        for (const auto &field : fields) {
            retained += field.text.capacity();
        }
        if (!cpu->grow(workspace, std::max(workspace.bytes(), retained), operation_failure)) {
            return false;
        }
        result.names.reserve(fields.size());
        for (auto &field : fields) {
            result.names.push_back({field.ordinal, 0xddc67364, field.key, std::move(field.text)});
        }
        timings.directory_ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - since).count();
        if (!input->receipt.lease->verify(operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (ranged->blocks) {
            ranged->blocks->measure();
        }
        if (joint) {
            diagnostics::Failure ignored;
            if (manage_session(*cache, joint, workspace, ignored)) {
                // 大会话由原生准备队列计费和回收，跨读取器的通用索引只持有弱引用。
                PackageGraph graph(LoadedZone{input->receipt, joint, {}}, {}, {});
                graph.cpu = cpu;
                auto prepared = std::make_shared<const PreparedPackage>(graph);
                auto owner = std::make_shared<const std::weak_ptr<NativePreparations>>(preparations);
                if (cache->manage(prepared, prepared->metadata_cost(), ignored) &&
                    cache->manage(owner, sizeof(*owner), ignored)) {
                    preparations->retain(joint_key, joint_key, prepared);
                    if (cache->retain(joint_key, owner, sizeof(*owner) + joint_key.size(), epoch, cache_scope) !=
                        cache::Retention::retained) {
                        preparations->take_indexed(joint_key);
                    } else {
                        QCODEX_MEASURE_COUNT(Ff25::JointAssemblyPrepared, 1);
                    }
                }
            }
        }
        result.timings = timings;
        operation_output = std::move(result);
        return true;
    }
    bool PackageLoader::prepare_partition(const source::SourceContext &installation,
        const std::filesystem::path &selected,
        const PackageGraph &parent,
        zone::Scope scope,
        std::shared_ptr<const PackageGraph> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        std::filesystem::path path;
        if (!checked_source_path(installation, selected, path, operation_failure)) {
            return false;
        }
        std::shared_ptr<const RangedSource> ranged;
        std::shared_ptr<const SourceInput> full;
        if (!scope.capture &&
            !source_inputs.range_source(installation, path, {}, ranged, operation_failure, stop, {})) {
            return false;
        }
        const SourceInput *input;
        WireInput wire;
        AssetDirectory directory;
        if (ranged && ranged->available) {
            input = &ranged->input;
            directory = ranged->input.directory;
            if (!ranged_wire(ranged, wire, operation_failure)) {
                return false;
            }
        } else {
            if (!source_inputs.read(installation, path, full, operation_failure, stop, {}, {}, nullptr, ranged)) {
                return false;
            }
            input = full.get();
            directory = full->directory;
            wire = WireInput(full->payload);
            wire.owner = full;
        }
        qcodex::asset_readers::ff25::native::fastfile::zone::VerifiedDefaults defaults;
        if (!this->defaults.load(installation, defaults, operation_failure, stop)) {
            return false;
        }
        std::vector<LoadedZone> providers;
        providers.reserve(parent.native_zones.size());
        for (std::size_t n = 1; n < parent.native_zones.size(); ++n) {
            providers.push_back(parent.native_zones[n]);
        }
        providers.push_back(parent.native_zones[0]);
        std::vector<std::shared_ptr<const zone::Session>> previous;
        for (const auto &provider : providers) {
            previous.push_back(provider.session);
        }
        memory::Lease workspace;
        const auto preparation =
            input->payload.body.size() + (ranged && ranged->available ? ranged->input.prepared_directory->bytes : 0);
        if (!reserve_session(*cache, preparation, workspace, operation_failure)) {
            return false;
        }
        StructureDependencies structure_dependencies;
        std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::zone::Session> session;
        std::string origin;
        wire.model_layouts = model_configuration(installation);
        if (!io::encode_path(path, origin, operation_failure) ||
            !zone::Session::parse(std::move(wire),
                directory,
                session,
                operation_failure,
                scope,
                std::move(previous),
                stop,
                defaults.metadata,
                origin,
                {},
                structure_headers(
                    parent.request.lock(), LoadedZone{input->receipt, {}, {}, {}}, structure_dependencies))) {
            return false;
        }
        if (ranged && ranged->blocks) {
            ranged->blocks->measure();
        }
        if (!manage_session(*cache, session, workspace, operation_failure) ||
            !input->receipt.lease->verify(operation_failure)) {
            return false;
        }

        std::shared_ptr<const Bytes> body;
        if (scope.capture) {
            body = {full, &full->payload.body};
        }
        LoadedZone primary{input->receipt, std::move(session), std::move(body), input->timings};
        auto graph = std::make_shared<PackageGraph>(std::move(primary), std::move(providers), parent.source_lease());
        graph->cpu = cache->budget();
        graph->request = parent.request;
        graph->structure_headers_consulted = structure_dependencies.consulted;
        for (auto &dependency : structure_dependencies.resolved) {
            if (!graph->append(*dependency.graph, operation_failure)) {
                return false;
            }
            graph->inputs->append(std::move(dependency.selection_inputs));
            graph->resolved_assets.emplace(
                PackageGraph::ResolutionKey{graph->native_zones.front().session->storage().owner,
                    dependency.kind,
                    dependency.key,
                    PackageGraph::NameReference::regular},
                PackageGraph::ResolvedAsset{
                    std::make_shared<const asset::AssetRef>(std::move(dependency.reference)), dependency.header});
        }
        QCODEX_MEASURE_QUEUE(Ff25::PartitionParentInputs, parent.inputs->leases.size());
        QCODEX_MEASURE_QUEUE(Ff25::PartitionStructuralDependencies, structure_dependencies.resolved.size());
        if (!graph->append(parent, operation_failure)) {
            return false;
        }
        if (stop.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        if (!cache->manage(
                graph, sizeof(PackageGraph) + graph->zones().size() * sizeof(LoadedZone), operation_failure)) {
            return false;
        }
        operation_output = std::move(graph);
        return true;
    }
    bool PackageLoader::open(const source::SourceContext &installation,
        const std::filesystem::path &selected,
        zone::Scope requested,
        bool dependencies,
        std::shared_ptr<const PackageGraph> &output,
        diagnostics::Failure &failure,
        std::stop_token cancel,
        const asset::SourceProgressSink &progress,
        std::optional<EmbeddedRegion> region,
        PackageReuse *reuse,
        std::vector<asset::SourceReceipt> *observed) const {
        return read(installation,
            selected,
            requested,
            dependencies,
            output,
            failure,
            cancel,
            progress,
            region,
            reuse,
            observed,
            nullptr);
    }
    /// @brief 已向内存预算登记的当前配置包。活动工作集与可淘汰的空闲缓存分开计数。
    struct ConfigurationPackage final : asset::RecordBatch::Preparation {
        std::string key, scope;
        std::uint64_t epoch = 0;
        std::shared_ptr<const PackageGraph> graph;
    };
    bool PackageLoader::read(const source::SourceContext &installation,
        const std::filesystem::path &selected,
        zone::Scope requested,
        bool dependencies,
        std::shared_ptr<const PackageGraph> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const asset::SourceProgressSink &progress,
        std::optional<EmbeddedRegion> region,
        PackageReuse *reuse,
        std::vector<asset::SourceReceipt> *observed,
        PackageRequest *request,
        bool share_native_preparation) const {
        QCODEX_MEASURE_SCOPE(Ff25::OpenPackageGraph);
        if (request) {
            request->state->capture = request->state->capture || requested.capture;
        }
        const auto cache_scope = io::path_scope(installation.dependency_root);
        const auto cache_epoch = cache->generation(cache_scope);
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        std::filesystem::path path;
        if (!checked_source_path(installation, selected, path, operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff25::native::fastfile::zone::VerifiedDefaults defaults;
        if (!this->defaults.load(installation, defaults, operation_failure, cancel)) {
            return false;
        }
        std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::InputStamp> inputs;
        std::string input_key;
        if (reuse) {
            io::FieldWriter identity;
            for (const auto &text : {installation.identity.provider_id,
                     installation.identity.family_id,
                     installation.identity.format_version,
                     installation.adapter_revision}) {
                identity.text(text);
            }
            for (const auto &source :
                {installation.input, installation.dependency_root, installation.asset_root, path}) {
                std::string encoded;
                if (!io::encode_path(source, encoded, operation_failure)) {
                    return false;
                }
                identity.text(encoded);
            }
            input_key.assign(reinterpret_cast<const char *>(identity.bytes.data()), identity.bytes.size());
            if (const auto found = reuse->inputs.find(input_key); found != reuse->inputs.end()) {
                inputs = found->second;
            }
        }
        if (!inputs) {
            if (!InputStamp::observe(installation, path, source_inputs, inputs, operation_failure, cancel)) {
                return false;
            }
            if (reuse) {
                reuse->inputs.emplace(std::move(input_key), inputs);
            }
        }
        const auto layouts = model_configuration(installation);
        auto key = std::format("ff25.package/3:{}:{}:{}:{}:{}:{}:{}:{}:{}:{}",
            layouts->revision,
            inputs->key(),
            static_cast<unsigned>(requested.mode),
            requested.type_hash,
            requested.capture,
            dependencies,
            requested.mode == zone::Scope::Mode::available && (!requested.observe_fields || requested.observe_type())
                ? 0
                : requested.ordinal,
            requested.isolate_failures,
            requested.observe_fields,
            region ? std::format("{}:{}:{}:{}", region->ordinal, region->key, region->offset, region->size)
                   : std::string{});
        if (requested.observe_type()) {
            key += ":type-fields";
        }
        for (const auto type : requested.additional_types) {
            key += ":" + std::to_string(type);
        }
        ReadBuilds::Read<PackageGraph> build(
            builds, key, cache_epoch, cancel, !requested.capture && !reuse && !request);
        if (!build.can_read(operation_failure)) {
            return false;
        }
        std::shared_ptr<const PackageGraph> reused;
        auto *batch = !requested.capture && !request && !reuse ? requested.batch : nullptr;
        if (batch) {
            auto active = std::dynamic_pointer_cast<const ConfigurationPackage>(batch->prepared);
            if (active && active->epoch == cache_epoch && active->scope == cache_scope && active->key == key) {
                reused = active->graph;
            } else {
                batch->prepared.reset();
            }
        }
        if (!requested.capture && !request && !reused) {
            reused = build.value ? build.value : cache->get<PackageGraph>(key, cache_scope);
        }
        const auto bind_batch = [&](const std::shared_ptr<const PackageGraph> &value) {
            if (batch && !batch->prepared && cache->generation(cache_scope) == cache_epoch) {
                auto active = std::make_shared<ConfigurationPackage>();
                active->key = key;
                active->scope = cache_scope;
                active->epoch = cache_epoch;
                active->graph = value;
                batch->prepared = std::move(active);
            }
        };
        if (reused) {
            if (requested.mode == zone::Scope::Mode::available) {
                const auto records = reused->zones().front().session->records();
                if (requested.ordinal >= records.size() ||
                    records[requested.ordinal].type_hash != requested.type_hash) {
                    operation_failure = {
                        "invalid_asset_ref", "Selected occurrence differs from its cached native directory"};
                    return false;
                }
            }
            if (!reused->verify(operation_failure)) {
                return false;
            }

            if (observed) {
                for (const auto &zone : reused->zones()) {
                    observed->push_back(zone.source);
                }
            }
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (batch) {
                bind_batch(reused);
                ++batch->hits;
            }
            QCODEX_MEASURE_COUNT(Ff25::PackageGraphHits, 1);
            build.publish(reused);
            operation_output = std::move(reused);
            return true;
        }
        // 投影不提供非图像头及完整登记状态，不能与需要有序前缀的请求共享准备值。
        const bool project_map_images = request && dependencies && !reuse &&
            request->state->dependency_selection == PackageRequest::DependencySelection::map_catalog &&
            request->stable_dependency_resolution() && requested.type_hash == 0xb35135fa &&
            (requested.mode == zone::Scope::Mode::through || requested.mode == zone::Scope::Mode::available) &&
            requested.isolate_failures && !requested.capture && !requested.observe_fields &&
            !requested.previous_unprepared && !requested.last_ordinal && requested.additional_types.empty();
        const bool share_preparation =
            share_native_preparation && request && request->state->references && !request->state->capture && !reuse;
        std::string preparation_key, preparation_revision;
        if (share_preparation) {
            auto &state = *request->state;
            if (!state.reference_revision) {
                std::string revision;
                if (!state.references->reference_revision(revision, operation_failure)) {
                    return false;
                }
                state.reference_revision = std::move(revision);
            }
            io::FieldWriter identity;
            identity.text("ff25.native-preparation/5");
            identity.flag(project_map_images);
            identity.text(layouts->revision);
            if (!append_reader_context(identity, installation, operation_failure)) {
                return false;
            }
            identity.text(io::path_scope(path));
            // available 与隔离失败的 through 共用有序完成边界；目标序号在命中后单独核验。
            const auto native_mode =
                requested.mode == zone::Scope::Mode::available ? zone::Scope::Mode::through : requested.mode;
            identity.number(static_cast<unsigned>(native_mode));
            identity.number(requested.type_hash);
            identity.flag(dependencies);
            // 有序解析可读取外部结构头。准备值随本次冻结的依赖选择策略区分。
            identity.number(static_cast<unsigned>(state.dependency_selection));
            identity.flag(requested.isolate_failures || requested.mode == zone::Scope::Mode::available);
            identity.flag(requested.previous_unprepared);
            identity.flag(requested.observe_fields);
            identity.number(
                requested.mode == zone::Scope::Mode::isolated || requested.observe_fields ? requested.ordinal : 0);
            identity.flag(requested.last_ordinal.has_value());
            identity.number(requested.last_ordinal.value_or(0));
            identity.number(requested.additional_types.size());
            for (const auto type : requested.additional_types) {
                identity.number(type);
            }
            identity.flag(region.has_value());
            if (region) {
                identity.number(region->ordinal);
                identity.number(region->key);
                identity.number(region->offset);
                identity.number(region->size);
            }
            preparation_key.assign(identity.bytes.begin(), identity.bytes.end());
            identity.text(inputs->key());
            identity.text(*state.reference_revision);
            identity.number(cache_epoch);
            preparation_revision.assign(identity.bytes.begin(), identity.bytes.end());
        }
        ReadBuilds::Read<PreparedPackage> preparation_build(
            builds, preparation_revision, cache_epoch, cancel, share_preparation);
        if (!preparation_build.can_read(operation_failure)) {
            return false;
        }
        if (share_preparation) {
            const auto prepared = preparation_build.value ? preparation_build.value
                                                          : preparations->find(preparation_key, preparation_revision);
            QCODEX_MEASURE_QUEUE(Ff25::PreparationScope, sample_identity(preparation_key));
            QCODEX_MEASURE_QUEUE(Ff25::PreparationSource, sample_identity(inputs->key()));
            if (prepared) {
                QCODEX_MEASURE_QUEUE(Ff25::PreparationHit, sample_identity(preparation_revision));
                QCODEX_MEASURE_SCOPE(Ff25::ReusePreparedPackage);
                if (requested.mode == zone::Scope::Mode::available) {
                    const auto &records = prepared->native_zones.front().session->records();
                    if (requested.ordinal >= records.size() ||
                        records[requested.ordinal].type_hash != requested.type_hash) {
                        operation_failure = {
                            "invalid_asset_ref", "Selected occurrence differs from its prepared native directory"};
                        return false;
                    }
                }
                std::shared_ptr<const PackageGraph> bound;
                if (!prepared->bind(prepared,
                        {cache, preparation_revision, cache_scope, cache_epoch},
                        request->state,
                        bound,
                        operation_failure)) {
                    return false;
                }
                auto consumed = bound->equivalent_dependencies();
                for (const auto &[_, resolved] : prepared->resolved_assets) {
                    if (std::ranges::find(consumed, *resolved.reference) == consumed.end()) {
                        consumed.push_back(*resolved.reference);
                    }
                }
                for (const auto &reference : consumed) {
                    asset::AssetRef current;
                    if (!request->state->references->reference(reference.asset_id, current, operation_failure)) {
                        return false;
                    }
                    if (current != reference) {
                        operation_failure = {
                            "source_changed", "Prepared native dependency differs from its frozen reference"};
                        return false;
                    }
                }
                if (cancel.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (observed) {
                    for (const auto &loaded : prepared->native_zones) {
                        observed->push_back(loaded.source);
                    }
                }
                request->state->sources.insert_or_assign(
                    source_key(path, bound->zones().front().source.input_sha256, region), bound);
                preparation_build.publish(prepared);
                operation_output = std::move(bound);
                return true;
            }
            QCODEX_MEASURE_QUEUE(Ff25::PreparationMiss, sample_identity(preparation_revision));
        }
        std::vector<LoadedZone> providers;
        StructureDependencies structure_dependencies;
        const auto load = [&](const std::filesystem::path &source,
                              zone::Scope scope,
                              LoadedZone &operation_output,
                              diagnostics::Failure &operation_failure) -> bool {
            QCODEX_MEASURE_SCOPE(Ff25::LoadNativeZone);
            QCODEX_MEASURE_COUNT(Ff25::NativeZoneLoads, 1);
            if (source != path) {
                QCODEX_MEASURE_COUNT(Ff25::ProviderZoneLoads, 1);
            }
            std::vector<std::shared_ptr<const zone::Session>> previous;
            for (const auto &z : providers) {
                previous.push_back(z.session);
            }
            std::optional<std::string> reuse_key;
            if (!requested.capture && !scope.capture && !request) {
                std::string read_1;
                if (!inputs->zone_key(installation, source_inputs, source, read_1, operation_failure, cancel)) {
                    return false;
                }
                reuse_key = std::format("{}:{}:{}:{}:{}:{}:{}:{}:{}",
                    layouts->revision,
                    read_1,
                    static_cast<unsigned>(scope.mode),
                    scope.type_hash,
                    scope.isolate_failures,
                    scope.observe_type() ? 0 : scope.ordinal,
                    scope.previous_unprepared,
                    scope.observe_fields,
                    scope.additional_types.size());
                if (scope.observe_type()) {
                    *reuse_key += ":type-fields";
                }
                for (const auto type : scope.additional_types) {
                    *reuse_key += ":" + std::to_string(type);
                }
                if (region) {
                    *reuse_key +=
                        std::format(":region:{}:{}:{}:{}", region->ordinal, region->key, region->offset, region->size);
                }
                *reuse_key += ":parents:" + std::to_string(previous.size());
                for (const auto &session : previous) {
                    *reuse_key += std::format(":{}", session->storage().owner);
                }
                if (reuse) {
                    if (const auto found = reuse->zones.find(*reuse_key); found != reuse->zones.end()) {
                        if (auto session = found->second.session.lock()) {
                            if (!found->second.source.lease->verify(operation_failure)) {
                                return false;
                            }
                            if ((cancel).stop_requested()) {
                                operation_failure = diagnostics::cancellation_failure();
                                return false;
                            }
                            ++reuse->reuse_statistics.reused;
                            operation_output = LoadedZone{found->second.source, std::move(session), {}};
                            return true;
                        }
                    }
                }
                const auto cached = cache->get<LoadedZone>("ff25.source-session/2:" + *reuse_key, cache_scope);
                if (cached) {
                    if (!cached->source.lease->verify(operation_failure)) {
                        return false;
                    }
                    if (cancel.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (reuse) {
                        ++reuse->reuse_statistics.reused;
                    }
                    QCODEX_MEASURE_COUNT(Ff25::ProviderSessionReused, 1);
                    operation_output = LoadedZone{cached->source,
                        std::shared_ptr<const zone::Session>(cached, cached->session.get()),
                        {},
                        {},
                        region};
                    return true;
                }
            }
            bool body_reused = false;
            const auto selected_region = source == path ? region : std::nullopt;
            // 稀疏页与完整补丁正文共享相同的布局核验、来源租约及重试边界。
            const auto parse_input = [&](const SourceInput &native_input,
                                         WireInput &wire,
                                         memory::Lease &workspace,
                                         std::shared_ptr<const zone::Session> &session) {
                std::string origin;
                const auto prepared_directory = previous.empty() ? native_input.prepared_directory : nullptr;
                wire.model_layouts = layouts;
                if (!io::encode_path(source, origin, operation_failure)) {
                    return false;
                }
                if (prepared_directory && !selected_region && defaults.metadata && request &&
                    request->state->dependency_selection == PackageRequest::DependencySelection::assembly &&
                    scope.mode == zone::Scope::Mode::available && !scope.previous_unprepared && !scope.last_ordinal &&
                    !scope.capture && !scope.observe_fields && scope.ordinal < prepared_directory->records.size() &&
                    prepared_directory->records[scope.ordinal].type_hash == scope.type_hash) {
                    const auto end = zone::Session::ordered_end(prepared_directory->records, scope);
                    const auto lookup = ordered_key(native_input, *layouts, *defaults.metadata, end);
                    const auto handle = cache->get<std::weak_ptr<NativePreparations>>(
                        lookup, iw_fastfile::input_scope(installation.dependency_root));
                    const auto owner = handle ? handle->lock() : nullptr;
                    if (auto cached = owner ? owner->take_indexed(lookup) : nullptr) {
                        if (!cached->inputs->verify(operation_failure)) {
                            return false;
                        }
                        session = cached->native_zones.front().session;
                        QCODEX_MEASURE_COUNT(Ff25::JointAssemblyReused, 1);
                        return true;
                    }
                }
                // 仅投影无前置包的地图图像依赖。整包共用原目录序号，依赖共享状态时退回原请求一次。
                if (project_map_images && prepared_directory) {
                    QCODEX_MEASURE_SCOPE(Ff25::ProjectMapImages);
                    auto projection = scope;
                    projection.mode = zone::Scope::Mode::image_records;
                    diagnostics::Failure failure;
                    if (zone::Session::parse(wire,
                            native_input.directory,
                            session,
                            failure,
                            projection,
                            {},
                            cancel,
                            defaults.metadata,
                            origin,
                            prepared_directory)) {
                        return manage_session(*cache, session, workspace, operation_failure) &&
                            native_input.receipt.lease->verify(operation_failure);
                    }
                    if (cancel.stop_requested() || failure.kind == diagnostics::FailureKind::cancelled ||
                        !asset::isolatable_content_error(failure.code)) {
                        operation_failure = std::move(failure);
                        return false;
                    }
                    QCODEX_MEASURE_COUNT(Ff25::MapImageOrderedFallback, 1);
                }
                const auto headers = structure_headers(request && dependencies ? request->state : nullptr,
                    LoadedZone{native_input.receipt, {}, {}, {}, selected_region},
                    structure_dependencies);
                const auto artifact = prepared_directory && !structure_dependencies.consulted
                    ? layout_artifact(request_cache,
                          native_input,
                          scope,
                          defaults.metadata.get(),
                          layouts->revision,
                          static_cast<bool>(headers),
                          request &&
                              request->state->dependency_selection == PackageRequest::DependencySelection::assembly,
                          cancel)
                    : LayoutArtifact{};
                auto replay = artifact.path.empty() ? zone::LayoutReplay{} : read_layout(artifact, cancel);
                const auto parse = [&](diagnostics::Failure &failure) {
                    return zone::Session::parse(wire,
                        native_input.directory,
                        session,
                        failure,
                        scope,
                        std::move(previous),
                        cancel,
                        defaults.metadata,
                        origin,
                        prepared_directory,
                        headers,
                        artifact.path.empty() ? nullptr : &replay);
                };
                bool hit = false;
                if (!replay.hints.empty()) {
                    diagnostics::Failure failure;
                    hit = parse(failure);
                    if (!hit) {
                        if (cancel.stop_requested() || failure.kind == diagnostics::FailureKind::cancelled ||
                            !asset::isolatable_content_error(failure.code)) {
                            operation_failure = std::move(failure);
                            return false;
                        }
                        replay = {};
                        QCODEX_MEASURE_COUNT(Ff25::LayoutArtifactRejected, 1);
                    }
                }
                if ((!hit && !parse(operation_failure)) ||
                    !manage_session(*cache, session, workspace, operation_failure)) {
                    return false;
                }
                const auto &receipt = native_input.receipt;
                if (!receipt.lease->verify(operation_failure)) {
                    return false;
                }
                if (hit && !replay.hints.empty()) {
                    QCODEX_MEASURE_COUNT(Ff25::LayoutArtifactHit, 1);
                } else if (!replay.hints.empty() && !structure_dependencies.consulted) {
                    publish_layout(artifact, receipt, replay, cancel);
                }
                return true;
            };
            const bool retain_input = reuse && !requested.capture && !scope.capture;
            if (retain_input) {
                const auto prepared_key = inputs->key() + ":" +
                    (selected_region ? std::format("{}:{}:{}:{}",
                                           selected_region->ordinal,
                                           selected_region->key,
                                           selected_region->offset,
                                           selected_region->size)
                                     : std::string{});
                if (reuse->prepared_input_key != prepared_key) {
                    reuse->ranged_input.reset();
                    reuse->complete_input.reset();
                    reuse->prepared_input_key = prepared_key;
                }
            }
            std::shared_ptr<const RangedSource> ranged;
            if (!scope.capture) {
                bool ranged_reused = false;
                if (retain_input && reuse->ranged_input) {
                    ranged = reuse->ranged_input;
                    if (!ranged->input.receipt.lease->verify(operation_failure)) {
                        return false;
                    }
                    ranged_reused = true;
                    QCODEX_MEASURE_COUNT(Ff25::BatchRangeInputReused, 1);
                } else {
                    if (!source_inputs.range_source(installation,
                            source,
                            {},
                            ranged,
                            operation_failure,
                            cancel,
                            progress,
                            selected_region,
                            &ranged_reused)) {
                        return false;
                    }
                    if (retain_input) {
                        reuse->ranged_input = ranged;
                    }
                }
                if (ranged->available) {
                    if (scope.mode == zone::Scope::Mode::isolated &&
                        (scope.ordinal >= ranged->input.directory.assets.size() ||
                            ranged->input.directory.assets[scope.ordinal].type_hash != scope.type_hash)) {
                        operation_failure = {
                            "invalid_asset_ref", "Selected occurrence differs from its native directory"};
                        return false;
                    }
                    auto timings = ranged_reused ? asset::SourceIndexTimings{} : ranged->input.timings;
                    const auto parse_started = std::chrono::steady_clock::now();
                    // 正文页另按物化计费；此处只准入目录状态及本次arena准备，不按完整BODY预留。
                    memory::Lease workspace;
                    if (!reserve_session(*cache,
                            ranged->input.payload.body.size() + ranged->input.prepared_directory->bytes,
                            workspace,
                            operation_failure)) {
                        return false;
                    }
                    WireInput wire;
                    if (!ranged_wire(ranged, wire, operation_failure)) {
                        return false;
                    }
                    std::shared_ptr<const zone::Session> session;
                    if (!parse_input(ranged->input, wire, workspace, session)) {
                        return false;
                    }
                    auto receipt = ranged->input.receipt;
                    if (observed) {
                        observed->push_back(receipt);
                    }
                    timings.directory_ms +=
                        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - parse_started)
                            .count();
                    ranged->blocks->measure();
                    operation_output = LoadedZone{std::move(receipt), std::move(session), {}, timings};
                    return true;
                }
            }
            std::shared_ptr<const SourceInput> retained;
            if (retain_input && reuse->complete_input) {
                retained = reuse->complete_input;
                if (!retained->receipt.lease->verify(operation_failure)) {
                    return false;
                }
                body_reused = true;
                QCODEX_MEASURE_COUNT(Ff25::BatchCompleteInputReused, 1);
            } else {
                if (!source_inputs.read(installation,
                        source,
                        retained,
                        operation_failure,
                        cancel,
                        progress,
                        selected_region,
                        &body_reused,
                        ranged)) {
                    return false;
                }
                if (retain_input) {
                    reuse->complete_input = retained;
                }
            }
            SourceInput input;
            input.receipt = retained->receipt;
            if (!body_reused) {
                input.timings = retained->timings;
            }
            if (observed) {
                observed->push_back(input.receipt);
            }
            if (progress) {
                progress({asset::SourcePhase::directory, 0, 0});
            }
            const auto started = std::chrono::steady_clock::now();
            const auto &payload = retained->payload;
            memory::Lease workspace;
            if (!reserve_session(*cache, payload.body.size(), workspace, operation_failure)) {
                return false;
            }
            std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::zone::Session> session;
            WireInput full_wire(payload);
            full_wire.owner = retained;
            if (!parse_input(*retained, full_wire, workspace, session)) {
                return false;
            }
            input.timings.directory_ms +=
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();

            // Isolated parsing retains an immutable SourceInput. Keep the physical
            // body alive through that owner instead of moving the empty local input.
            std::shared_ptr<const Bytes> body;
            if (scope.capture) {
                body = std::shared_ptr<const Bytes>(retained, &retained->payload.body);
            }
            if (reuse_key) {
                auto cached = std::make_shared<const LoadedZone>(LoadedZone{input.receipt, session, {}});
                // Session 借用同一缓存所有权，活动读取不被误判为空闲并撤掉复用索引。
                session = std::shared_ptr<const zone::Session>(cached, session.get());
                cache->retain("ff25.source-session/2:" + *reuse_key,
                    cached,
                    session_cost(*session) + sizeof(LoadedZone) + 4096,
                    cache_epoch,
                    cache_scope);
            }
            if (reuse) {
                auto &stats = reuse->reuse_statistics;
                ++stats.loaded;
                stats.timings.transport_ms += input.timings.transport_ms;
                stats.timings.input_hash_ms += input.timings.input_hash_ms;
                stats.timings.patch_ms += input.timings.patch_ms;
                stats.timings.directory_ms += input.timings.directory_ms;
                if (reuse_key) {
                    reuse->zones.insert_or_assign(*reuse_key, PackageReuse::Entry{input.receipt, session});
                }
            }
            operation_output = LoadedZone{std::move(input.receipt), std::move(session), std::move(body), input.timings};
            if (scope.capture) {
                operation_output.native_prefix_blocks =
                    std::shared_ptr<const std::vector<iw_fastfile::Blocks::BlockOrigin>>(
                        retained, &payload.body_prefix_blocks);
                operation_output.native_body_delta = retained->body_source.delta_size != 0;
            }
            return true;
        };
        LoadedZone primary;
        if (!load(path, requested, primary, operation_failure)) {
            return false;
        }
        primary.region = region;
        auto graph = std::make_shared<PackageGraph>(std::move(primary), std::move(providers), inputs);
        graph->cpu = cache->budget();
        graph->structure_headers_consulted = structure_dependencies.consulted;
        for (auto &dependency : structure_dependencies.resolved) {
            if (!graph->append(*dependency.graph, operation_failure)) {
                return false;
            }
            graph->inputs->append(std::move(dependency.selection_inputs));
            graph->resolved_assets.emplace(
                PackageGraph::ResolutionKey{graph->native_zones.front().session->storage().owner,
                    dependency.kind,
                    dependency.key,
                    PackageGraph::NameReference::regular},
                PackageGraph::ResolvedAsset{
                    std::make_shared<const asset::AssetRef>(std::move(dependency.reference)), dependency.header});
        }
        if (request) {
            graph->request = request->state;
            request->state->capture = request->state->capture || requested.capture;
        }
        if (!reuse && !graph->verify(operation_failure)) {
            return false;
        }

        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const auto bytes = sizeof(PackageGraph) + graph->zones().size() * sizeof(LoadedZone);
        if (!cache->manage(graph, bytes, operation_failure)) {
            return false;
        }
        if (share_preparation) {
            QCODEX_MEASURE_SCOPE(Ff25::FreezePreparedPackage);
            auto prepared = std::make_shared<const PreparedPackage>(*graph);
            if (!cache->manage(prepared,
                    prepared->metadata_cost() + preparation_key.capacity() + preparation_revision.capacity(),
                    operation_failure)) {
                return false;
            }
            std::shared_ptr<const PackageGraph> bound;
            if (!prepared->bind(prepared,
                    {cache, preparation_revision, cache_scope, cache_epoch},
                    request->state,
                    bound,
                    operation_failure)) {
                return false;
            }
            if (cancel.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            if (cache->generation(cache_scope) == cache_epoch) {
                preparations->retain(preparation_key, preparation_revision, prepared);
                preparation_build.publish(prepared);
            }
            request->state->sources.insert_or_assign(
                source_key(path, bound->zones().front().source.input_sha256, region), bound);
            operation_output = std::move(bound);
            return true;
        }
        if (request) {
            request->state->sources.insert_or_assign(
                source_key(path, graph->zones()[0].source.input_sha256, region), graph);
        }
        if (!requested.capture && !request) {
            auto retained_bytes = bytes;
            for (const auto &zone : graph->zones()) {
                retained_bytes += session_cost(*zone.session);
            }
            if (batch) {
                bind_batch(graph);
                ++batch->builds;
            }
            QCODEX_MEASURE_COUNT(Ff25::PackageGraphBytes, retained_bytes);
            cache->retain(key, graph, retained_bytes, cache_epoch, cache_scope);
            if (cache->generation(cache_scope) == cache_epoch) {
                build.publish(graph);
            }
        }
        operation_output = std::move(graph);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile
